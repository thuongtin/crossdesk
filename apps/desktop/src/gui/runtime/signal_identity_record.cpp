#include "runtime/signal_identity_record.h"

#include <algorithm>
#include <cctype>
#include <nlohmann/json.hpp>
#include <system_error>
#include <utility>

#include "private_file.h"
#include "rd_log.h"

namespace crossdesk {
namespace {
constexpr int kVersion = 1;
constexpr int kMaxRejections = 1000;
// Mỗi lần kết nối lại đều xác nhận ID; chỉ ghi lại đĩa khi có thay đổi hoặc
// mốc thời gian đã cũ, để giữ thứ tự loại bỏ mục ít dùng nhất.
constexpr int64_t kRefreshSeconds = 24 * 60 * 60;

// ID trên server không chứa mật khẩu; tệp hỏng hoặc bị sửa tay thì bỏ qua.
bool ValidId(const std::string& id) {
  return id.size() <= 128 && std::all_of(id.begin(), id.end(), [](unsigned char c) {
    return c > 0x20 && c < 0x7f && c != '@';
  });
}
}  // namespace

SignalIdentityRecord::SignalIdentityRecord(std::filesystem::path path)
    : path_(std::move(path)) {
  Load();
}

std::string SignalIdentityRecord::Endpoint(const std::string& host, int port) {
  std::string endpoint = host;
  // Tên máy không phân biệt hoa thường, còn đường dẫn WebSocket phía sau thì có:
  // /TeamA và /teama là hai route khác nhau, không được dùng chung lịch sử.
  const auto host_end = std::min(endpoint.find('/'), endpoint.size());
  std::transform(endpoint.begin(), endpoint.begin() + host_end, endpoint.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return endpoint + ":" + std::to_string(port);
}

bool SignalIdentityRecord::Continuous(const Entry& entry, int64_t now) {
  // Đồng hồ lùi cũng làm chuỗi mất giá trị: không đo được khoảng trống thật.
  return entry.rejected_since <= entry.last_rejected && entry.last_rejected <= now &&
         now - entry.last_rejected <= kRejectionGapSeconds;
}

void SignalIdentityRecord::Load() {
  std::error_code error;
  if (!std::filesystem::exists(path_, error)) return;
  try {
    const auto document = nlohmann::json::parse(private_file::Read(path_));
    if (document.at("version") != kVersion) return;
    for (const auto& [endpoint, value] : document.at("servers").items()) {
      Entry entry;
      entry.confirmed = value.value("confirmed", "");
      entry.rejected = value.value("rejected", "");
      entry.rejections = value.value("rejections", 0);
      entry.rejected_since = value.value("rejected_since", int64_t{0});
      // Thiếu mốc này thì coi chuỗi cũ đã hết hạn.
      entry.last_rejected = value.value("last_rejected", int64_t{0});
      entry.updated = value.value("updated", int64_t{0});
      if (endpoint.size() > 300 || !ValidId(entry.confirmed) || !ValidId(entry.rejected) ||
          entry.rejections < 0 || entry.rejections > kMaxRejections)
        continue;
      if (servers_.size() < kMaxServers) servers_.emplace(endpoint, std::move(entry));
    }
  } catch (const std::exception&) {
    servers_.clear();
    LOG_WARN("Ignoring an unreadable signaling identity record");
  }
}

void SignalIdentityRecord::SaveLocked() const {
  auto servers = nlohmann::json::object();
  for (const auto& [endpoint, entry] : servers_) {
    nlohmann::json value{{"updated", entry.updated}};
    if (!entry.confirmed.empty()) value["confirmed"] = entry.confirmed;
    if (!entry.rejected.empty()) {
      value["rejected"] = entry.rejected;
      value["rejections"] = entry.rejections;
      value["rejected_since"] = entry.rejected_since;
      value["last_rejected"] = entry.last_rejected;
    }
    servers[endpoint] = std::move(value);
  }
  try {
    private_file::Write(path_, nlohmann::json{{"version", kVersion}, {"servers", servers}}.dump());
  } catch (const std::exception&) {
    // Bản trong bộ nhớ vẫn đúng cho phiên này; lần ghi sau sẽ thử lại.
    LOG_WARN("Cannot persist the signaling identity record");
  }
}

SignalIdentityRecord::Entry& SignalIdentityRecord::EntryLocked(const std::string& endpoint) {
  auto found = servers_.find(endpoint);
  if (found != servers_.end()) return found->second;
  if (servers_.size() >= kMaxServers) {
    servers_.erase(std::min_element(servers_.begin(), servers_.end(),
        [](const auto& left, const auto& right) {
          return left.second.updated < right.second.updated;
        }));
  }
  return servers_[endpoint];
}

void SignalIdentityRecord::Confirm(const std::string& endpoint, const std::string& id,
                                   int64_t now) {
  if (id.empty() || !ValidId(id)) return;
  std::lock_guard lock(mutex_);
  auto& entry = EntryLocked(endpoint);
  if (entry.confirmed == id && entry.rejected.empty() && entry.updated <= now &&
      now - entry.updated < kRefreshSeconds)
    return;
  entry = Entry{id, "", 0, 0, 0, now};
  SaveLocked();
}

void SignalIdentityRecord::Reject(const std::string& endpoint, const std::string& id,
                                  int64_t now) {
  if (id.empty() || !ValidId(id)) return;
  std::lock_guard lock(mutex_);
  auto& entry = EntryLocked(endpoint);
  if (entry.rejected != id || !Continuous(entry, now)) {
    entry.rejected = id;
    entry.rejections = 0;
    entry.rejected_since = now;
  }
  entry.rejections = std::min(entry.rejections + 1, kMaxRejections);
  entry.last_rejected = now;
  entry.updated = now;
  SaveLocked();
}

bool SignalIdentityRecord::ShouldReplace(const std::string& endpoint, const std::string& id,
                                         int64_t now) const {
  if (id.empty()) return false;
  std::lock_guard lock(mutex_);
  const auto found = servers_.find(endpoint);
  if (found == servers_.end()) return false;
  const auto& entry = found->second;
  if (entry.rejected != id || entry.rejections < kMinRejections || !Continuous(entry, now))
    return false;
  if (entry.confirmed != id) return true;
  return now - entry.rejected_since >= kConfirmedRejectionSeconds;
}

}  // namespace crossdesk
