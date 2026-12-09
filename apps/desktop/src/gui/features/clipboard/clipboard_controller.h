/*
 * @Author: DI JUNKUN
 * @Date: 2026-09-25
 * Copyright (c) 2026 by DI JUNKUN, All Rights Reserved.
 */

#ifndef _CLIPBOARD_CONTROLLER_H_
#define _CLIPBOARD_CONTROLLER_H_

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include "clipboard.h"
#include "clipboard_file_transfer.h"
#include "clipboard_sync_policy.h"

namespace crossdesk::gui_detail {
struct RemoteSession;
}

namespace crossdesk {

class GuiRuntime;
class PeerEventHandler;

// Owns clipboard synchronization state and keeps feedback-loop prevention out
// of the main UI coordinator.
class ClipboardController {
public:
  explicit ClipboardController(GuiRuntime &owner);
  ~ClipboardController();

  void SetEventType(uint32_t event_type);
  uint32_t event_type() const;

  void Initialize(bool sync_enabled);
  // UI thread. Resume from the current OS clipboard without publishing it.
  void SetSyncEnabled(bool enabled);
  void SetDeviceSyncEnabled(const std::string& device, bool enabled);
  void Shutdown();
  void ReceiveNativeText(const char* data, size_t size, const std::string& remote,
                         PeerEventHandler& source,
                         const std::shared_ptr<gui_detail::RemoteSession>& viewer);
  void ApplyPendingRemoteText();
  // UI thread only. Write to the OS clipboard without broadcasting to peers.
  // Văn bản này cũng không bao giờ được gửi tiếp tới phiên xem nào
  // (RelayTextToViewers), vì Copy Password dùng hàm này cho mật khẩu truy cập.
  bool SetLocalTextWithoutSync(std::string text);
<<<<<<< origin/mcp
  bool QueueRead(std::function<void(std::optional<std::string>)> complete);
  // StreamFocus: cửa sổ stream có quyền điều khiển vừa nhận focus, nên clipboard
  // hiện tại phải tới máy kia dù chưa có mốc lấy mẫu (xem ResyncOnStreamFocus).
  // WallControl: bấm điều khiển trên DeskHub wall; giống StreamFocus với văn bản,
  // còn tệp vẫn chờ cửa sổ stream nhận focus (xem KeepFilesUnsent).
  enum class LocalUpdate { Poll, Check, ExternalChange, StreamFocus, WallControl };
=======
  enum class LocalUpdate { Poll, Check, ExternalChange };
>>>>>>> a427a022
  void HandleLocalUpdate(LocalUpdate update = LocalUpdate::Check);
  // Gọi được từ mọi luồng. Máy được điều khiển của session vừa tự đổi clipboard
  // khi phiên không có quyền clipboard, nên bản đó bị bỏ; ghi nhận để lần cửa sổ
  // stream nhận focus không ghi đè nó bằng văn bản cũ hơn của máy này.
  void NoteViewerCopy(const gui_detail::RemoteSession& session);
  void ReceiveWeb(const char* data, size_t size, const std::string& remote_id,
                   PeerEventHandler* source);
  void ForgetWeb(const std::string& remote_id);
  void RevokeSessionFileOffers(const std::string& remote_id);
  void SetFileSupport(const std::string& remote_id, PeerEventHandler* source, bool supported);
  void ReceiveFiles(const char* data, size_t size, const std::string& remote_id,
                    PeerEventHandler* source);
  struct TextSyncError {
    std::string remote;
    size_t bytes = 0, limit = 0;
  };
  struct Notification {
    uint64_t id = 0;
    ClipboardFileTransfer::ReceiveProgress transfer;
    std::chrono::steady_clock::time_point started, updated;
    Clipboard::FileOfferError offer_error = Clipboard::FileOfferError::NoError;
    std::optional<TextSyncError> text_error;
  };
  std::optional<Notification> NotificationSnapshot();
  void CancelFileReceive(uint64_t id);
  void DismissNotification(uint64_t id);

private:
  struct WebSession;
  struct FileSession;
  bool FileSessionActive(const std::string& remote_id, const std::shared_ptr<FileSession>& session);
  void SendLocalFiles(bool changed, bool viewers_only = false);
  void ApplyPendingFiles();
  void StopFiles();
  void ClearFileOffer();
  void RevokeFileOffers();
  void ApplyPendingWrite();
<<<<<<< origin/mcp
  bool WriteLocalText(std::string text);
  bool WebSessionActive(const std::string& remote_id,
                         const std::shared_ptr<WebSession>& session);
  int SendToController(const std::string& remote_id, const std::string& text);
  int SendToPeers(const std::string &text, bool include_controllers = true);
=======
  bool TryQueueRemoteText(uint64_t generation, std::string text,
                          const std::string& remote_id, std::function<void(bool)> complete,
                          std::function<bool()> allowed);
  bool QueueRead(uint64_t generation, std::function<void(std::optional<std::string>)> complete);
  bool WebSessionActive(const std::string& remote_id,
                         const std::shared_ptr<WebSession>& session);
  int SendToController(const std::string& remote_id, const std::string& text);
  int SendNativeText(const std::string& remote, PeerEventHandler* events, const std::string& text,
                     const std::function<int(std::string_view)>& send);
  int SendToViewer(const gui_detail::RemoteSession& viewer, const std::string& text);
  void ReportTextError(const std::string& remote, size_t bytes, size_t limit);
  void SendToPeers(const std::string& text);
>>>>>>> a427a022
  void SendDeferredLocalText();
  void RelayTextToViewers(uint64_t change, bool retry);
  void HoldChange(const gui_detail::RemoteSession& session, uint64_t change);
  void RecordViewerSync();
  bool HasLocalRecipient();

  GuiRuntime &owner_;
  uint32_t event_type_ = 0;
  std::atomic<bool> events_enabled_{false};
  // Zero disables content. A fresh generation on resume rejects callbacks that
  // started before a pause, including a pause followed immediately by resume.
  std::atomic<uint64_t> sync_generation_{0};
  uint64_t next_sync_generation_ = 0;  // UI thread only
  std::mutex pending_mutex_;
  std::deque<std::function<void(std::optional<std::string>)>> pending_reads_;
  std::optional<std::string> pending_remote_text_;
  std::string pending_remote_id_;
  std::weak_ptr<gui_detail::RemoteSession> pending_session_;
  uint64_t pending_generation_ = 0;
  std::function<void(bool)> pending_complete_;
  std::function<bool()> pending_allowed_;
  std::string last_text_;
  size_t oversized_text_bytes_ = 0;
  // UI thread only. Retain the destination of a local copy while its stream
  // window is unfocused; last_text_ holds the latest value to send on return.
  std::weak_ptr<gui_detail::RemoteSession> deferred_local_session_;
  // Số lần gửi bản hoãn đã thất bại liên tiếp; đặt lại khi có bản hoãn mới.
  uint32_t deferred_send_failures_ = 0;
  // UI thread only. Có phiên xem đang có quyền clipboard chưa nhận được văn bản
  // hiện tại vì lần gửi lỗi, và không giữ được bằng bản hoãn (ví dụ phiên điều
  // khiển trên DeskHub wall); các lần kiểm tra sau thử lại qua RelayTextToViewers.
  bool relay_pending_ = false;
  // Số lần gửi tiếp như vậy đã thất bại liên tiếp, cùng giới hạn với bản hoãn.
  uint32_t relay_failures_ = 0;
  std::mutex web_sessions_mutex_;
  std::unordered_map<std::string, std::shared_ptr<WebSession>> web_sessions_;
  std::mutex file_sessions_mutex_;
  std::unordered_map<std::string, std::shared_ptr<FileSession>> file_sessions_;
  std::atomic<uint64_t> clipboard_revision_{0};
  std::vector<std::string> last_files_;
  // No sample until the first eligible peer establishes a local baseline.
  std::optional<uint64_t> sampled_change_;
  // Số đếm thay đổi của clipboard mà máy kia không cần nhận lại: lúc khởi động,
  // ngay sau lần ghi nội dung từ máy ở xa, hoặc sau lần gửi văn bản thành công
  // tới một phiên xem. Lời mời nhận tệp không tính, vì nó mất khi kết nối rớt.
  // 0 khi nền tảng không có số đếm.
  uint64_t known_change_ = 0;
  // Số đếm thay đổi lúc khởi động. Nội dung có từ trước đó không bao giờ được gửi
  // tiếp tới một phiên xem chưa giữ nó (xem RelayTextToViewer).
  uint64_t startup_change_ = 0;
  // UI thread only. Dấu vết của văn bản ghi gần nhất bằng SetLocalTextWithoutSync
  // (Copy Password); văn bản đó không bao giờ được gửi tiếp tới phiên xem (xem
  // LocalOnlyText).
  std::optional<size_t> local_only_text_;
  // Lần sao chép mà từng thiết bị đang xem không cần nhận (xem RelayTextToViewer),
  // giữ qua các lần phiên nối lại.
  ViewerClipboardRecords viewer_changes_;
  // Lần lấy mẫu hiện tại chỉ được ghi làm mốc, chưa gửi tới ai.
  bool unsent_baseline_ = false;
  std::chrono::steady_clock::time_point next_poll_{};
  bool local_files_ = false;
  std::weak_ptr<gui_detail::RemoteSession> deferred_file_session_;
  struct PendingFiles {
    std::string remote;
    std::weak_ptr<FileSession> session;
    std::shared_ptr<ClipboardFilePromise> offer;
    uint64_t revision;
    uint32_t token;
  };
  std::optional<PendingFiles> pending_files_;
  std::optional<PendingFiles> file_offer_;
  std::mutex file_progress_mutex_;
  std::atomic<uint64_t> next_file_progress_id_{0};
  uint64_t dismissed_file_progress_id_ = 0;
  std::optional<Notification> file_progress_, text_notice_;
  std::optional<uint64_t> text_notice_revision_;  // UI thread only
  std::weak_ptr<FileSession> file_progress_session_;
};

} // namespace crossdesk

#endif // _CLIPBOARD_CONTROLLER_H_
