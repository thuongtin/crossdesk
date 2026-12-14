#include "wake_attempt.h"

#include <algorithm>
#include <utility>

namespace crossdesk::wake {

WakeAttempt::WakeAttempt(std::int64_t now_ms, LanMatch direct, std::vector<RelayChoice> relays, AttemptTiming timing)
    : timing_(timing),
      started_ms_(now_ms),
      direct_possible_(direct != LanMatch::kNone),
      next_direct_ms_(now_ms),
      next_presence_ms_(now_ms + timing.presence_interval_ms),
      relays_(std::move(relays)),
      next_relay_ms_(direct == LanMatch::kSame ? now_ms + timing.relay_fallback_ms : now_ms) {
  GiveUpIfStuck();
}

std::vector<WakeAction> WakeAttempt::Tick(std::int64_t now_ms) {
  std::vector<WakeAction> actions;
  ExpireDeadlines(now_ms);
  if (state_ != State::kRunning) return actions;
  if (direct_possible_ && now_ms >= next_direct_ms_) {
    next_direct_ms_ = now_ms + timing_.direct_interval_ms;
    actions.push_back({WakeAction::Kind::kSendDirect, {}});
  }
  if (asking_.empty() && relay_index_ < relays_.size() && now_ms >= next_relay_ms_) {
    asking_ = relays_[relay_index_].device_id;
    relay_deadline_ms_ = now_ms + timing_.relay_answer_ms;
    actions.push_back({WakeAction::Kind::kAskRelay, asking_});
  }
  if (now_ms >= next_presence_ms_) {
    next_presence_ms_ = now_ms + timing_.presence_interval_ms;
    actions.push_back({WakeAction::Kind::kCheckOnline, {}});
  }
  return actions;
}

void WakeAttempt::OnDirectResult(bool sent) {
  if (state_ != State::kRunning) return;
  if (sent) {
    sent_direct_ = true;
    return;
  }
  // Card mạng của máy này không gửi được: nhờ máy khác ngay. Máy đã nhận lời rồi thì vẫn giữ nhịp
  // nhắc lại của nó.
  if (sent_through_.empty()) next_relay_ms_ = std::min(next_relay_ms_, started_ms_);
  if (!sent_direct_) direct_possible_ = false;
  GiveUpIfStuck();
}

void WakeAttempt::OnRelayResult(const std::string& relay_id, RelayStatus status, std::int64_t now_ms) {
  // Câu trả lời đến sau hạn chờ, hay từ máy không được nhờ, không được đổi trạng thái. Hạn tính theo
  // lúc câu trả lời tới, không phụ thuộc nhịp Tick kế tiếp chạy trước hay sau nó.
  ExpireDeadlines(now_ms);
  if (state_ != State::kRunning || asking_.empty() || relay_id != asking_) return;
  if (status != RelayStatus::kSent) return RejectRelay(status);
  sent_through_ = std::exchange(asking_, {});
  next_relay_ms_ = now_ms + timing_.relay_repeat_ms;
}

void WakeAttempt::OnTargetOnline() {
  if (state_ == State::kRunning) state_ = State::kOnline;
  asking_.clear();
}

void WakeAttempt::Cancel() {
  if (state_ == State::kRunning) state_ = State::kCancelled;
  asking_.clear();
}

std::int64_t WakeAttempt::RemainingMs(std::int64_t now_ms) const {
  if (state_ != State::kRunning) return 0;
  return std::clamp<std::int64_t>(started_ms_ + timing_.timeout_ms - now_ms, 0, timing_.timeout_ms);
}

void WakeAttempt::ExpireDeadlines(std::int64_t now_ms) {
  // Máy nhờ đã từng gửi được thì im lặng lần này không xoá kết quả cũ.
  if (!asking_.empty() && now_ms >= relay_deadline_ms_) RejectRelay(RelayStatus::kNoConnection);
  if (state_ != State::kRunning || now_ms - started_ms_ < timing_.timeout_ms) return;
  state_ = Sent() ? State::kTimedOut : State::kUnreachable;
  asking_.clear();
}

void WakeAttempt::RejectRelay(RelayStatus status) {
  refused_by_ = std::exchange(asking_, {});
  refusal_ = status;
  ++relay_index_;
  GiveUpIfStuck();
}

void WakeAttempt::GiveUpIfStuck() {
  if (!direct_possible_ && relay_index_ >= relays_.size() && asking_.empty() && !Sent())
    state_ = State::kUnreachable;
}

}  // namespace crossdesk::wake
