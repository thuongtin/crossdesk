#include <atomic>
#include <cstring>

#include "runtime/gui_runtime.h"

namespace crossdesk {

uint64_t GuiRuntime::NextJoinAttempt() {
  // Mã lần join dùng chung cho mọi phiên để MiniRTC không nhầm lần cũ với lần mới.
  static std::atomic<uint64_t> next_attempt{1};
  return next_attempt.fetch_add(1, std::memory_order_relaxed);
}

MiniRtcPeerPtr* GuiRuntime::CreateViewerPeer(RemoteSession& props) {
  // Peer cũ (nếu có) phải đã huỷ xong: MiniRTC đọc params_ và user_data của phiên.
  memcpy(&props.params_, &params_, sizeof(MiniRtcParams));
  props.params_.user_id = props.local_id_.c_str();
  props.params_.on_receive_video_frame = PeerEventHandler::OnReceiveVideoBuffer;
  props.params_.user_data = props.peer_events_.get();
  auto* peer = config_center_->CreateIdPeer(&props.params_, dll_log_path_.c_str(),
                                            preferred_video_codec_);
  if (!peer) return nullptr;
  // Lỗi ICE có phân loại (vd. hết hạn consent của đường trực tiếp) thay cho Failed chung (upstream).
  MiniRtcSetIceFailureCallback(peer, PeerEventHandler::OnIceFailure);
  MiniRtcSetDiagnosticDirectory(peer, DiagnosticDirectory().c_str());
  MiniRtcAddAudioStreamWithContentType(peer, props.audio_label_.c_str(),
                                       MiniRtcAudioContentTypeSystemAudio);
  MiniRtcAddAudioStream(peer, kMicrophoneStream);
  MiniRtcAddDataStream(peer, props.data_label_.c_str(), false);
  MiniRtcAddDataStream(peer, props.mouse_label_.c_str(), true);
  MiniRtcAddDataStream(peer, kCursorImageStream, true);
  MiniRtcAddDataStream(peer, props.keyboard_label_.c_str(), true);
  MiniRtcAddDataStream(peer, props.control_data_label_.c_str(), true);
  MiniRtcAddDataStream(peer, props.file_label_.c_str(), true);
  MiniRtcAddDataStream(peer, props.file_feedback_label_.c_str(), true);
  MiniRtcAddDataStream(peer, props.clipboard_label_.c_str(), true);
  MiniRtcAddDataStream(peer, kClipboardFilesStream, true);
  return peer;
}

}  // namespace crossdesk
