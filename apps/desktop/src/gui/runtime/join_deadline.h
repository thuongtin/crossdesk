#ifndef CROSSDESK_JOIN_DEADLINE_H_
#define CROSSDESK_JOIN_DEADLINE_H_

#include <chrono>
#include <mutex>

namespace crossdesk {

// Hạn chót cho một lần kết nối qua ID.
// Bên điều khiển là bên trả lời: MiniRTC chỉ báo trạng thái khi máy từ xa gửi
// offer, và libnice không bao giờ báo failed khi chưa có candidate từ xa. Nếu
// máy từ xa không trả lời (ví dụ tiến trình bị crash ngay sau khi nhận Join),
// phiên sẽ treo ở "Connecting" mãi. Lớp này phát hiện tình huống đó.
// Peer của phiên tự đăng nhập signaling; khi chưa đăng nhập xong, MiniRTC xếp
// Join chờ và chỉ gửi đi sau "Login successful". Vì vậy đồng hồ trả lời và
// đồng hồ tổng chỉ chạy từ lúc Join thật sự được gửi, còn bước đăng nhập có
// hạn riêng để lỗi signaling không bị báo thành "máy từ xa không trả lời".
// Callback của MiniRTC và luồng UI cùng truy cập, nên mọi thao tác đều khoá.
// Khi hết hạn, ConfirmExpiry() là điểm quyết định duy nhất giữa luồng UI và
// callback trạng thái: callback báo qua Answered()/Settled() trước khi có tác
// dụng, nên hoặc nó tới trước và phiên được giữ, hoặc nó tới sau và bị bỏ.
class JoinDeadline {
 public:
  using Clock = std::chrono::steady_clock;
  // Thời gian chờ peer của phiên đăng nhập signaling để gửi Join đang chờ.
  static constexpr std::chrono::seconds kSignalingTimeout{30};
  // Thời gian chờ máy từ xa trả lời (gửi offer) sau khi Join được gửi.
  static constexpr std::chrono::seconds kAnswerTimeout{30};
  // Tổng thời gian tối đa từ lúc gửi Join tới khi kết nối xong.
  static constexpr std::chrono::seconds kConnectTimeout{60};

  enum class Expiry { none, signaling, no_answer, stalled };

  // ConnectTo sắp gọi Join: bắt đầu đếm lại và xoá kết quả hết hạn trước đó.
  // Signaling của phiên đã đăng nhập thì MiniRTC gửi Join ngay, nên tính là đã
  // gửi từ bây giờ; chưa đăng nhập thì Join nằm chờ tới SignalStatus(true).
  void Start(Clock::time_point now = Clock::now()) {
    std::lock_guard lock(mutex_);
    armed_ = true;
    submitted_ = signal_connected_;
    answered_ = false;
    started_ = now;
    expired_ = Expiry::none;
    late_answer_ = false;
    connected_ = false;
    closing_ = false;
  }

  // Signaling của peer phiên đổi trạng thái. Lần đăng nhập thành công đầu tiên
  // trong một lần thử là lúc MiniRTC gửi Join đang chờ, nên đồng hồ trả lời
  // chạy từ đây. Các lần kết nối lại sau đó không gia hạn thêm.
  void SignalStatus(bool connected, Clock::time_point now = Clock::now()) {
    std::lock_guard lock(mutex_);
    signal_connected_ = connected;
    if (connected && armed_ && !submitted_) {
      submitted_ = true;
      started_ = now;
    }
  }

  // MiniRTC báo Connecting/Gathering: máy từ xa đã trả lời bằng offer, nghĩa
  // là Join chắc chắn đã tới nơi dù callback đăng nhập có tới muộn hơn. Khi
  // offer tới trước callback đăng nhập, Join được gửi muộn nhất là lúc này,
  // nên hạn tổng tính từ đây chứ không tính cả thời gian chờ đăng nhập.
  // Offer tới ngay sau khi Check() báo hết hạn vì chưa trả lời thì được ghi
  // lại để ConfirmExpiry() giữ phiên, thay vì đóng một phiên vừa có offer.
  // Trả về false khi luồng UI đã chốt đóng lần thử: callback phải bỏ trạng
  // thái này để nó không có tác dụng sau lúc đóng.
  bool Answered(Clock::time_point now = Clock::now()) {
    std::lock_guard lock(mutex_);
    if (closing_) return false;
    if (!armed_) {
      if (expired_ == Expiry::signaling || expired_ == Expiry::no_answer)
        late_answer_ = true;
      return true;
    }
    if (!submitted_) started_ = now;
    answered_ = true;
    submitted_ = true;
    return true;
  }

  // MiniRTC báo trạng thái khác Connecting/Gathering (kết nối xong, thất bại,
  // cần mật khẩu...): không cần đếm nữa. Trả về false như Answered().
  bool Settled(bool connected) {
    std::lock_guard lock(mutex_);
    if (closing_) return false;
    armed_ = false;
    late_answer_ = false;
    connected_ = connected;
    return true;
  }

  // Luồng UI ngừng đếm: Join lỗi, hoặc phiên đã kết nối.
  void Stop() {
    std::lock_guard lock(mutex_);
    armed_ = false;
  }

  // Trả về lý do hết hạn đúng một lần, rồi ngừng đếm.
  Expiry Check(Clock::time_point now = Clock::now()) {
    std::lock_guard lock(mutex_);
    if (!armed_) return Expiry::none;
    const auto elapsed = now - started_;
    if (!submitted_) {
      if (elapsed < kSignalingTimeout) return Expiry::none;
      expired_ = Expiry::signaling;
    } else if (!answered_ && elapsed >= kAnswerTimeout) {
      expired_ = Expiry::no_answer;
    } else if (elapsed >= kConnectTimeout) {
      expired_ = Expiry::stalled;
    } else {
      return Expiry::none;
    }
    armed_ = false;
    return expired_;
  }

  // Luồng UI gọi ngay trước khi đóng một phiên mà Check() vừa báo hết hạn.
  // Callback có thể tới giữa hai lần gọi đó:
  // - Phiên đã kết nối: rút lại lý do hết hạn, giữ phiên.
  // - Máy từ xa vừa gửi offer: đếm tiếp hạn kết nối từ bây giờ, giữ phiên.
  // Ngược lại thì chốt đóng và trả về true; từ đây Answered()/Settled() trả
  // về false nên không callback nào còn đổi được trạng thái của lần thử này.
  bool ConfirmExpiry(Clock::time_point now = Clock::now()) {
    std::lock_guard lock(mutex_);
    if (connected_) {
      expired_ = Expiry::none;
      return false;
    }
    if (late_answer_) {
      late_answer_ = false;
      armed_ = true;
      submitted_ = true;
      answered_ = true;
      started_ = now;
      expired_ = Expiry::none;
      return false;
    }
    closing_ = true;
    return true;
  }

  // Lý do của lần hết hạn gần nhất, giữ nguyên cho tới lần Start sau.
  Expiry Expired() const {
    std::lock_guard lock(mutex_);
    return expired_;
  }

 private:
  mutable std::mutex mutex_;
  bool armed_ = false;
  bool signal_connected_ = false;
  bool submitted_ = false;
  bool answered_ = false;
  bool late_answer_ = false;
  bool connected_ = false;
  bool closing_ = false;
  Clock::time_point started_{};
  Expiry expired_ = Expiry::none;
};

}  // namespace crossdesk

#endif
