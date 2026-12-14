#include "wake_manager.h"

#include <algorithm>

namespace crossdesk::wake {
namespace {

using nlohmann::json;

constexpr std::size_t kMaxInbox = 64;
constexpr std::size_t kMaxInboxPerPeer = 8;
// Bằng thời hạn chứng minh khoá của một máy điều khiển mới kết nối.
constexpr std::int64_t kProofWaitMs = 10'000;
constexpr std::int64_t kShareIntervalMs = 1'000;
constexpr std::int64_t kShareRetryMs = 5'000;
// Card mạng đổi khi máy chuyển Wi-Fi hay cắm dây; đọc lại thưa vì phải hỏi hệ điều hành.
constexpr std::int64_t kRefreshIntervalMs = 60'000;

}  // namespace

WakeManager::WakeManager(WakePorts ports, AttemptTiming timing) : ports_(std::move(ports)), timing_(timing) {}

void WakeManager::OnPeerInfo(PeerRole role, const std::string& id, const void* session, const json& information) {
  const bool capable = HasCapability(information);
  std::lock_guard lock(mutex_);
  auto& peer = peers_[{role, id}];
  if (peer.serial == 0 || peer.session != session) {
    peer = {};
    peer.session = session;
    peer.serial = ++last_serial_;
  }
  peer.capable = capable;
}

bool WakeManager::OnMessage(PeerRole role, const std::string& id, const void* session, std::uint64_t server_epoch,
                            const char* data, std::size_t size) {
  if (!data || size > kMaxMessageSize) return false;
  // Kênh này chở cả chuột và bàn phím, nên loại chúng trước khi phân tích JSON.
  if (std::string_view(data, size).find("\"wake_") == std::string_view::npos) return false;
  auto body = json::parse(data, data + size, nullptr, false);
  if (MessageType(body).empty()) return false;
  PeerKey from{role, id};
  std::lock_guard lock(mutex_);
  // Một callback đã vào trước khi phiên bị đóng có thể chạy tới đây sau khi hộp thư được dọn, mà ID
  // trong hồ sơ của nó là ID của máy chủ cũ.
  if (role == PeerRole::kHost && server_epoch != server_epoch_) return true;
  const auto peer = peers_.find(from);
  const bool introduced = peer != peers_.end() && peer->second.session == session;
  // Hồ sơ được ký và câu trả lời mang mã riêng, nên không cần biết trước máy gửi có hỗ trợ hay không.
  if (!introduced && role == PeerRole::kController) return true;
  const auto queued = std::count_if(inbox_.begin(), inbox_.end(), [&](const Message& item) { return item.from == from; });
  if (inbox_.size() < kMaxInbox && static_cast<std::size_t>(queued) < kMaxInboxPerPeer)
    inbox_.push_back({std::move(from), introduced ? peer->second.serial : 0, std::move(body)});
  return true;
}

void WakeManager::OnPeerGone(PeerRole role, const std::string& id, const void* session) {
  std::lock_guard lock(mutex_);
  const auto it = peers_.find({role, id});
  if (it != peers_.end() && it->second.session == session) peers_.erase(it);
}

void WakeManager::OnTransportGone(const void* session) {
  std::lock_guard lock(mutex_);
  std::erase_if(peers_, [&](const auto& item) { return item.second.session == session; });
}

std::uint64_t WakeManager::ServerEpoch() const {
  std::lock_guard lock(mutex_);
  return server_epoch_;
}

bool WakeManager::Supports(PeerRole role, const std::string& id, const void* session) const {
  const auto peer = FindPeer({role, id});
  return peer && peer->session == session && peer->capable;
}

std::optional<WakeManager::Peer> WakeManager::FindPeer(const PeerKey& key) const {
  std::lock_guard lock(mutex_);
  const auto it = peers_.find(key);
  return it == peers_.end() ? std::nullopt : std::optional(it->second);
}

void WakeManager::Tick(std::int64_t now_ms) {
  std::deque<Message> inbox;
  {
    std::lock_guard lock(mutex_);
    inbox.swap(inbox_);
  }
  for (const auto& message : inbox) Receive(message, now_ms);
  AnswerRequests(now_ms);
  ShareOwnRecord(now_ms);
  TickAttempt(now_ms);
}

void WakeManager::Receive(const Message& message, std::int64_t now_ms) {
  const auto& [role, id] = message.from;
  if (role == PeerRole::kController) {
    // Yêu cầu có thể tới trước khi máy điều khiển kịp chứng minh khoá, nên còn phải chờ.
    if (auto request = ReadRequestMessage(message.body, ports_.check))
      pending_.insert_or_assign(id, PendingRequest{message.serial, std::move(*request), now_ms + kProofWaitMs});
    return;
  }
  if (const auto record = ReadRecordMessage(message.body, ports_.check)) {
    // Một máy chỉ được nói về chính nó.
    if (record->device_id == id) Remember(*record);
  } else if (const auto result = ReadResultMessage(message.body); result && attempt_) {
    auto& relay = attempt_->relay;
    // Mã yêu cầu không lặp lại, nên câu trả lời của lần hỏi trước hay của phiên cũ không bao giờ khớp.
    if (relay.id != id || relay.request_id != result->request_id) return;
    relay.request_id.clear();
    attempt_->machine.OnRelayResult(id, result->status, now_ms);
  }
}

void WakeManager::AnswerRequests(std::int64_t now_ms) {
  for (auto it = pending_.begin(); it != pending_.end();) {
    const auto& [id, pending] = *it;
    const auto peer = FindPeer({PeerRole::kController, id});
    if (!peer || peer->serial != pending.serial) {
      it = pending_.erase(it);
      continue;
    }
    const auto proven = ports_.verified_key(id, peer->session);
    if (!proven && now_ms < pending.deadline_ms) {
      ++it;
      continue;
    }
    const auto requester = proven.value_or("");
    const bool trusted = proven && ports_.is_trusted(requester);
    auto [status, sends] = DecideRelay(pending.request, requester, ports_.is_trusted, book_,
                                       trusted ? ports_.interfaces() : std::vector<LanInterface>{}, limiter_, now_ms);
    if (status == RelayStatus::kSent && !ports_.send_packets(sends)) status = RelayStatus::kSendFailed;
    ports_.send(PeerRole::kController, id, peer->session, ResultMessage({pending.request.request_id, status}));
    it = pending_.erase(it);
  }
}

void WakeManager::ShareOwnRecord(std::int64_t now_ms) {
  if (next_share_ms_ && now_ms < *next_share_ms_) return;
  next_share_ms_ = now_ms + kShareIntervalMs;

  std::map<std::string, Peer> recipients;
  {
    std::lock_guard lock(mutex_);
    for (const auto& [key, peer] : peers_)
      if (key.first == PeerRole::kController && peer.capable) recipients.emplace(key.second, peer);
  }
  for (auto it = recipients.begin(); it != recipients.end();) {
    const auto proven = ports_.verified_key(it->first, it->second.session);
    it = proven && ports_.is_trusted(*proven) ? std::next(it) : recipients.erase(it);
  }
  // Máy không còn được tin cậy hay đã ngắt thì quên luôn, để lần sau gửi lại từ đầu.
  std::erase_if(shared_, [&](const auto& item) {
    const auto recipient = recipients.find(item.first);
    return recipient == recipients.end() || recipient->second.serial != item.second.serial;
  });
  if (recipients.empty()) return;

  RefreshOwnRecord(now_ms);
  if (!own_) return;
  for (const auto& [id, peer] : recipients) {
    auto& shared = shared_[id];
    shared.serial = peer.serial;
    if (shared.signature == own_->signature || now_ms < shared.retry_ms) continue;
    if (ports_.send(PeerRole::kController, id, peer.session, RecordMessage(*own_)))
      shared.signature = own_->signature;
    else
      shared.retry_ms = now_ms + kShareRetryMs;
  }
}

void WakeManager::RefreshOwnRecord(std::int64_t now_ms) {
  const auto id = ports_.device_id();
  // ID đổi khi đổi máy chủ: hồ sơ mang ID cũ không còn nói về máy này.
  if (own_ && own_->device_id != id) {
    own_.reset();
    next_refresh_ms_.reset();
  }
  if (id.empty() || (next_refresh_ms_ && now_ms < *next_refresh_ms_)) return;
  next_refresh_ms_ = now_ms + kRefreshIntervalMs;
  auto record = MakeRecord(id, ports_.public_key(), ports_.unix_seconds(), ports_.interfaces(), ports_.sign);
  // Mất mạng tạm thời thì giữ hồ sơ cũ: máy này vẫn thức được qua card mạng đã biết.
  if (!record) return;
  if (own_ && own_->public_key == record->public_key && own_->endpoints == record->endpoints) return;
  own_ = std::move(record);
}

void WakeManager::Remember(const WakeRecord& record) {
  if (book_.Put(record)) ports_.save(book_.Dump());
}

bool WakeManager::LoadBook(std::string_view text) {
  if (!book_.Load(text, ports_.check)) return false;
  // Sổ của tiến trình khác mang theo lựa chọn của tiến trình đó.
  if (server_) book_.SelectServer(*server_);
  return true;
}

void WakeManager::SelectServer(const std::string& server) {
  server_ = server;
  if (!book_.SelectServer(server)) return;
  Cancel();
  {
    // Hồ sơ còn trong hộp thư là của máy chủ cũ.
    std::lock_guard lock(mutex_);
    inbox_.clear();
    ++server_epoch_;
  }
  if (!book_.Empty()) ports_.save(book_.Dump());
}

void WakeManager::Forget(const std::string& device_id) {
  if (book_.Remove(device_id)) ports_.save(book_.Dump());
}

bool WakeManager::Start(const std::string& target_id, std::int64_t now_ms) {
  Cancel();
  const auto* target = book_.Find(target_id);
  if (!target) return false;
  std::vector<RelayCandidate> candidates;
  for (const auto& [id, record] : book_.All()) {
    if (id == target_id) continue;
    const auto status = ports_.status(id);
    RelayCandidate candidate{record, status.online, status.session == SessionState::kReady, status.can_connect, {}};
    if (const auto peer = FindPeer({PeerRole::kHost, id}); peer && candidate.session_open)
      candidate.supports_wake = peer->capable;
    candidates.push_back(std::move(candidate));
  }
  attempt_.emplace(Attempt{*target,
                           WakeAttempt(now_ms, MatchLan(*target, ports_.interfaces()),
                                       RankRelays(*target, candidates), timing_),
                           {}});
  return true;
}

void WakeManager::Cancel() {
  if (!attempt_) return;
  CloseRelay();
  attempt_.reset();
}

std::optional<WakeProgress> WakeManager::Progress(std::int64_t now_ms) const {
  if (!attempt_) return std::nullopt;
  const auto& machine = attempt_->machine;
  return WakeProgress{attempt_->target.device_id,
                      machine.state(),
                      machine.sent_direct(),
                      machine.sent_through(),
                      machine.asking(),
                      machine.refused_by(),
                      machine.refusal(),
                      machine.RemainingMs(now_ms)};
}

void WakeManager::TickAttempt(std::int64_t now_ms) {
  if (!attempt_) return;
  auto& machine = attempt_->machine;
  if (machine.state() == WakeAttempt::State::kRunning && ports_.status(attempt_->target.device_id).online)
    machine.OnTargetOnline();
  for (const auto& action : machine.Tick(now_ms)) {
    if (action.kind == WakeAction::Kind::kSendDirect) {
      const auto sends = PlanLocalSends(attempt_->target, ports_.interfaces());
      machine.OnDirectResult(!sends.empty() && ports_.send_packets(sends));
    } else if (action.kind == WakeAction::Kind::kCheckOnline) {
      ports_.refresh_online(attempt_->target.device_id);
    } else {
      if (attempt_->relay.id != action.relay_id) {
        CloseRelay();
        attempt_->relay.id = action.relay_id;
      }
      attempt_->relay.unasked = true;
      attempt_->relay.request_id.clear();
    }
  }
  AskRelay(now_ms);
  // Máy đã nhận lời được giữ phiên để còn nhắc lại; máy từ chối hay im lặng thì đóng ngay.
  const auto& relay = attempt_->relay;
  if (!relay.id.empty() && (machine.state() != WakeAttempt::State::kRunning ||
                            (machine.asking() != relay.id && machine.sent_through() != relay.id)))
    CloseRelay();
}

void WakeManager::AskRelay(std::int64_t now_ms) {
  auto& [target, machine, relay] = *attempt_;
  if (relay.id.empty() || machine.asking() != relay.id) return;
  const auto session = ports_.status(relay.id).session;
  if (session == SessionState::kConnecting) return;
  if (session != SessionState::kReady) {
    // Chưa có phiên thì mở đúng một lần; phiên hỏng hay tự mất thì chuyển sang máy khác.
    if (session == SessionState::kNone && relay.unasked && !relay.opened && ports_.open_session(relay.id))
      relay.opened = true;
    else
      machine.OnRelayResult(relay.id, RelayStatus::kNoConnection, now_ms);
    return;
  }
  if (!relay.unasked) return;
  const auto peer = FindPeer({PeerRole::kHost, relay.id});
  if (!peer) return;
  if (!peer->capable) {
    machine.OnRelayResult(relay.id, RelayStatus::kNotSupported, now_ms);
    return;
  }
  auto request_id = ports_.request_id();
  if (!ports_.send(PeerRole::kHost, relay.id, peer->session, RequestMessage({request_id, target}))) return;
  relay.unasked = false;
  relay.request_id = std::move(request_id);
}

void WakeManager::CloseRelay() {
  const auto relay = std::exchange(attempt_->relay, {});
  if (relay.opened) ports_.close_session(relay.id);
}

}  // namespace crossdesk::wake
