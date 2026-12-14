#include "wake_relay.h"

#include <algorithm>
#include <array>
#include <tuple>
#include <utility>

namespace crossdesk::wake {
namespace {

using nlohmann::json;

constexpr int kMessageVersion = 1;
constexpr std::array<std::pair<RelayStatus, const char*>, 6> kStatusNames{{
    {RelayStatus::kSent, "sent"},
    {RelayStatus::kNotAuthorized, "not_authorized"},
    {RelayStatus::kUnknownTarget, "unknown_target"},
    {RelayStatus::kNotSameLan, "not_same_lan"},
    {RelayStatus::kRateLimited, "rate_limited"},
    {RelayStatus::kSendFailed, "send_failed"},
}};

// Chuỗi ở `key`, hoặc rỗng khi thiếu hay sai kiểu: peer có thể gửi bất cứ thứ gì.
std::string Text(const json& object, const char* key) {
  if (!object.is_object()) return {};
  const auto it = object.find(key);
  return it != object.end() && it->is_string() ? it->get<std::string>() : std::string{};
}

bool IsMessage(const json& message, const char* type) {
  if (Text(message, "type") != type) return false;
  const auto version = message.find("version");
  return version != message.end() && version->is_number_integer() && *version == kMessageVersion;
}

bool IsRequestId(const std::string& id) {
  return id.size() >= 8 && id.size() <= 64 && std::all_of(id.begin(), id.end(), [](char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
  });
}

}  // namespace

void AddCapability(json& host_information) { host_information[kCapabilityKey] = kCapabilityVersion; }

bool HasCapability(const json& host_information) {
  if (!host_information.is_object()) return false;
  const auto it = host_information.find(kCapabilityKey);
  return it != host_information.end() && it->is_number_integer() && *it >= kCapabilityVersion;
}

const char* RelayStatusName(RelayStatus status) {
  for (const auto& [value, name] : kStatusNames)
    if (value == status) return name;
  return "send_failed";
}

std::string MessageType(const json& message) {
  auto type = Text(message, "type");
  return type.rfind("wake_", 0) == 0 ? type : std::string{};
}

json RecordMessage(const WakeRecord& record) {
  return {{"type", "wake_record"}, {"version", kMessageVersion}, {"record", RecordToJson(record)}};
}

json RequestMessage(const WakeRequest& request) {
  return {{"type", "wake_request"},
          {"version", kMessageVersion},
          {"request_id", request.request_id},
          {"record", RecordToJson(request.target)}};
}

json ResultMessage(const WakeResult& result) {
  return {{"type", "wake_result"},
          {"version", kMessageVersion},
          {"request_id", result.request_id},
          {"status", RelayStatusName(result.status)}};
}

std::optional<WakeRecord> ReadRecordMessage(const json& message, const SignatureCheck& check) {
  if (!IsMessage(message, "wake_record") || !message.contains("record")) return std::nullopt;
  return RecordFromJson(message["record"], check);
}

std::optional<WakeRequest> ReadRequestMessage(const json& message, const SignatureCheck& check) {
  if (!IsMessage(message, "wake_request") || !message.contains("record")) return std::nullopt;
  auto id = Text(message, "request_id");
  if (!IsRequestId(id)) return std::nullopt;
  auto record = RecordFromJson(message["record"], check);
  if (!record) return std::nullopt;
  return WakeRequest{std::move(id), std::move(*record)};
}

std::optional<WakeResult> ReadResultMessage(const json& message) {
  if (!IsMessage(message, "wake_result")) return std::nullopt;
  auto id = Text(message, "request_id");
  if (!IsRequestId(id)) return std::nullopt;
  const auto name = Text(message, "status");
  // Trạng thái lạ đến từ bản mới hơn: coi như không gửi được để thử máy khác.
  auto status = RelayStatus::kSendFailed;
  for (const auto& [value, text] : kStatusNames)
    if (name == text) status = value;
  return WakeResult{std::move(id), status};
}

std::vector<RelayChoice> RankRelays(const WakeRecord& target, const std::vector<RelayCandidate>& candidates) {
  struct Ranked {
    RelayChoice choice;
    bool session_open;
    std::int64_t issued_at;
  };
  std::vector<Ranked> ranked;
  for (const auto& item : candidates) {
    const auto& record = item.record;
    if (record.device_id == target.device_id || record.public_key == target.public_key) continue;
    if (!item.session_open && !(item.online && item.can_connect)) continue;
    if (item.supports_wake == false) continue;
    const auto match = MatchLan(target, record);
    if (match != LanMatch::kNone) ranked.push_back({{record.device_id, match}, item.session_open, record.issued_at});
  }
  std::sort(ranked.begin(), ranked.end(), [](const Ranked& a, const Ranked& b) {
    return std::tuple(-static_cast<int>(a.choice.match), !a.session_open, -a.issued_at, a.choice.device_id) <
           std::tuple(-static_cast<int>(b.choice.match), !b.session_open, -b.issued_at, b.choice.device_id);
  });
  std::vector<RelayChoice> choices;
  for (auto& item : ranked)
    if (std::none_of(choices.begin(), choices.end(),
                     [&](const RelayChoice& choice) { return choice.device_id == item.choice.device_id; }))
      choices.push_back(std::move(item.choice));
  return choices;
}

bool RateLimiter::Allow(const std::string& requester, const std::string& target, std::int64_t now_ms) {
  while (!grants_.empty() && now_ms - grants_.front().at >= kWindowMs) grants_.pop_front();
  std::size_t from_requester = 0;
  for (const auto& grant : grants_) {
    if (grant.target == target && now_ms - grant.at < kTargetIntervalMs) return false;
    from_requester += grant.requester == requester;
  }
  if (from_requester >= kMaxPerRequester || grants_.size() >= kMaxTotal) return false;
  grants_.push_back({now_ms, requester, target});
  return true;
}

RelayDecision DecideRelay(const WakeRequest& request, const std::string& requester_key,
                          const std::function<bool(const std::string&)>& is_trusted,
                          const RecordBook& own_records, const std::vector<LanInterface>& local,
                          RateLimiter& limiter, std::int64_t now_ms) {
  if (requester_key.empty() || !is_trusted || !is_trusted(requester_key)) return {RelayStatus::kNotAuthorized, {}};
  // Máy yêu cầu đang thức, nên hồ sơ do chính nó ký chỉ có thể là cách gửi gói tới một MAC tuỳ ý.
  if (request.target.public_key == requester_key) return {RelayStatus::kNotAuthorized, {}};
  // MAC chỉ được dùng khi máy này đã biết khoá ký hồ sơ: khoá đó nằm trong danh sách tin cậy của nó, hoặc
  // chính nó từng nhận hồ sơ ký bằng khoá đó. Chữ ký hợp lệ của một khoá lạ là chưa đủ, vì ai cũng tự sinh
  // được khoá; và chỉ đọc đúng ID thì không chứng tỏ máy đích đã đưa hồ sơ của nó cho máy yêu cầu.
  const auto* own = own_records.Find(request.target.device_id);
  if (own && own->public_key != request.target.public_key) own = nullptr;
  if (!own && !is_trusted(request.target.public_key)) return {RelayStatus::kUnknownTarget, {}};
  auto target = request.target;
  // Cả hai hồ sơ đều do chính máy đích ký, và `issued_at` theo đồng hồ của máy đích nên không cho
  // biết bản nào mới hơn khi đồng hồ đó từng chạy lùi. Gửi tới card mạng của cả hai bản.
  if (own) target.endpoints.insert(target.endpoints.end(), own->endpoints.begin(), own->endpoints.end());
  auto sends = PlanLocalSends(target, local);
  if (sends.empty()) return {RelayStatus::kNotSameLan, {}};
  if (!limiter.Allow(requester_key, target.public_key, now_ms)) return {RelayStatus::kRateLimited, {}};
  return {RelayStatus::kSent, std::move(sends)};
}

}  // namespace crossdesk::wake
