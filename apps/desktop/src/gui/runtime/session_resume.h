#ifndef CROSSDESK_GUI_RUNTIME_SESSION_RESUME_H_
#define CROSSDESK_GUI_RUNTIME_SESSION_RESUME_H_

#include <algorithm>
#include <chrono>
#include <cstdint>

namespace crossdesk::auto_resume {

// Trạng thái kết nối của peer hiện tại trong phiên, rút gọn từ MiniRtcConnectionStatus.
enum class Link { connecting, connected, disconnected, failed, closed, rejected };

// idle: phiên bình thường. recovering: đã mất kết nối và đang chờ hoặc đang thử nối lại.
// gave_up: dừng thử, cửa sổ hiện lỗi. closed: phiên kết thúc, cửa sổ đóng như trước.
enum class Phase { idle, recovering, gave_up, closed };

enum class Action { none, start_attempt, give_up };

// Đồng hồ chung: callback dữ liệu ghi thời điểm nhận gợi ý, luồng UI so với nó.
inline int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
      std::chrono::steady_clock::now().time_since_epoch()).count();
}

struct Policy {
  // Trong khoảng này sau khi mất kết nối, cửa sổ chỉ báo "Reconnecting...".
  int64_t grace_ms = 10000;
  // Tổng thời gian thử nối lại, tính từ lúc mất kết nối.
  int64_t window_ms = 120000;
  // ICE có thể tự hồi sau Disconnected; chờ chừng này rồi mới tạo peer mới.
  int64_t settle_ms = 5000;
  // Host vừa báo sắp khởi động lại: cho nó thời gian thoát hẳn trước lần thử đầu.
  int64_t restart_delay_ms = 2000;
  // Gợi ý của host chỉ áp cho lần Closed đến ngay sau nó.
  int64_t hint_ttl_ms = 10000;
  // Lưới an toàn khi lần thử không báo kết quả: Join tự hết hạn sau 30 s.
  int64_t attempt_timeout_ms = 40000;
  int64_t first_backoff_ms = 1000;
  int64_t max_backoff_ms = 10000;
};

// Quyết định khi nào nối lại một phiên ID đã từng Connected. Chỉ chạy trên luồng UI;
// lớp này không gọi MiniRTC, nên test có thể hoán vị mọi chuỗi sự kiện với đồng hồ giả.
class Tracker {
 public:
  explicit Tracker(Policy policy = {}) : policy_(policy) {}

  // Host báo nó sắp rời đi và sẽ quay lại (thoát ứng dụng, khởi động lại, tạo lại peer).
  void OnResumeHint(int64_t now) {
    hint_at_ = now;
    has_hint_ = true;
  }

  // eligible: phiên dùng mật khẩu người dùng đã chọn ghi nhớ, nên được phép tự nối lại.
  void OnLink(Link link, bool eligible, int64_t now) {
    eligible_ = eligible;
    if (link == Link::connected) {
      ever_connected_ = true;
      if (phase_ == Phase::recovering || phase_ == Phase::gave_up) Reset(Phase::idle);
      return;
    }
    if (link == Link::connecting || !ever_connected_ || phase_ == Phase::closed) return;
    if (in_flight_) {
      // Peer của lần thử chưa từng Connected; Disconnected lúc đàm phán có thể tự hồi.
      if (link != Link::disconnected) OnAttemptFailed(link == Link::rejected, now);
      return;
    }
    if (link == Link::rejected) {
      phase_ = Phase::gave_up;
      return;
    }
    if (phase_ == Phase::gave_up) {
      if (link == Link::closed) phase_ = Phase::closed;
      return;
    }
    if (phase_ == Phase::idle) {
      if (link == Link::closed && !TakeHint(now)) {
        phase_ = Phase::closed;
        return;
      }
      if (link == Link::failed && !eligible) {
        phase_ = Phase::gave_up;
        return;
      }
      if (link == Link::closed && !eligible) {
        phase_ = Phase::closed;
        return;
      }
      phase_ = Phase::recovering;
      lost_at_ = now;
      deadline_ = now + policy_.window_ms;
      next_attempt_at_ = now + (link == Link::disconnected ? policy_.settle_ms
                                : link == Link::closed     ? policy_.restart_delay_ms
                                                           : 0);
      return;
    }
    // recovering, không có lần thử nào đang chạy. Sau lần thử đầu, peer hiện tại là peer của
    // một lần thử đã lỗi và chưa từng Connected: tin báo muộn của nó không đổi gì.
    if (attempts_ > 0) return;
    if (link == Link::closed) {
      if (!eligible || !TakeHint(now)) {
        phase_ = Phase::closed;
        return;
      }
      next_attempt_at_ = std::max(next_attempt_at_, now + policy_.restart_delay_ms);
    } else if (link == Link::failed) {
      next_attempt_at_ = std::min(next_attempt_at_, now);
    }
  }

  // Lần thử kết thúc mà không vào Connected: Join hết hạn, host vắng mặt hoặc từ chối.
  void OnAttemptFailed(bool rejected, int64_t now) {
    if (phase_ != Phase::recovering || !in_flight_) return;
    in_flight_ = false;
    if (rejected) {
      phase_ = Phase::gave_up;
      return;
    }
    next_attempt_at_ = now + Backoff();
  }

  Action Tick(int64_t now) {
    if (phase_ != Phase::recovering) return Action::none;
    if (now >= deadline_) {
      phase_ = Phase::gave_up;
      in_flight_ = false;
      return Action::give_up;
    }
    if (in_flight_) {
      if (now - attempt_started_at_ < policy_.attempt_timeout_ms) return Action::none;
      OnAttemptFailed(false, now);
    }
    if (!eligible_) {
      if (now < lost_at_ + policy_.grace_ms) return Action::none;
      phase_ = Phase::gave_up;
      return Action::give_up;
    }
    if (now < next_attempt_at_) return Action::none;
    in_flight_ = true;
    attempt_started_at_ = now;
    ++attempts_;
    return Action::start_attempt;
  }

  // Người dùng đóng cửa sổ hoặc phiên bị huỷ vì lý do khác: không thử thêm lần nào.
  void Cancel() {
    in_flight_ = false;
    phase_ = Phase::closed;
  }

  Phase phase() const { return phase_; }
  bool Calm(int64_t now) const {
    return phase_ == Phase::recovering && now < lost_at_ + policy_.grace_ms;
  }
  bool attempt_in_flight() const { return in_flight_; }
  int attempts() const { return attempts_; }
  const Policy& policy() const { return policy_; }

 private:
  bool TakeHint(int64_t now) {
    const bool fresh = has_hint_ && now >= hint_at_ && now - hint_at_ <= policy_.hint_ttl_ms;
    has_hint_ = false;
    return fresh;
  }

  int64_t Backoff() const {
    int64_t delay = policy_.first_backoff_ms;
    for (int i = 1; i < attempts_ && delay < policy_.max_backoff_ms; ++i) delay *= 2;
    return std::min(delay, policy_.max_backoff_ms);
  }

  void Reset(Phase phase) {
    phase_ = phase;
    in_flight_ = false;
    attempts_ = 0;
    has_hint_ = false;
  }

  Policy policy_;
  Phase phase_ = Phase::idle;
  bool ever_connected_ = false;
  bool eligible_ = false;
  bool has_hint_ = false;
  bool in_flight_ = false;
  int attempts_ = 0;
  int64_t hint_at_ = 0;
  int64_t lost_at_ = 0;
  int64_t deadline_ = 0;
  int64_t next_attempt_at_ = 0;
  int64_t attempt_started_at_ = 0;
};

}  // namespace crossdesk::auto_resume

#endif
