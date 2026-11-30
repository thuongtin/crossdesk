#ifndef _SIGNALING_PROBE_H_
#define _SIGNALING_PROBE_H_

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <mutex>
#include <nlohmann/json.hpp>
#include <string>

#include "minirtc.h"
#include "runtime/device_login.h"

namespace crossdesk {
class TrustedDevices;

// Bước kiểm của release gate: chứng minh app đã build mở được kết nối TLS tới
// signaling server và đi đúng đường khôi phục ID bị từ chối, mà không đăng ký
// thiết bị nào trên server.
//
// Probe đi đúng đường của máy mang ID do server upstream cấp: đăng nhập bằng
// kProbeId kèm mật khẩu đã lưu (kProbePassword). ID này không phải số nên
// server không bao giờ cấp nó và không có khoá thiết bị nào gắn với nó; server
// đòi mật khẩu, nhận chữ ký kèm mật khẩu rồi trả AUTHENTICATION_FAILED. Server
// từ chối ID lạ trước khi kiểm mật khẩu, nên lần thử này không chạm bộ đếm sai
// mật khẩu. Sổ ghi ID đã có sẵn đủ số lần từ chối, nên DeviceLogin phải xin ID
// mới ngay trên kết nối này. Khi server gửi challenge cho yêu cầu ID mới, probe
// dừng mà không ký, nên server không tạo thiết bị.
class SignalingProbe {
 public:
  static constexpr char kProbeId[] = "release-gate-probe";
  // Mật khẩu giả, không phải bí mật: chỉ để app gửi mật khẩu như máy thật.
  static constexpr char kProbePassword[] = "000000";
  // Các mốc theo thứ tự; báo cáo ghi mốc xa nhất đã đạt.
  static constexpr char kNone[] = "none";
  static constexpr char kWebSocketOpen[] = "websocket_open";
  static constexpr char kPasswordSent[] = "password_sent";
  static constexpr char kReplacementRequested[] = "replacement_requested";
  static constexpr char kReplacementChallenge[] = "replacement_challenge";

  // Tạo khoá thiết bị và sổ ghi ID trong thư mục profile (phải là thư mục tạm
  // riêng của lần chạy) cho server `host:port`. Sổ ghi được gắn qua đúng hàm mà
  // app dùng cho server mặc định (DeviceLogin::TrackIdentityIf). Ném ngoại lệ khi
  // không tạo được khoá.
  SignalingProbe(const std::filesystem::path& profile, const std::string& host, int port);
  ~SignalingProbe();

  // Chuỗi user_id truyền cho MiniRTC: ID kèm mật khẩu đã lưu, như app thật.
  static std::string LoginId();

  // Cùng hợp đồng với MiniRtcOnSignalExchange.
  int Exchange(MiniRtcSignalExchangeStage stage, const char* message, size_t size,
               char* response, size_t capacity);
  void Status(MiniRtcSignalStatus status);
  // Đánh dấu thất bại từ bên ngoài, ví dụ không tạo được peer.
  void Fail(const std::string& reason);
  // Chờ tới khi có kết luận; trả false khi hết hạn.
  bool Wait(std::chrono::milliseconds timeout);
  bool Done() const;
  bool Ok() const;
  // reached, ok, error, signal_status; không chứa khoá hay mật khẩu.
  nlohmann::json Report() const;

 private:
  int Incoming(const nlohmann::json& message, char* response, size_t capacity);
  // Chuyển thông điệp của server cho DeviceLogin và kiểm câu trả lời của app.
  int Answer(const nlohmann::json& message, char* response, size_t capacity,
             const std::string& user_id, bool signed_login, const char* stage,
             const char* missing, const char* unexpected);
  std::string Reached() const;
  void Reach(const char* stage);
  void Finish(bool ok, const std::string& reason);

  std::unique_ptr<TrustedDevices> identity_;
  DeviceLogin login_;
  bool tracked_ = false;
  mutable std::mutex mutex_;
  std::condition_variable changed_;
  bool done_ = false;
  bool ok_ = false;
  std::string reached_ = kNone;
  std::string error_;
  std::string signal_status_ = "none";
};

}  // namespace crossdesk

#endif
