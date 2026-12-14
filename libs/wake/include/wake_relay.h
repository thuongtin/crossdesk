// Nhờ một máy khác đánh thức hộ: thông điệp trên kênh điều khiển, chọn máy nhờ, và quyết định của
// máy được nhờ.
//
// Máy được nhờ chỉ làm đúng một việc: gửi magic packet tới MAC của một máy nó đã biết, trên LAN của
// chính nó. Yêu cầu không mang địa chỉ đích, cổng hay payload nào để lợi dụng.
#pragma once

#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

#include "wake_record.h"

namespace crossdesk::wake {

// Khả năng được báo bằng một khoá riêng trong thông tin máy. Bản CrossDesk cũ, bản upstream và app
// điện thoại không có khoá này nên không bao giờ nhận thông điệp wake_*.
inline constexpr const char* kCapabilityKey = "wake_on_lan_version";
inline constexpr int kCapabilityVersion = 1;
inline constexpr std::size_t kMaxMessageSize = 4096;

void AddCapability(nlohmann::json& host_information);
bool HasCapability(const nlohmann::json& host_information);

enum class RelayStatus {
  kSent,
  kNotAuthorized,
  kUnknownTarget,
  kNotSameLan,
  kRateLimited,
  kSendFailed,
  // Hai lý do do chính máy yêu cầu kết luận; không bao giờ đi qua mạng.
  kNotSupported,
  kNoConnection
};
const char* RelayStatusName(RelayStatus status);

struct WakeRequest {
  std::string request_id;
  WakeRecord target;
};
struct WakeResult {
  std::string request_id;
  RelayStatus status = RelayStatus::kSendFailed;
};

// Tên loại thông điệp, hoặc chuỗi rỗng khi văn bản không phải thông điệp wake_*. Dùng để kênh điều
// khiển biết có nên tự xử lý hay chuyển tiếp cho bộ đọc cũ.
std::string MessageType(const nlohmann::json& message);
nlohmann::json RecordMessage(const WakeRecord& record);
nlohmann::json RequestMessage(const WakeRequest& request);
nlohmann::json ResultMessage(const WakeResult& result);
std::optional<WakeRecord> ReadRecordMessage(const nlohmann::json& message, const SignatureCheck& check);
std::optional<WakeRequest> ReadRequestMessage(const nlohmann::json& message, const SignatureCheck& check);
std::optional<WakeResult> ReadResultMessage(const nlohmann::json& message);

// Máy có thể nhờ, nhìn từ máy yêu cầu.
struct RelayCandidate {
  WakeRecord record;
  bool online = false;
  bool session_open = false;
  // Kết nối được mà không cần hỏi người dùng: đã có phiên hoặc đã lưu mật khẩu.
  bool can_connect = false;
  // Phiên đang mở cho biết máy đó có hỗ trợ hay không; chưa có phiên thì chưa biết.
  std::optional<bool> supports_wake;
};
struct RelayChoice {
  std::string device_id;
  LanMatch match = LanMatch::kNone;
  bool operator==(const RelayChoice& other) const { return device_id == other.device_id && match == other.match; }
};
// Các máy nhờ được, máy nên thử trước đứng đầu: chắc chắn cùng LAN trước, rồi máy đang có phiên,
// rồi hồ sơ mới nhất. ID thiết bị phá thế hoà để kết quả ổn định.
std::vector<RelayChoice> RankRelays(const WakeRecord& target, const std::vector<RelayCandidate>& candidates);

// Giới hạn số lần một máy điều khiển được nhờ gửi. Thời gian là mili giây đơn điệu.
class RateLimiter {
 public:
  static constexpr std::int64_t kTargetIntervalMs = 10'000;
  static constexpr std::int64_t kWindowMs = 10 * 60'000;
  static constexpr std::size_t kMaxPerRequester = 30;
  static constexpr std::size_t kMaxTotal = 60;
  bool Allow(const std::string& requester, const std::string& target, std::int64_t now_ms);

 private:
  struct Grant {
    std::int64_t at;
    std::string requester, target;
  };
  std::deque<Grant> grants_;
};

struct RelayDecision {
  RelayStatus status = RelayStatus::kNotAuthorized;
  // Chỉ khác rỗng khi status là kSent: nghĩa là được phép gửi, chưa phải đã gửi.
  std::vector<LocalSend> sends;
};
// `requester_key` là khoá đã được xác minh bằng chữ ký của máy yêu cầu, rỗng khi chưa xác minh.
RelayDecision DecideRelay(const WakeRequest& request, const std::string& requester_key,
                          const std::function<bool(const std::string& public_key)>& is_trusted,
                          const RecordBook& own_records, const std::vector<LanInterface>& local,
                          RateLimiter& limiter, std::int64_t now_ms);

}  // namespace crossdesk::wake
