#include "runtime/signaling_check.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <nlohmann/json.hpp>
#include <random>
#include <string>
#include <system_error>

#include "config_center.h"
#include "minirtc.h"
#include "rd_log.h"
#include "runtime/signal_identity_record.h"
#include "runtime/signaling_probe.h"

namespace crossdesk {
namespace {
// Server đóng challenge sau 10 giây; 30 giây tính từ lúc lệnh bắt đầu đủ cho
// việc tạo khoá, DNS, TLS và một lần nối lại.
constexpr auto kTimeout = std::chrono::seconds(30);

#if defined(_WIN32)
constexpr char kPlatform[] = "windows";
#elif defined(__APPLE__)
constexpr char kPlatform[] = "macos";
#else
constexpr char kPlatform[] = "linux";
#endif

std::string RandomSuffix() {
  std::random_device device;
  char text[17]{};
  std::snprintf(text, sizeof(text), "%08x%08x", device(), device());
  return text;
}

int OnExchange(MiniRtcSignalExchangeStage stage, const char* message, size_t size,
               char* response, size_t capacity, void* user_data) {
  return static_cast<SignalingProbe*>(user_data)->Exchange(stage, message, size, response,
                                                            capacity);
}

void OnSignalStatus(MiniRtcSignalStatus status, const char*, const size_t, void* user_data) {
  static_cast<SignalingProbe*>(user_data)->Status(status);
}

void OnConnectionStatus(MiniRtcConnectionStatus, const char*, const size_t, void*) {}

void OnNetStatusReport(const char*, const size_t, MiniRtcTraversalMode,
                       const MiniRtcNetTrafficStats*, const char*, const size_t, void*) {}

bool WriteReport(const std::filesystem::path& path, const nlohmann::json& report) {
  std::error_code error;
  if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), error);
  std::ofstream file(path, std::ios::binary | std::ios::trunc);
  file << report.dump(2) << '\n';
  file.close();
  return static_cast<bool>(file);
}
}  // namespace

int RunSignalingCheck(const char* report_path) {
  const auto started = std::chrono::steady_clock::now();
  nlohmann::json report{{"format", 1}, {"app_version", CROSSDESK_VERSION},
                        {"platform", kPlatform}, {"reached", SignalingProbe::kNone},
                        {"ok", false}};
  const std::filesystem::path output(report_path);
  std::error_code error;
  // Hồ sơ tạm riêng cho mỗi lần chạy: khoá, sổ ID và log không lẫn với dữ
  // liệu thật của người dùng trên máy build.
  const auto root = std::filesystem::temp_directory_path(error) /
                    ("crossdesk-signaling-check-" + RandomSuffix());
  if (error || !std::filesystem::create_directories(root / "logs", error)) {
    report["error"] = "cannot create a temporary profile";
    return WriteReport(output, report) ? 1 : 2;
  }

  std::unique_ptr<SignalingProbe> probe;
  std::string host;
  int port = 0;
  try {
    InitLogger((root / "logs").string());
    ConfigCenter config((root / "config.ini").string());
    host = config.GetDefaultServerHost();
    port = config.GetDefaultSignalServerPort();
    const auto endpoint = SignalIdentityRecord::Endpoint(host, port);
    report["endpoint"] = endpoint;
    probe = std::make_unique<SignalingProbe>(root, host, port);
  } catch (const std::exception&) {
    report["error"] = "cannot prepare the probe identity";
    report["log_directory"] = root.filename().string();
    return WriteReport(output, report) ? 1 : 2;
  }

  // Probe phải sống tới khi MiniRtcDestroyPeer trả về vì callback dùng nó.
  MiniRtcParams params{};
  params.use_cfg_file = false;
  std::strncpy(params.signal_server_ip, host.c_str(), sizeof(params.signal_server_ip) - 1);
  params.signal_server_port = port;
  params.on_signal_status = OnSignalStatus;
  params.on_connection_status = OnConnectionStatus;
  params.on_net_status_report = OnNetStatusReport;
  params.on_signal_exchange = OnExchange;
  const auto login_id = SignalingProbe::LoginId();
  params.user_id = login_id.c_str();
  params.user_data = probe.get();
  const auto minirtc_logs = (root / "minirtc").string();
  MiniRtcPeerPtr* peer = MiniRtcCreatePeerWithLogDirectory(&params, minirtc_logs.c_str());
  if (!peer) {
    probe->Fail("cannot create the signaling peer");
  } else {
    if (MiniRtcInit(peer) != 0) probe->Fail("cannot start signaling");
    const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
        started + kTimeout - std::chrono::steady_clock::now());
    if (!probe->Wait(std::max(remaining, std::chrono::milliseconds::zero())))
      probe->Fail("timed out before the replacement challenge");
    MiniRtcDestroyPeer(&peer);
  }

  report.update(probe->Report());
  report["elapsed_ms"] = std::chrono::duration_cast<std::chrono::milliseconds>(
      std::chrono::steady_clock::now() - started).count();
  const bool ok = probe->Ok();
  if (ok) {
    // Log đang mở có thể chặn việc xoá trên Windows; thư mục tạm thì để hệ
    // điều hành dọn sau.
    std::filesystem::remove_all(root, error);
  } else {
    // Chỉ ghi tên thư mục trong thư mục tạm của hệ thống: đường dẫn đầy đủ
    // chứa tên tài khoản trên máy build.
    report["log_directory"] = root.filename().string();
  }
  if (!WriteReport(output, report)) return 2;
  return ok ? 0 : 1;
}

}  // namespace crossdesk
