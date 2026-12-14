// Mã hoá và đọc số liệu phiên host gửi qua kênh trạng thái cục bộ của Windows service.
#include "host_links.h"

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace crossdesk::diagnostics {
namespace {

// Tên đường đi trên kênh; Path::kUnknown không có tên nên không được gửi.
constexpr std::array<std::pair<Path, std::string_view>, 3> kPathNames{{
    {Path::kDirect, "direct"},
    {Path::kLan, "lan"},
    {Path::kRelay, "relay"},
}};

// RTT lớn hơn mức này là giá trị hỏng, giống giới hạn của DiagnosticRtt phía desktop.
constexpr std::int64_t kMaxRttMs = 1000000;

std::optional<std::uint64_t> Unsigned(const nlohmann::json& object, const char* key) {
  const auto found = object.find(key);
  if (found == object.end()) return std::nullopt;
  if (found->is_number_unsigned()) return found->get<std::uint64_t>();
  if (found->is_number_integer() && found->get<std::int64_t>() >= 0)
    return static_cast<std::uint64_t>(found->get<std::int64_t>());
  return std::nullopt;
}

std::string Text(const nlohmann::json& object, const char* key) {
  const auto found = object.find(key);
  return found != object.end() && found->is_string() ? found->get<std::string>() : std::string();
}

Path ReadPath(const nlohmann::json& object) {
  const auto name = Text(object, "path");
  for (const auto& [path, known] : kPathNames)
    if (name == known) return path;
  return Path::kUnknown;
}

}  // namespace

nlohmann::json EncodeHostLinks(const HostLinks& links) {
  auto encoded = nlohmann::json::object();
  for (const auto& [id, link] : links) {
    nlohmann::json entry{{"epoch", link.epoch}};
    for (const auto& [path, name] : kPathNames)
      if (link.path == path) entry["path"] = std::string(name);
    if (!link.relay_transport.empty()) entry["relay"] = link.relay_transport;
    if (link.video_packets_sent) entry["packets_sent"] = *link.video_packets_sent;
    if (link.rtt_ms) entry["rtt_ms"] = *link.rtt_ms;
    if (!link.encoder.empty()) entry["encoder"] = link.encoder;
    if (!link.capture_backend.empty()) entry["capture"] = link.capture_backend;
    encoded[id] = std::move(entry);
  }
  return encoded;
}

HostLinks DecodeHostLinks(const nlohmann::json& value,
                          const std::map<std::string, std::uint64_t>& epochs) {
  HostLinks links;
  if (!value.is_object()) return links;
  for (const auto& [id, mirrored] : epochs) {
    const auto found = value.find(id);
    if (found == value.end() || !found->is_object()) continue;
    const auto& entry = *found;
    const auto epoch = Unsigned(entry, "epoch");
    if (!epoch || *epoch != mirrored) continue;
    HostLink link;
    link.epoch = *epoch;
    link.path = ReadPath(entry);
    link.relay_transport = Text(entry, "relay");
    link.video_packets_sent = Unsigned(entry, "packets_sent");
    if (const auto rtt = Unsigned(entry, "rtt_ms"); rtt && *rtt <= static_cast<std::uint64_t>(kMaxRttMs))
      link.rtt_ms = static_cast<int>(*rtt);
    link.encoder = Text(entry, "encoder");
    link.capture_backend = Text(entry, "capture");
    links.emplace(id, std::move(link));
  }
  return links;
}

}  // namespace crossdesk::diagnostics
