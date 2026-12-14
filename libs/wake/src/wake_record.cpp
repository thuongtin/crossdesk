#include "wake_record.h"

#include <algorithm>
#include <utility>

namespace crossdesk::wake {
namespace {

using nlohmann::json;

constexpr int kRecordVersion = 1;

bool IsLowerHex(std::string_view text, std::size_t size) {
  return text.size() == size && std::all_of(text.begin(), text.end(), [](char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
  });
}

bool IsDeviceId(std::string_view id) {
  return !id.empty() && id.size() <= 64 && std::all_of(id.begin(), id.end(), [](char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-' || c == '_';
  });
}

bool IsGatewayTag(std::string_view tag) { return tag.empty() || IsLowerHex(tag, 4); }

json EndpointToJson(const LanEndpoint& endpoint) {
  return {{"mac", FormatMac(endpoint.mac)},
          {"network", FormatIpv4(endpoint.network)},
          {"prefix", endpoint.prefix},
          {"gateway", endpoint.gateway_tag}};
}

std::optional<LanEndpoint> EndpointFromJson(const json& value) {
  const auto mac = ParseMac(value.at("mac").get_ref<const std::string&>());
  const auto network = ParseIpv4(value.at("network").get_ref<const std::string&>());
  const auto& prefix = value.at("prefix");
  const auto& gateway = value.at("gateway").get_ref<const std::string&>();
  if (!mac || !IsWakeableMac(*mac) || !network || !prefix.is_number_integer() || !IsGatewayTag(gateway))
    return std::nullopt;
  const auto bits = prefix.get<std::int64_t>();
  if (bits < 0 || bits > 32 || !IsLanPrefix(static_cast<int>(bits)) ||
      NetworkOf(*network, static_cast<int>(bits)) != *network)
    return std::nullopt;
  return LanEndpoint{*mac, *network, static_cast<int>(bits), gateway};
}

}  // namespace

std::string GatewayTag(const MacAddress& gateway) {
  if (!IsWakeableMac(gateway)) return {};
  // FNV-1a 64 bit rồi gập còn 16 bit. Không cần hàm băm mật mã: phần giữ kín nằm ở chỗ chỉ còn
  // 16 bit, nên mỗi nhãn ứng với hàng tỷ địa chỉ MAC.
  std::uint64_t hash = 14695981039346656037ull;
  const auto mix = [&](std::uint8_t byte) { hash = (hash ^ byte) * 1099511628211ull; };
  for (const char c : std::string_view("crossdesk.wake-gateway.v1")) mix(static_cast<std::uint8_t>(c));
  for (const auto byte : gateway) mix(byte);
  const auto folded = static_cast<unsigned>((hash ^ hash >> 16 ^ hash >> 32 ^ hash >> 48) & 0xFFFF);
  constexpr char digits[] = "0123456789abcdef";
  return {digits[folded >> 12], digits[folded >> 8 & 15], digits[folded >> 4 & 15], digits[folded & 15]};
}

std::optional<WakeRecord> MakeRecord(const std::string& device_id, const std::string& public_key,
                                     std::int64_t issued_at, const std::vector<LanInterface>& interfaces,
                                     const Signer& sign) {
  if (!IsDeviceId(device_id) || !sign) return std::nullopt;
  WakeRecord record{device_id, public_key, issued_at, {}, {}};
  for (const auto& item : interfaces) {
    if (!IsWakeableMac(item.mac) || !IsLanPrefix(item.prefix)) continue;
    const LanEndpoint endpoint{item.mac, NetworkOf(item.address, item.prefix), item.prefix, item.gateway_tag};
    if (std::find(record.endpoints.begin(), record.endpoints.end(), endpoint) == record.endpoints.end() &&
        record.endpoints.size() < kMaxEndpoints)
      record.endpoints.push_back(endpoint);
  }
  if (record.endpoints.empty()) return std::nullopt;
  record.signature = sign(RecordTranscript(record));
  return record;
}

std::string RecordTranscript(const WakeRecord& record) {
  auto endpoints = json::array();
  for (const auto& endpoint : record.endpoints)
    endpoints.push_back(json::array({FormatMac(endpoint.mac), FormatIpv4(endpoint.network), endpoint.prefix,
                                     endpoint.gateway_tag}));
  return json::array({"crossdesk.wake-record.v1", record.public_key, record.device_id, record.issued_at,
                      std::move(endpoints)})
      .dump();
}

json RecordToJson(const WakeRecord& record) {
  auto endpoints = json::array();
  for (const auto& endpoint : record.endpoints) endpoints.push_back(EndpointToJson(endpoint));
  return {{"version", kRecordVersion},       {"device_id", record.device_id},
          {"public_key", record.public_key}, {"issued_at", record.issued_at},
          {"endpoints", std::move(endpoints)}, {"signature", record.signature}};
}

std::optional<WakeRecord> RecordFromJson(const json& value, const SignatureCheck& check) {
  try {
    if (!check || !value.is_object() || value.at("version") != kRecordVersion ||
        !value.at("issued_at").is_number_integer() || !value.at("endpoints").is_array())
      return std::nullopt;
    WakeRecord record;
    record.device_id = value.at("device_id").get<std::string>();
    record.public_key = value.at("public_key").get<std::string>();
    record.issued_at = value.at("issued_at").get<std::int64_t>();
    record.signature = value.at("signature").get<std::string>();
    const auto& endpoints = value.at("endpoints");
    if (!IsDeviceId(record.device_id) || !IsLowerHex(record.public_key, 64) ||
        !IsLowerHex(record.signature, 128) || record.issued_at < 0 || endpoints.empty() ||
        endpoints.size() > kMaxEndpoints)
      return std::nullopt;
    for (const auto& item : endpoints) {
      auto endpoint = EndpointFromJson(item);
      if (!endpoint) return std::nullopt;
      record.endpoints.push_back(std::move(*endpoint));
    }
    if (!check(record.public_key, RecordTranscript(record), record.signature)) return std::nullopt;
    return record;
  } catch (const std::exception&) {
    return std::nullopt;
  }
}

LanMatch MatchLan(const LanEndpoint& target, const std::string& gateway_tag, Ipv4Address address, int prefix) {
  if (!IsLanPrefix(prefix) || !IsLanPrefix(target.prefix)) return LanMatch::kNone;
  // Hai máy cùng LAN có thể đặt prefix lệch nhau, nên so theo prefix ngắn hơn.
  const int shared = std::min(prefix, target.prefix);
  if (NetworkOf(address, shared) != NetworkOf(target.network, shared)) return LanMatch::kNone;
  if (gateway_tag.empty() || target.gateway_tag.empty()) return LanMatch::kPossible;
  return gateway_tag == target.gateway_tag ? LanMatch::kSame : LanMatch::kNone;
}

LanMatch MatchLan(const WakeRecord& target, const std::vector<LanInterface>& local) {
  auto best = LanMatch::kNone;
  for (const auto& endpoint : target.endpoints)
    for (const auto& item : local)
      best = std::max(best, MatchLan(endpoint, item.gateway_tag, item.address, item.prefix));
  return best;
}

LanMatch MatchLan(const WakeRecord& target, const WakeRecord& relay) {
  auto best = LanMatch::kNone;
  for (const auto& endpoint : target.endpoints)
    for (const auto& item : relay.endpoints)
      best = std::max(best, MatchLan(endpoint, item.gateway_tag, item.network, item.prefix));
  return best;
}

std::vector<LocalSend> PlanLocalSends(const WakeRecord& target, const std::vector<LanInterface>& local) {
  std::vector<LocalSend> sends;
  for (const auto& item : local)
    for (const auto& endpoint : target.endpoints) {
      if (MatchLan(endpoint, item.gateway_tag, item.address, item.prefix) == LanMatch::kNone) continue;
      const bool repeated = std::any_of(sends.begin(), sends.end(), [&](const LocalSend& send) {
        return send.mac == endpoint.mac && send.adapter.index == item.index &&
               send.adapter.address == item.address;
      });
      if (!repeated) sends.push_back({item, endpoint.mac});
    }
  return sends;
}

bool RecordBook::Put(const WakeRecord& record, bool replace_key) {
  const auto it = records_.find(record.device_id);
  if (it == records_.end()) {
    if (records_.size() >= kMaxRecords) {
      const auto oldest = std::min_element(records_.begin(), records_.end(), [](const auto& a, const auto& b) {
        return a.second.issued_at < b.second.issued_at;
      });
      records_.erase(oldest);
    }
    records_.emplace(record.device_id, record);
    return true;
  }
  const bool same_key = it->second.public_key == record.public_key;
  if (same_key ? record.issued_at < it->second.issued_at || record == it->second : !replace_key) return false;
  it->second = record;
  return true;
}

bool RecordBook::Remove(const std::string& device_id) { return records_.erase(device_id) != 0; }

const WakeRecord* RecordBook::Find(const std::string& device_id) const {
  const auto it = records_.find(device_id);
  return it == records_.end() ? nullptr : &it->second;
}

std::string RecordBook::Dump() const {
  auto records = json::array();
  for (const auto& [id, record] : records_) records.push_back(RecordToJson(record));
  return json{{"version", kRecordVersion}, {"records", std::move(records)}}.dump();
}

bool RecordBook::Load(std::string_view text, const SignatureCheck& check) {
  const auto document = json::parse(text.begin(), text.end(), nullptr, false);
  if (!document.is_object() || !document.contains("records") || !document["records"].is_array() ||
      document.value("version", json{}) != kRecordVersion)
    return false;
  std::map<std::string, WakeRecord> loaded;
  for (const auto& item : document["records"]) {
    if (loaded.size() >= kMaxRecords) break;
    if (auto record = RecordFromJson(item, check)) loaded.insert_or_assign(record->device_id, std::move(*record));
  }
  records_ = std::move(loaded);
  return true;
}

}  // namespace crossdesk::wake
