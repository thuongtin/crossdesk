// Hồ sơ đánh thức: những gì một máy cho phép thiết bị tin cậy của nó biết để gọi nó dậy sau này.
//
// Máy đích tự lập hồ sơ, ký bằng khoá thiết bị và chỉ gửi cho máy điều khiển đã được xác minh và
// nằm trong danh sách tin cậy. Chữ ký cho phép máy chuyển tiếp biết MAC đến từ chính máy đích chứ
// không phải do máy yêu cầu bịa ra. Thư viện không tự ký: ứng dụng truyền hàm ký và kiểm chữ ký
// vào, nên phần này không phụ thuộc OpenSSL.
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "wake_packet.h"

namespace crossdesk::wake {

inline constexpr std::size_t kMaxEndpoints = 8;
// Sổ đầy toàn hồ sơ dài nhất vẫn phải nhỏ hơn kMaxBookSize, là mức mà ứng dụng còn đọc lại được.
inline constexpr std::size_t kMaxRecords = 48;
inline constexpr std::size_t kMaxBookSize = 64 * 1024;

// Một card mạng của máy đích có thể nhận magic packet.
struct LanEndpoint {
  MacAddress mac{};
  Ipv4Address network = 0;
  int prefix = 0;
  // Nhãn 16 bit của router (4 chữ số hex), rỗng khi không biết. Đủ để phân biệt nhà với văn
  // phòng khi cả hai dùng 192.168.1.0/24, nhưng không đủ để suy ra MAC của router.
  std::string gateway_tag;
  // Không dùng `= default`: CLI nhập header này ở C++17.
  bool operator==(const LanEndpoint& other) const {
    return mac == other.mac && network == other.network && prefix == other.prefix && gateway_tag == other.gateway_tag;
  }
};

// Card mạng đang hoạt động của máy này.
struct LanInterface {
  unsigned index = 0;
  MacAddress mac{};
  Ipv4Address address = 0;
  int prefix = 0;
  std::string gateway_tag;
};

struct WakeRecord {
  std::string device_id;
  std::string public_key;
  // Giây Unix theo đồng hồ của máy đích.
  std::int64_t issued_at = 0;
  std::vector<LanEndpoint> endpoints;
  std::string signature;
  bool operator==(const WakeRecord& other) const {
    return device_id == other.device_id && public_key == other.public_key && issued_at == other.issued_at &&
           endpoints == other.endpoints && signature == other.signature;
  }
};

using Signer = std::function<std::string(std::string_view transcript)>;
using SignatureCheck = std::function<bool(const std::string& public_key, std::string_view transcript,
                                          const std::string& signature)>;

std::string GatewayTag(const MacAddress& gateway);

// Hồ sơ của máy này từ các card mạng đang hoạt động; nullopt khi không có card nào dùng được.
std::optional<WakeRecord> MakeRecord(const std::string& device_id, const std::string& public_key,
                                     std::int64_t issued_at, const std::vector<LanInterface>& interfaces,
                                     const Signer& sign);
// Văn bản được ký: có nhãn mục đích riêng nên chữ ký không dùng lẫn với giao thức khác.
std::string RecordTranscript(const WakeRecord& record);

nlohmann::json RecordToJson(const WakeRecord& record);
// Chỉ nhận hồ sơ đúng dạng và đúng chữ ký; dữ liệu từ peer không bao giờ làm ném ngoại lệ ra ngoài.
std::optional<WakeRecord> RecordFromJson(const nlohmann::json& value, const SignatureCheck& check);

enum class LanMatch { kNone, kPossible, kSame };
// kSame: cùng mạng con và cùng router. kPossible: cùng mạng con nhưng một bên không biết router.
LanMatch MatchLan(const LanEndpoint& target, const std::string& gateway_tag, Ipv4Address address, int prefix);
LanMatch MatchLan(const WakeRecord& target, const std::vector<LanInterface>& local);
LanMatch MatchLan(const WakeRecord& target, const WakeRecord& relay);

// Từng lần gửi trong LAN: card mạng của máy này và MAC của máy đích, không lặp.
struct LocalSend {
  LanInterface adapter;
  MacAddress mac{};
};
std::vector<LocalSend> PlanLocalSends(const WakeRecord& target, const std::vector<LanInterface>& local);

// Sổ hồ sơ của máy này, khoá theo ID thiết bị. Ứng dụng tự đọc ghi tệp.
//
// ID do máy chủ báo hiệu cấp nên chỉ có nghĩa trong máy chủ đó: cùng một số ở máy chủ khác là máy khác.
// Sổ giữ hồ sơ của mọi máy chủ, còn mọi hàm tìm, thêm, xoá chỉ thấy máy chủ đang chọn.
class RecordBook {
 public:
  using Records = std::map<std::string, WakeRecord>;

  // `server` là mã băm của máy chủ (64 chữ số hex thường), hoặc rỗng. Trả true khi lựa chọn đổi.
  bool SelectServer(const std::string& server);
  // Không có hồ sơ nào ở bất kỳ máy chủ nào.
  bool Empty() const;

  // Trả true khi sổ đổi. Chỉ đưa vào đây hồ sơ mà phiên kết nối tới đúng máy đó vừa gửi: hồ sơ ấy
  // luôn thắng bản đã lưu, kể cả khi đổi khoá hay `issued_at` nhỏ hơn. Nếu tin đồng hồ của máy đích
  // thì một lần đồng hồ chạy sai về tương lai sẽ làm hồ sơ cũ không bao giờ thay được.
  bool Put(const WakeRecord& record);
  bool Remove(const std::string& device_id);
  const WakeRecord* Find(const std::string& device_id) const;
  const Records& All() const { return servers_.at(server_); }

  std::string Dump() const;
  // Bỏ qua từng mục hỏng thay vì bỏ cả sổ; trả false khi văn bản không phải sổ hồ sơ. Máy chủ đang chọn
  // được lưu cùng sổ, nên `crossdesk-cli` đọc đúng phần mà ứng dụng đang dùng.
  bool Load(std::string_view text, const SignatureCheck& check);

 private:
  // Máy chủ đang chọn luôn có mặt, kể cả khi chưa có hồ sơ nào.
  std::map<std::string, Records> servers_{{std::string(), Records()}};
  std::string server_;
};

}  // namespace crossdesk::wake
