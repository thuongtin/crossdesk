// Gom số liệu cho bản tóm tắt "Copy diagnostics" từ trạng thái đang chạy. Tệp này chỉ thu
// thập; việc che dữ liệu riêng tư và câu chữ EN/VI nằm ở libs/diagnostics.
#include <SDL3/SDL_video.h>

#include <cmath>
#include <cstring>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <utility>
#include <vector>

#include "diagnostic_summary.h"
#include "localization.h"
#include "runtime/gui_runtime.h"

namespace crossdesk {
namespace {

// Mảng char của trạng thái người dùng có thể đang được luồng callback ghi; chỉ đọc tới ký
// tự kết thúc đầu tiên trong phạm vi mảng.
template <std::size_t N>
std::string FixedText(const char (&text)[N]) {
  return std::string(text, strnlen(text, N));
}

std::string PlatformLabel(HostPlatform platform) {
  switch (platform) {
    case HostPlatform::Windows: return "Windows";
    case HostPlatform::MacOS: return "macOS";
    case HostPlatform::Linux: return "Linux";
    case HostPlatform::IOS: return "iOS";
    case HostPlatform::Android: return "Android";
    case HostPlatform::HarmonyOS: return "HarmonyOS";
    case HostPlatform::Unknown: break;
  }
  return {};
}

std::string RemoteSystem(HostPlatform platform, const std::string& version) {
  auto result = PlatformLabel(platform);
  if (!version.empty()) result += result.empty() ? "CrossDesk " + version : ", CrossDesk " + version;
  return result;
}

// Kích thước tính bằng pixel thật của màn hình. Trên macOS SDL trả về point kèm mật độ
// pixel; trên Windows và Linux trả về pixel kèm tỉ lệ nội dung. Nhân cả hai cho ra cùng
// một con số như bảng cài đặt hiển thị của hệ điều hành.
std::vector<diagnostics::Display> CurrentDisplays() {
  std::vector<diagnostics::Display> result;
  int count = 0;
  SDL_DisplayID* displays = SDL_GetDisplays(&count);
  if (!displays) return result;
  const SDL_DisplayID primary = SDL_GetPrimaryDisplay();
  for (int index = 0; index < count; ++index) {
    const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(displays[index]);
    if (!mode || mode->w <= 0 || mode->h <= 0) continue;
    const float density = mode->pixel_density > 0 ? mode->pixel_density : 1.0f;
    const float content = SDL_GetDisplayContentScale(displays[index]);
    diagnostics::Display display;
    display.width = static_cast<int>(std::lround(mode->w * density));
    display.height = static_cast<int>(std::lround(mode->h * density));
    display.scale_percent =
        static_cast<int>(std::lround((content > 0 ? content : 1.0f) * density * 100.0f));
    display.primary = displays[index] == primary;
    result.push_back(display);
  }
  SDL_free(displays);
  return result;
}

diagnostics::Session ViewerSession(gui_detail::RemoteSession& props) {
  diagnostics::Session session;
  session.role = diagnostics::Role::kViewer;
  session.ice = gui_detail::DiagnosticIceState(props.connection_status_.load());
  session.path = gui_detail::DiagnosticPath(props.traversal_mode_.load(), props.lan_session_ != nullptr);
  const auto stats = props.net_traffic_stats_.Load();
  if (session.path == diagnostics::Path::kRelay)
    session.relay_transport = gui_detail::DiagnosticText(stats.relay_protocol);
  // Chưa từng có báo cáo mạng thì số gói là "không rõ", không phải 0.
  const auto packets = stats.video_inbound_stats.rtp_packet_count;
  if (packets > 0 || props.net_traffic_stats_.HasRecentReport()) session.video_packets_received = packets;
  const auto video = props.received_video_stats_.Get();
  session.frames_decoded = video.decoded;
  session.width = video.width;
  session.height = video.height;
  if (video.fps) session.fps = *video.fps;
  if (const auto rtt = props.net_traffic_stats_.SmoothedRttMs()) session.rtt_ms = gui_detail::DiagnosticRtt(*rtt);
  const auto codecs = props.net_traffic_stats_.LoadVideoCodecs();
  session.capture_backend = codecs.capture_method;
  session.encoder = codecs.remote_encoder;
  session.decoder = codecs.local_decoder;
  return session;
}

}  // namespace

// Máy đích ngoại tuyến (thăm dò hiện diện trả về offline hoặc hết giờ) chỉ hiện một cảnh báo,
// không qua hộp thoại kết nối, nên phải ghi riêng.
void GuiRuntime::RecordOfflineFailure() {
  last_connection_failure_.Record(localization::device_offline[gui_detail::kDiagnosticEnglish],
                                  localization::device_offline[localization::kVietnameseLanguage]);
}

// Lời giải thích là câu hộp thoại IP dùng cho lỗi không có bản dịch riêng; mã lỗi đi qua
// DirectFailureCode, nên lần máy kia chủ động kết thúc không ghi gì và chữ lạ nó gửi không vào
// báo cáo.
void GuiRuntime::RecordDirectFailure(const std::string& error) {
  const auto code = gui_detail::DirectFailureCode(error);
  if (code.empty()) return;
  const auto text = [&code](int language) {
    return gui_detail::DirectFailureText(localization::Literal("IP 连接操作失败，详情：", language), code);
  };
  last_connection_failure_.Record(text(gui_detail::kDiagnosticEnglish), text(localization::kVietnameseLanguage));
}

diagnostics::Snapshot GuiRuntime::DiagnosticSnapshot() {
  diagnostics::Snapshot snapshot;
  snapshot.os = diagnostics::OperatingSystem();
  snapshot.arch = diagnostics::Architecture();

  const bool custom = config_center_->IsSelfHosted();
  const auto server = custom ? config_center_->GetSignalServerHost() : config_center_->GetDefaultServerHost();
  const int port = custom ? config_center_->GetSignalServerPort() : config_center_->GetDefaultSignalServerPort();
  const auto directory = DiagnosticDirectory();
  char report[2048]{};
  if (MiniRtcReadDiagnosticReport(directory.c_str(), server.c_str(), port, false, report, sizeof(report)) == 0)
    snapshot.diagnostic_id = diagnostics::ParseDiagnosticId(report);
  std::memset(report, 0, sizeof(report));
  if (MiniRtcReadDiagnosticReport(directory.c_str(), server.c_str(), port, true, report, sizeof(report)) == 0)
    snapshot.failure = diagnostics::ParseFailureReport(report);

  snapshot.displays = CurrentDisplays();

  auto& secrets = snapshot.known_secrets;
  secrets = diagnostics::LocalSecrets();
  secrets.push_back(FixedText(client_id_));
  secrets.push_back(FixedText(client_id_with_password_));
  secrets.push_back(FixedText(password_saved_));
  secrets.push_back(FixedText(self_hosted_id_));
  if (custom) secrets.push_back(server);

  // Chép danh sách phiên rồi mới khoá từng phiên, đúng thứ tự khoá như HandleRecentConnections.
  std::vector<std::shared_ptr<RemoteSession>> viewers;
  {
    std::shared_lock lock(remote_sessions_mutex_);
    for (const auto& [_, props] : remote_sessions_)
      if (props && !props->closing_) viewers.push_back(props);
  }
  for (const auto& props : viewers) {
    auto session = ViewerSession(*props);
    secrets.push_back(props->remote_id_);
    secrets.push_back(props->DeviceRecordId());
    secrets.push_back(FixedText(props->remote_password_));
    if (props->lan_session_) secrets.push_back(props->lan_session_->target.address);
    {
      std::lock_guard lock(props->remote_version_mutex_);
      secrets.push_back(props->remote_host_name_);
      session.remote_system = RemoteSystem(props->remote_platform_, props->remote_app_version_);
    }
    snapshot.sessions.push_back(std::move(session));
  }

  const char* capture = devices_.CaptureMethod();
#ifdef _WIN32
  // Phiên do Windows service giữ chỉ có bản phản chiếu ở đây; số liệu của nó đi kèm trạng thái
  // mà service gửi sang. Service cũ không gửi phần này, phiên đó vẫn in "chưa biết" như trước.
  const auto mirrored = MirroredHostLinks();
#endif
  std::shared_lock lock(connection_status_mutex_);
  for (const auto& [id, status] : connection_status_) {
    diagnostics::Session session;
    session.role = diagnostics::Role::kHost;
    session.ice = gui_detail::DiagnosticIceState(status);
    const auto local = controller_links_.Find(id);
    auto link = gui_detail::LocalHostLink(local, id.rfind("lan/", 0) == 0, capture);
#ifdef _WIN32
    if (const auto found = mirrored.find(id); !local && found != mirrored.end()) link = found->second;
#endif
    gui_detail::ApplyHostLink(link, session);
    secrets.push_back(id);
    if (const auto host = controller_hosts_.find(id); host != controller_hosts_.end()) {
      secrets.push_back(host->second.name);
      session.remote_system = PlatformLabel(host->second.platform);
    }
    snapshot.sessions.push_back(std::move(session));
  }
  return snapshot;
}

}  // namespace crossdesk
