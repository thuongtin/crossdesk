// Bản tóm tắt chẩn đoán mà người dùng sao chép từ máy ở xa để gửi kèm báo lỗi.
//
// Ứng dụng desktop (nút "Copy diagnostics" trong About và trên thẻ lỗi kết nối), lệnh
// `crossdesk-cli status` và lệnh `status` của console Linux headless dùng chung một bộ
// định dạng, nên cả ba in cùng các dòng và cùng luật che dữ liệu riêng tư.
//
// Mọi trường văn bản tự do (lỗi, tên bộ mã hoá do máy bên kia gửi, hệ thống bên kia) đi qua
// Redact trước khi in: ID thiết bị, mật khẩu, token, địa chỉ IP, tên máy, email và tên người
// dùng trong đường dẫn home bị thay bằng nhãn trong ngoặc vuông. Số liệu do chính bộ định
// dạng in ra (gói, khung hình, kích thước) không đi qua Redact.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace crossdesk::diagnostics {

enum class Language { kEnglish, kVietnamese };

// Vai trò của máy này trong phiên: đang xem máy khác, hay đang được máy khác xem.
enum class Role { kViewer, kHost };

// Đường đi của luồng media sau khi ICE chọn cặp địa chỉ.
enum class Path { kUnknown, kDirect, kLan, kRelay };

enum class IceState { kUnknown, kGathering, kConnecting, kConnected, kDisconnected, kFailed, kClosed };

struct Session {
  Role role = Role::kViewer;
  IceState ice = IceState::kUnknown;
  Path path = Path::kUnknown;
  // Giao thức tới máy chủ TURN khi đi relay: UDP, TCP hoặc TLS.
  std::string relay_transport;
  std::optional<std::uint64_t> video_packets_received;
  std::optional<std::uint64_t> video_packets_sent;
  std::optional<std::uint64_t> frames_decoded;
  int width = 0;
  int height = 0;
  std::optional<double> fps;
  std::optional<int> rtt_ms;
  std::string capture_backend;
  std::string encoder;
  std::string decoder;
  std::string remote_system;
};

// Phần số liệu của một phiên host mà chỉ tiến trình giữ kết nối MiniRTC mới đo được: đường đi,
// gói video đã gửi, RTT, bộ mã hoá và cách chụp màn hình. Trên Windows có cài service, service
// giữ phiên còn giao diện desktop chỉ có bản phản chiếu, nên service gửi phần này sang qua kênh
// trạng thái cục bộ (xem host_links.h).
struct HostLink {
  // Lần kết nối của máy điều khiển mà số liệu thuộc về; 0 khi số liệu đo tại chỗ.
  std::uint64_t epoch = 0;
  Path path = Path::kUnknown;
  std::string relay_transport;
  std::optional<std::uint64_t> video_packets_sent;
  std::optional<int> rtt_ms;
  std::string encoder;
  std::string capture_backend;
};

struct Display {
  int width = 0;
  int height = 0;
  int scale_percent = 100;
  bool primary = false;
};

// Lần thất bại gần nhất với máy chủ báo hiệu, đọc từ last-failure.json của MiniRTC. Chỉ giữ
// các trường không lộ gì về người dùng; tên máy chủ và request_id bị bỏ ngay lúc đọc.
struct Failure {
  std::string time_utc;
  std::string stage;
  std::string error_code;
  std::string diagnostic_ref;
};

struct Snapshot {
  std::string app_version;
  std::string os;
  std::string arch;
  // UUID ngẫu nhiên mà máy chủ dùng để tìm log của lần kết nối; không gắn với thiết bị.
  std::string diagnostic_id;
  std::string last_error;
  std::optional<Failure> failure;
  std::vector<Display> displays;
  std::vector<Session> sessions;
  // Giá trị riêng mà máy này biết chắc là bí mật (ID của mình và của máy bên kia, mật khẩu,
  // tên máy, tên người dùng). Chúng bị che ở mọi trường tự do, không phân biệt hoa thường.
  std::vector<std::string> known_secrets;
};

// Thay mọi dữ liệu riêng tư trong `text` bằng nhãn như [ID], [IP], [host], [hidden].
std::string Redact(std::string_view text, const std::vector<std::string>& known_secrets);

// Đọc báo cáo hiện tại của MiniRTC ({"diagnostic_id": ..., "server": ...}); chỉ trả về
// diagnostic_id khi nó đúng là UUID, còn lại trả chuỗi rỗng.
std::string ParseDiagnosticId(std::string_view json);

// Đọc last-failure.json của MiniRTC; bỏ server và request_id, kiểm từng trường theo bộ ký tự
// mà MiniRTC ghi ra để một tệp bị sửa tay không đưa được văn bản tuỳ ý vào báo cáo.
std::optional<Failure> ParseFailureReport(std::string_view json);

std::string Format(const Snapshot& snapshot, Language language);

// Tên và phiên bản hệ điều hành, không có tên máy.
std::string OperatingSystem();

// Nhãn hệ điều hành Linux từ PRETTY_NAME của /etc/os-release và uname. Chỉ giữ phần số đầu của
// phiên bản kernel, tối đa ba phần: "6.6.87.2-microsoft-standard-WSL2" có bốn phần số giống một
// địa chỉ IPv4 và hậu tố giống một token, nên để nguyên thì luật che biến nó thành "[IP][hidden]".
std::string LinuxSystemLabel(std::string_view pretty_name, std::string_view kernel_name,
                             std::string_view kernel_release);

// Kiến trúc mà bản build này nhắm tới, kèm ghi chú khi chạy qua Rosetta.
std::string Architecture();

// Tên máy và tên người dùng của máy này, để thêm vào known_secrets.
std::vector<std::string> LocalSecrets();

}  // namespace crossdesk::diagnostics
