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
// Probe đăng nhập bằng kProbeId. ID này không phải số nên server không bao giờ
// cấp nó, không có khoá thiết bị nào gắn với nó, và server luôn đòi mật khẩu.
// Sổ ghi ID đã có sẵn đủ số lần từ chối, nên DeviceLogin phải xin ID mới ngay
// trên kết nối này. Khi server gửi challenge cho yêu cầu ID mới, probe dừng mà
// không ký, nên server không tạo thiết bị.
class SignalingProbe {
 public:
  static constexpr char kProbeId[] = "release-gate-probe";
  // Các mốc theo thứ tự; báo cáo ghi mốc xa nhất đã đạt.
  static constexpr char kNone[] = "none";
  static constexpr char kWebSocketOpen[] = "websocket_open";
  static constexpr char kReplacementRequested[] = "replacement_requested";
  static constexpr char kReplacementChallenge[] = "replacement_challenge";

  // Tạo khoá thiết bị và sổ ghi ID trong thư mục profile (phải là thư mục tạm
  // riêng của lần chạy). Ném ngoại lệ khi không tạo được khoá.
  SignalingProbe(const std::filesystem::path& profile, const std::string& endpoint);
  ~SignalingProbe();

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
  void Reach(const char* stage);
  void Finish(bool ok, const std::string& reason);

  std::unique_ptr<TrustedDevices> identity_;
  DeviceLogin login_;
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
