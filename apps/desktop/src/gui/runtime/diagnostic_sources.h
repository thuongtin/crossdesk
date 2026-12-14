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
#include <unordered_map>

#include "diagnostic_summary.h"
#include "minirtc.h"

namespace crossdesk::gui_detail {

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

}  // namespace crossdesk::gui_detail

#endif
