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
  // lại để ResumeIfAnswered() giữ phiên, thay vì đóng một phiên vừa có offer.
  void Answered(Clock::time_point now = Clock::now()) {
    std::lock_guard lock(mutex_);
    if (!armed_) {
      if (expired_ == Expiry::signaling || expired_ == Expiry::no_answer)
        late_answer_ = true;
      return;
    }
    if (!submitted_) started_ = now;
    answered_ = true;
    submitted_ = true;
  }

  // Kết nối xong, thất bại, bị đóng hoặc bị huỷ: không cần đếm nữa.
  void Stop() {
    std::lock_guard lock(mutex_);
    armed_ = false;
    late_answer_ = false;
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

  // Callback Connected có thể tới ngay sau Check() nhưng trước khi luồng UI
  // đóng peer. Khi đó phiên đã chạy, nên rút lại lý do hết hạn để hộp thoại
  // không báo hết thời gian cho một kết nối đang hoạt động.
  void ClearExpiry() {
    std::lock_guard lock(mutex_);
    expired_ = Expiry::none;
    late_answer_ = false;
  }

  // Luồng UI gọi trước khi đóng một phiên vừa hết hạn. Nếu máy từ xa đã gửi
  // offer sau Check(), phiên đang thương lượng: rút lại lý do hết hạn, đếm
  // tiếp hạn kết nối từ bây giờ và trả về true để phiên được giữ lại.
  bool ResumeIfAnswered(Clock::time_point now = Clock::now()) {
    std::lock_guard lock(mutex_);
    if (!late_answer_) return false;
    late_answer_ = false;
    armed_ = true;
    submitted_ = true;
    answered_ = true;
    started_ = now;
    expired_ = Expiry::none;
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
  Clock::time_point started_{};
  Expiry expired_ = Expiry::none;
};

}  // namespace crossdesk

#endif
