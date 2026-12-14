// Một lần bấm "Đánh thức", từ lúc gửi gói đầu tiên tới khi máy đích trực tuyến hoặc hết giờ.
//
// Lớp này chỉ quyết định làm gì và khi nào; ứng dụng gửi gói, mở phiên tới máy nhờ, hỏi trạng thái
// trực tuyến rồi báo kết quả lại. Nhờ vậy mọi thứ tự sự kiện đều thử được mà không cần mạng.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "wake_relay.h"

namespace crossdesk::wake {

struct AttemptTiming {
  std::int64_t timeout_ms = 180'000;
  std::int64_t direct_interval_ms = 15'000;
  std::int64_t presence_interval_ms = 5'000;
  // Khi chắc chắn cùng LAN, chờ một lúc rồi mới phiền tới máy khác.
  std::int64_t relay_fallback_ms = 45'000;
  // Gồm cả thời gian mở phiên tới máy nhờ.
  std::int64_t relay_answer_ms = 30'000;
  std::int64_t relay_repeat_ms = 30'000;
};

struct WakeAction {
  enum class Kind { kSendDirect, kAskRelay, kCheckOnline };
  Kind kind = Kind::kCheckOnline;
  std::string relay_id;
};

class WakeAttempt {
 public:
  enum class State {
    kRunning,
    kOnline,
    // Đã gửi được gói nhưng máy đích không trực tuyến trong thời hạn.
    kTimedOut,
    // Không gửi được gói nào bằng cách nào cả.
    kUnreachable,
    kCancelled
  };

  WakeAttempt(std::int64_t now_ms, LanMatch direct, std::vector<RelayChoice> relays, AttemptTiming timing = {});

  // Gọi đều đặn; trả về những việc phải làm ngay.
  std::vector<WakeAction> Tick(std::int64_t now_ms);
  void OnDirectResult(bool sent);
  void OnRelayResult(const std::string& relay_id, RelayStatus status, std::int64_t now_ms);
  void OnTargetOnline();
  void Cancel();

  State state() const { return state_; }
  bool sent_direct() const { return sent_direct_; }
  // Máy đã gửi gói hộ, rỗng khi chưa có.
  const std::string& sent_through() const { return sent_through_; }
  // Máy đang được nhờ và chưa trả lời, rỗng khi không chờ ai.
  const std::string& asking() const { return asking_; }
  // Máy nhờ cuối cùng không gửi được, và lý do. Rỗng khi chưa máy nào từ chối.
  const std::string& refused_by() const { return refused_by_; }
  RelayStatus refusal() const { return refusal_; }
  std::int64_t RemainingMs(std::int64_t now_ms) const;

 private:
  bool Sent() const { return sent_direct_ || !sent_through_.empty(); }
  void ExpireDeadlines(std::int64_t now_ms);
  void GiveUpIfStuck();
  void RejectRelay(RelayStatus status);

  AttemptTiming timing_;
  State state_ = State::kRunning;
  std::int64_t started_ms_;
  bool direct_possible_;
  bool sent_direct_ = false;
  std::int64_t next_direct_ms_;
  std::int64_t next_presence_ms_;
  std::vector<RelayChoice> relays_;
  std::size_t relay_index_ = 0;
  std::int64_t next_relay_ms_;
  std::int64_t relay_deadline_ms_ = 0;
  std::string asking_;
  std::string sent_through_;
  std::string refused_by_;
  RelayStatus refusal_ = RelayStatus::kSendFailed;
};

}  // namespace crossdesk::wake
