#ifndef CROSSDESK_JOIN_DEADLINE_H_
#define CROSSDESK_JOIN_DEADLINE_H_

#include <chrono>
#include <mutex>

namespace crossdesk {

// Hạn chót cho một lần kết nối qua ID, tính từ lúc Join được gửi đi.
// Bên điều khiển là bên trả lời: MiniRTC chỉ báo trạng thái khi máy từ xa gửi
// offer, và libnice không bao giờ báo failed khi chưa có candidate từ xa. Nếu
// máy từ xa không trả lời (ví dụ tiến trình bị crash ngay sau khi nhận Join),
// phiên sẽ treo ở "Connecting" mãi. Lớp này phát hiện tình huống đó.
// Callback của MiniRTC và luồng UI cùng truy cập, nên mọi thao tác đều khoá.
class JoinDeadline {
 public:
  using Clock = std::chrono::steady_clock;
  // Thời gian chờ máy từ xa trả lời (gửi offer) sau khi Join được gửi.
  static constexpr std::chrono::seconds kAnswerTimeout{30};
  // Tổng thời gian tối đa từ lúc gửi Join tới khi kết nối xong.
  static constexpr std::chrono::seconds kConnectTimeout{60};

  enum class Expiry { none, no_answer, stalled };

  // Join vừa được gửi: bắt đầu đếm lại và xoá kết quả hết hạn trước đó.
  void Start(Clock::time_point now = Clock::now()) {
    std::lock_guard lock(mutex_);
    armed_ = true;
    answered_ = false;
    started_ = now;
    expired_ = Expiry::none;
  }

  // MiniRTC báo Connecting/Gathering: máy từ xa đã trả lời bằng offer.
  void Answered() {
    std::lock_guard lock(mutex_);
    if (armed_) answered_ = true;
  }

  // Kết nối xong, thất bại, bị đóng hoặc bị huỷ: không cần đếm nữa.
  void Stop() {
    std::lock_guard lock(mutex_);
    armed_ = false;
  }

  // Trả về lý do hết hạn đúng một lần, rồi ngừng đếm.
  Expiry Check(Clock::time_point now = Clock::now()) {
    std::lock_guard lock(mutex_);
    if (!armed_) return Expiry::none;
    const auto elapsed = now - started_;
    if (!answered_ && elapsed >= kAnswerTimeout)
      expired_ = Expiry::no_answer;
    else if (elapsed >= kConnectTimeout)
      expired_ = Expiry::stalled;
    else
      return Expiry::none;
    armed_ = false;
    return expired_;
  }

  // Lý do của lần hết hạn gần nhất, giữ nguyên cho tới lần Start sau.
  Expiry Expired() const {
    std::lock_guard lock(mutex_);
    return expired_;
  }

 private:
  mutable std::mutex mutex_;
  bool armed_ = false;
  bool answered_ = false;
  Clock::time_point started_{};
  Expiry expired_ = Expiry::none;
};

}  // namespace crossdesk

#endif
