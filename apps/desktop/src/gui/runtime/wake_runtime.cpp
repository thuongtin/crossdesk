// Nối bộ quản lý đánh thức (libs/wake) vào phiên kết nối, danh sách thiết bị và tệp của ứng dụng.
//
// Ngoài các hàm nhận từ tầng truyền tải (WakePeerRole, ReceiveWakePeerInfo, ReceiveWakeMessage), mọi
// hàm ở đây chạy trên luồng giao diện, hoặc trên vòng lặp chính của dịch vụ Windows.
#include <wake_lan.h>
#include <wake_manager.h>

#include <chrono>
#include <ctime>

#include "private_file.h"
#include "rd_log.h"
#include "runtime/gui_runtime.h"
#include "runtime/wake_session_state.h"

namespace crossdesk {
namespace {
std::int64_t SteadyMilliseconds() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
      .count();
}
}  // namespace

void GuiRuntime::InitializeWake(const std::filesystem::path& directory) {
  // Không có khoá thiết bị thì không ký được hồ sơ và không biết ai đáng tin: coi như không hỗ trợ.
  if (!trusted_devices_) return;
  wake::WakePorts ports;
  ports.device_id = [this] { return std::string(client_id_); };
  ports.public_key = [this] { return trusted_devices_->PublicKey(); };
  ports.sign = [this](std::string_view transcript) { return trusted_devices_->Sign(transcript); };
  ports.check = TrustedDevices::VerifySignature;
  ports.unix_seconds = [] { return static_cast<std::int64_t>(std::time(nullptr)); };
  ports.request_id = [] { return TrustedDevices::Nonce(); };
  ports.interfaces = wake::ActiveInterfaces;
  ports.send_packets = [](const std::vector<wake::LocalSend>& sends) {
    const auto report = wake::SendWake(sends);
    LOG_INFO("Wake-on-LAN packets sent={}, failed={}, error={}", report.sent, report.failed, report.error);
    return report.ok();
  };
  ports.verified_key = [this](const std::string& id, const void* session) -> std::optional<std::string> {
    std::lock_guard lock(controller_trust_mutex_);
    const auto it = controller_trust_.find(id);
    if (it == controller_trust_.end()) return std::nullopt;
    const auto& trust = it->second;
    if (trust.events != session || trust.invalid || trust.closing || !trust.verified) return std::nullopt;
    return trust.verified->public_key;
  };
  ports.is_trusted = [this](const std::string& key) { return trusted_devices_->Contains(key); };
  ports.send = [this](wake::PeerRole to, const std::string& id, const void* session, const nlohmann::json& message) {
    return SendWakeMessage(to, id, session, message);
  };
  ports.status = [this](const std::string& id) { return WakeDeviceStatus(id); };
  ports.refresh_online = [this](const std::string&) { need_to_send_recent_connections_ = true; };
  ports.open_session = [this](const std::string& id) { return OpenWakeSession(id); };
  ports.close_session = [this](const std::string& id) { CloseWakeSession(id); };
  ports.save = [this](const std::string& book) {
    SaveWakeBook(book);
    PublishWakeBook();
  };
  wake_book_path_ = directory / "devices.json";
  auto manager = std::make_unique<wake::WakeManager>(std::move(ports));
  try {
    private_file::EnsureDirectory(directory);
    if (std::filesystem::exists(wake_book_path_) && !manager->LoadBook(private_file::Read(wake_book_path_)))
      LOG_WARN("Ignored an unreadable Wake-on-LAN device list");
  } catch (const std::exception& error) {
    LOG_ERROR("Cannot load the Wake-on-LAN device list: {}", error.what());
  }
  wake_ = std::move(manager);
}

void GuiRuntime::SelectWakeServer(const std::filesystem::path& history) {
  if (wake_) wake_->SelectServer(history.filename().string());
}

void GuiRuntime::TickWake() {
  if (wake_) wake_->Tick(SteadyMilliseconds());
}

bool GuiRuntime::StartWake(const std::string& id) { return wake_ && wake_->Start(id, SteadyMilliseconds()); }

std::optional<wake::WakeProgress> GuiRuntime::WakeProgress() const {
  return wake_ ? wake_->Progress(SteadyMilliseconds()) : std::nullopt;
}

void GuiRuntime::SaveWakeBook(const std::string& book) {
  try {
    private_file::Write(wake_book_path_, book);
  } catch (const std::exception& error) {
    LOG_ERROR("Cannot save the Wake-on-LAN device list: {}", error.what());
  }
}

void GuiRuntime::PublishWakeBook() {
#ifdef _WIN32
  // Trên Windows, dịch vụ giữ kết nối nhận lời nhờ, còn giao diện mới là bên nhận hồ sơ của máy khác.
  if (managed_host_frontend_ && wake_) SendLocalHostCommand({{"op", "wake_book"}, {"book", wake_->DumpBook()}});
#endif
}

void GuiRuntime::MirrorWakeBook(const std::string& book) {
  if (wake_ && wake_->LoadBook(book)) SaveWakeBook(wake_->DumpBook());
}

std::optional<wake::PeerRole> GuiRuntime::WakePeerRole(const std::string& id, const PeerEventHandler* events) {
  // Phiên kết nối thẳng bằng địa chỉ IP không có ID thiết bị để ghi hồ sơ theo.
  if (!wake_ || events->IsDirect()) return std::nullopt;
  if (const auto session = FindRemoteSession(id); session && session->peer_events_.get() == events)
    return wake::PeerRole::kHost;
  // Bản sao của phiên do dịch vụ giữ: chính dịch vụ trả lời máy điều khiển đó.
  if (managed_host_frontend_ || ControllerEvents(id).get() != events) return std::nullopt;
  return wake::PeerRole::kController;
}

void GuiRuntime::ReceiveWakePeerInfo(const std::string& id, const PeerEventHandler* events,
                                     const nlohmann::json& information) {
  if (const auto role = WakePeerRole(id, events)) wake_->OnPeerInfo(*role, id, events, information);
}

bool GuiRuntime::ReceiveWakeMessage(const std::string& id, const PeerEventHandler* events, const char* data,
                                    size_t size) {
  const auto role = WakePeerRole(id, events);
  return role && wake_->OnMessage(*role, id, events, events->WakeServerEpoch(), data, size);
}

bool GuiRuntime::SendWakeMessage(wake::PeerRole to, const std::string& id, const void* session,
                                 const nlohmann::json& message) {
  if (to == wake::PeerRole::kController) {
    const auto events = ControllerEvents(id);
    if (!events || events.get() != session) return false;
    const auto callback = events->EnterCallback();
    return callback && SendTrustMessage(id, message) == 0;
  }
  const auto props = FindRemoteSession(id);
  if (!props || props->closing_ || !props->peer_ || props->peer_events_.get() != session) return false;
  const auto text = message.dump();
  const auto wire = props->peer_events_->WireId(id);
  return PeerSendReliableDataFrameToPeer(props->peer_, text.data(), text.size(), control_data_label_.c_str(),
                                         wire.data(), wire.size()) == 0;
}

wake::DeviceStatus GuiRuntime::WakeDeviceStatus(const std::string& id) {
  wake::DeviceStatus status;
  status.online = device_presence_cache_.IsOnline(id);
  // Chỉ nhìn vào danh sách gần đây: đọc mật khẩu thật sẽ chạm vào kho khoá của hệ điều hành ở mỗi nhịp.
  status.can_connect = IdConnectionsAllowed() &&
                       std::any_of(recent_connections_.begin(), recent_connections_.end(), [&](const auto& entry) {
                         const auto& device = entry.second;
                         return device.remote_id == id && device.lan.address.empty() && device.remember_password;
                       });
  const auto session = FindRemoteSession(id);
  const auto auth = session ? session->connection_auth_.Get() : ConnectionAuthState::Snapshot{};
  const auto connection = session ? session->connection_status_.load() : MiniRtcConnectionClosed;
  status.session = gui_detail::WakeSessionState({
      .waiting = pending_reconnects_.contains(id),
      .exists = session && !session->closing_,
      .needs_password = auth.password_required && !auth.validating,
      .validating = auth.validating,
      .connected = connection == MiniRtcConnectionConnected,
      .connecting = connection == MiniRtcConnectionConnecting || connection == MiniRtcConnectionGathering,
  });
  return status;
}

bool GuiRuntime::OpenWakeSession(const std::string& id) {
  if (const auto session = FindRemoteSession(id); session && !session->closing_) return false;
  if (!thumbnail_) return false;
  const auto password = thumbnail_->LoadConnectionPassword(id, Thumbnail::ConnectionOrigin::Background);
  if (password.empty()) return false;
  return ConnectTo(id, password.c_str(), true, true, {.background = true, .hidden = true}) == 0;
}

void GuiRuntime::CloseWakeSession(const std::string& id) {
  if (const auto pending = pending_reconnects_.find(id);
      pending != pending_reconnects_.end() && pending->second.mode.hidden)
    CancelPendingConnection(id);
  if (const auto error = reconnect_errors_.find(id); error != reconnect_errors_.end() && error->second.mode.hidden)
    reconnect_errors_.erase(error);
  const auto session = FindRemoteSession(id);
  // Trong lúc chờ, người dùng đã tự kết nối tới máy này thì phiên là của họ.
  if (!session || session->ShownToUser()) return;
  CloseRemoteSession(session);
  ResetRemoteSessionResources(session);
  std::unique_lock lock(remote_sessions_mutex_);
  if (const auto it = remote_sessions_.find(id); it != remote_sessions_.end() && it->second == session)
    remote_sessions_.erase(it);
}
}  // namespace crossdesk
