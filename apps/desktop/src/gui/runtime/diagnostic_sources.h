// Nguồn số liệu cho bản tóm tắt "Copy diagnostics": đổi trạng thái của MiniRTC sang từ vựng
// của libs/diagnostics và giữ báo cáo mạng gần nhất của từng máy đang điều khiển máy này.
#ifndef _DIAGNOSTIC_SOURCES_H_
#define _DIAGNOSTIC_SOURCES_H_

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "diagnostic_summary.h"
#include "minirtc.h"

namespace crossdesk::gui_detail {

// Chỉ số tiếng Anh (en-US) trong localization::GetSupportedLanguages(); ổn định vì tệp cấu hình
// cũ lưu chỉ số này. Báo cáo chỉ viết bằng tiếng Anh hoặc tiếng Việt.
inline constexpr int kDiagnosticEnglish = 1;

inline diagnostics::IceState DiagnosticIceState(MiniRtcConnectionStatus status) {
  using diagnostics::IceState;
  switch (status) {
    case MiniRtcConnectionConnecting: return IceState::kConnecting;
    case MiniRtcConnectionConnected: return IceState::kConnected;
    case MiniRtcConnectionGathering: return IceState::kGathering;
    case MiniRtcConnectionDisconnected: return IceState::kDisconnected;
    case MiniRtcConnectionClosed: return IceState::kClosed;
    // Mọi kiểu từ chối (sai mật khẩu, không có ID, máy bên kia bận, proxy không có relay)
    // đều là ICE thất bại; lý do cụ thể đã nằm ở dòng lỗi gần nhất.
    case MiniRtcConnectionFailed:
    case MiniRtcConnectionIncorrectPassword:
    case MiniRtcConnectionNoSuchTransmissionId:
    case MiniRtcConnectionRemoteUnavailable:
    case MiniRtcConnectionProxyRelayUnavailable: return IceState::kFailed;
  }
  return IceState::kUnknown;
}

// Phiên LAN không đi qua MiniRTC nên không có báo cáo traversal; nó luôn là đường LAN.
inline diagnostics::Path DiagnosticPath(MiniRtcTraversalMode mode, bool lan) {
  if (lan) return diagnostics::Path::kLan;
  if (mode == MiniRtcTraversalP2P) return diagnostics::Path::kDirect;
  if (mode == MiniRtcTraversalRelay) return diagnostics::Path::kRelay;
  return diagnostics::Path::kUnknown;
}

// MiniRTC ghi -1 khi chưa có mẫu RTT; 0 vẫn là mẫu hợp lệ.
inline std::optional<int> DiagnosticRtt(double rtt_ms) {
  if (!std::isfinite(rtt_ms) || rtt_ms < 0) return std::nullopt;
  return static_cast<int>(std::lround(std::min(rtt_ms, 1e6)));
}

// Mảng char cố định của MiniRTC có thể đầy mà không có ký tự kết thúc.
template <std::size_t N>
std::string DiagnosticText(const char (&text)[N]) {
  return std::string(text, std::find(text, text + N, '\0'));
}

// Báo cáo mạng gần nhất của từng máy đang điều khiển máy này. Phía host không có
// RemoteSession, nên số liệu chỉ có ở đây. Được ghi từ luồng callback của MiniRTC, đọc từ
// luồng giao diện.
class ControllerLinkStats {
 public:
  struct Entry {
    MiniRtcTraversalMode mode = MiniRtcTraversalUnknown;
    std::string relay_transport;
    std::string encoder;
    std::uint64_t video_packets_sent = 0;
    std::optional<int> rtt_ms;
  };
  // Giới hạn bộ nhớ khi bên điều khiển kết nối lại liên tục mà không qua đường ngắt kết nối;
  // vượt giới hạn thì xoá hết, mỗi máy còn kết nối sẽ có lại số liệu ở báo cáo kế tiếp.
  static constexpr std::size_t kMaxEntries = 64;

  void Store(const std::string& remote_id, MiniRtcTraversalMode mode,
             const MiniRtcNetTrafficStats& stats) {
    if (remote_id.empty()) return;
    Entry entry;
    entry.mode = mode;
    entry.relay_transport = DiagnosticText(stats.relay_protocol);
    entry.encoder = DiagnosticText(stats.video_encoder);
    entry.video_packets_sent = stats.video_outbound_stats.rtp_packet_count;
    entry.rtt_ms = DiagnosticRtt(stats.rtt_ms);
    std::lock_guard lock(mutex_);
    if (entries_.size() >= kMaxEntries && entries_.count(remote_id) == 0) entries_.clear();
    entries_[remote_id] = std::move(entry);
  }

  std::optional<Entry> Find(const std::string& remote_id) const {
    std::lock_guard lock(mutex_);
    const auto found = entries_.find(remote_id);
    if (found == entries_.end()) return std::nullopt;
    return found->second;
  }

  void Forget(const std::string& remote_id) {
    std::lock_guard lock(mutex_);
    entries_.erase(remote_id);
  }

  std::size_t Size() const {
    std::lock_guard lock(mutex_);
    return entries_.size();
  }

 private:
  mutable std::mutex mutex_;
  std::unordered_map<std::string, Entry> entries_;
};

// Số liệu của một phiên host do chính tiến trình này giữ. Windows service dùng đúng hàm này để
// dựng phần gửi sang giao diện desktop, nên hai nơi in cùng một nội dung cho cùng một phiên.
inline diagnostics::HostLink LocalHostLink(const std::optional<ControllerLinkStats::Entry>& link,
                                           bool lan, const char* capture) {
  diagnostics::HostLink result;
  result.path = DiagnosticPath(link ? link->mode : MiniRtcTraversalUnknown, lan);
  if (link) {
    if (result.path == diagnostics::Path::kRelay) result.relay_transport = link->relay_transport;
    result.video_packets_sent = link->video_packets_sent;
    result.rtt_ms = link->rtt_ms;
    result.encoder = link->encoder;
  }
  result.capture_backend = capture ? capture : "";
  return result;
}

inline void ApplyHostLink(const diagnostics::HostLink& link, diagnostics::Session& session) {
  session.path = link.path;
  session.relay_transport = link.relay_transport;
  session.video_packets_sent = link.video_packets_sent;
  session.rtt_ms = link.rtt_ms;
  session.encoder = link.encoder;
  session.capture_backend = link.capture_backend;
}

// Lần kết nối thất bại gần nhất mà người dùng đã thấy, ở bất kỳ đường nào: hộp thoại kết nối
// theo ID, cảnh báo máy ngoại tuyến, hay quay số IP trực tiếp. Chỗ thất bại ghi luôn bản tiếng
// Anh và tiếng Việt, nên báo cáo có đúng câu ở ngôn ngữ của nó dù hộp thoại đã đóng hay người
// dùng đổi ngôn ngữ sau đó. Lần mới thay lần cũ; câu rỗng không xoá lỗi đã có. Lỗi IP trực tiếp
// đến từ luồng của LAN nên đọc và ghi đều có khoá.
class LastConnectionFailure {
 public:
  void Record(std::string english, std::string vietnamese) {
    if (english.empty() && vietnamese.empty()) return;
    // Thiếu một bản thì dùng bản còn lại, để dòng lỗi không trống ở một ngôn ngữ.
    if (english.empty()) english = vietnamese;
    if (vietnamese.empty()) vietnamese = english;
    std::lock_guard lock(mutex_);
    english_ = std::move(english);
    vietnamese_ = std::move(vietnamese);
  }

  std::string Text(bool vietnamese) const {
    std::lock_guard lock(mutex_);
    return vietnamese ? vietnamese_ : english_;
  }

 private:
  mutable std::mutex mutex_;
  std::string english_;
  std::string vietnamese_;
};

// Mã lỗi quay số IP trực tiếp mà báo cáo được chép nguyên văn: mọi mã chính CrossDesk tạo ra
// (lan_session_manager.cpp, lan_transport.cpp, các câu cố định mà lan_strings.slint dịch).
// diagnostic_sources_test đọc các tệp đó và đòi danh sách này đủ, nên thêm mã mới mà quên ở đây
// thì test hỏng thay vì báo cáo mất mã.
inline constexpr std::string_view kDirectFailureCodes[] = {
    "AuthenticationRateLimited", "Busy", "ConnectionClosed", "ConnectionFailed", "ConnectionTimeout",
    "CredentialsChanged", "DirectPortUnreachable", "DnsFailed", "DnsNoUsableAddress", "DnsTimeout",
    "DtlsHandshakeFailed", "FileSessionUnsupported", "FingerprintMismatch", "FingerprintMissing", "HeartbeatTimeout",
    "HostKeyChanged", "IceConnectionTimeout", "IncompatibleProtocol", "InterfaceRemoved",
    "InvalidCertificate", "InvalidCredentials", "InvalidLocalSignal", "InvalidSignal",
    "LanPortCheckFailed", "LanPortInUse", "LanPortPermissionDenied", "ListenerChanged",
    "LocalNameFailed", "LocalNameTimeout", "NetworkPolicyFailed", "PeerPreparationFailed",
    "RequiredCryptoUnsupported", "SecureTransportFailed", "SignalSendFailed", "SrtpInstallFailed",
    "SrtpKeyExportFailed", "Timeout", "Unsupported", "UnsupportedNetworkPath",
    "Invalid LAN endpoint", "Invalid LAN port", "Invalid LAN protocol message",
    "LAN certificate invalid or expired", "LAN connection limit reached", "LAN password is not ready",
    "LAN password must contain exactly 6 ASCII letters or digits",
    "Selected LAN interface is unavailable", "TLS 1.3 is required for LAN connections",
};

// Chữ thay cho một lỗi không có trong kDirectFailureCodes.
inline constexpr std::string_view kUnrecognizedDirectFailure = "UnrecognizedError";

// Mã ghi vào lỗi gần nhất cho một lần quay số IP trực tiếp kết thúc, hoặc rỗng khi không có gì để
// ghi.
// - "RemoteClosed" là lời chào "bye" của máy kia: nó chỉ gửi khi chính người dùng hay ứng dụng bên
//   đó chủ động kết thúc phiên (lỗi thật thì máy kia gửi thông điệp "error" kèm mã). Đó không phải
//   thất bại, nên lỗi cũ hơn được giữ nguyên.
// - Thông điệp "error" của máy kia mang chữ bất kỳ tới 80 ký tự, kể cả mật khẩu nó vừa nhận. Bộ
//   che của báo cáo không nhận ra một mật khẩu ngắn, nên chữ ngoài danh sách bị thay hẳn.
// - Tầng truyền LAN nối mô tả lỗi của hệ điều hành sau mã ("ConnectionFailed: Connection
//   refused"). Chỉ phần trước ": " được so với danh sách và chỉ mã trong danh sách được trả về,
//   nên phần mô tả không bao giờ vào báo cáo.
inline std::string DirectFailureCode(const std::string& error) {
  if (error.empty() || error == "RemoteClosed") return {};
  const auto code = std::string_view(error).substr(0, error.find(": "));
  for (const auto known : kDirectFailureCodes)
    if (code == known) return std::string(known);
  return std::string(kUnrecognizedDirectFailure);
}

// Câu lỗi cho một lần quay số IP trực tiếp thất bại: lời giải thích đã dịch rồi tới mã lỗi gốc
// của LAN (ConnectionFailed, DnsTimeout, HostKeyChanged...), để người đọc báo cáo tra đúng nhánh.
// Vài bản dịch của lời giải thích không có khoảng trắng ở cuối.
inline std::string DirectFailureText(std::string explanation, const std::string& error) {
  if (error.empty()) return {};
  if (!explanation.empty() && explanation.back() != ' ') explanation += ' ';
  return explanation + error;
}

}  // namespace crossdesk::gui_detail

#endif
