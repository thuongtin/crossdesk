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
#include <unordered_set>
#include <vector>
#include "clipboard.h"
#include "features/clipboard/local_clipboard.h"
#include "clipboard_file_transfer.h"
#include "clipboard_text_channels.h"
#include "viewer_copies.h"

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
  // Do fork sở hữu: máy này có đang nhận văn bản clipboard từ máy điều khiển không.
  bool SyncEnabled() const { return sync_generation_.load() != 0; }
  void SetDeviceSyncEnabled(const std::string& device, bool enabled);
  void SetInputCaptured(bool captured);
  void Shutdown();
  void ReceiveNativeText(const char* data, size_t size, const std::string& remote,
                         PeerEventHandler& source,
                         const std::shared_ptr<gui_detail::RemoteSession>& viewer);
  void ApplyPendingRemoteText();
  // UI thread only. Write to the OS clipboard without broadcasting to peers.
  bool SetLocalTextWithoutSync(std::string text);
  enum class LocalUpdate { Poll, Check, ExternalChange };
  void HandleLocalUpdate(LocalUpdate update = LocalUpdate::Check);
  // UI thread. Sample a copy that may have arrived just before the paste key.
  struct PasteSample {
    std::shared_ptr<ClipboardTextChannels::Receipt> receipt;
    bool reading = false;
    uint64_t generation = 0;
  };
  PasteSample PreparePaste(bool sample_local = true);
  void ReportPasteFailure();
  void ReceiveWeb(const char* data, size_t size, const std::string& remote_id,
                   PeerEventHandler* source);
  void ForgetWeb(const std::string& remote_id);
  void RevokeSessionFileOffers(const std::string& remote_id);
  void SetFileSupport(const std::string& remote_id, PeerEventHandler* source, bool supported);
  void ReceiveFiles(const char* data, size_t size, const std::string& remote_id,
                    PeerEventHandler* source);
  // Do fork sở hữu. Luồng mạng: peer quảng bá các định dạng giàu (HTML, PNG) nhận được.
  void SetRichSupport(const std::string& remote_id, PeerEventHandler* source, uint32_t formats);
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
  // Do fork sở hữu: clipboard giàu định dạng, cài đặt ở clipboard_rich_controller.cpp.
  struct RichState;
  struct RichSnapshot;
  struct RichWrite;
  static std::shared_ptr<RichState> MakeRichState(ClipboardController& owner);
  void StopRich();
  bool ReceiveRich(const char* data, size_t size, const std::string& remote,
                   PeerEventHandler* source);
  // nullopt: peer không nhận định dạng giàu, đi đường text cũ.
  std::optional<int> SendRich(const std::string& remote, const std::string& text,
                              const gui_detail::RemoteSession* viewer);
  // Luồng giao diện. false: clipboard đang bận, lấy mẫu lại sau.
  bool SampleRich(LocalUpdate update, uint64_t change, bool baseline, std::string_view text,
                  bool* has_rich, bool* same_rich);
  bool LastCopyHasRichContent() const;
  bool FileSessionActive(const std::string& remote_id, const std::shared_ptr<FileSession>& session);
  void SendLocalFiles(bool changed, uint64_t copy_sequence = 0);
  void ApplyPendingFiles();
  void StopFiles();
  void ClearFileOffer();
  void RevokeFileOffers();
  void ApplyPendingWrite();
  void ResetLocalSamples(bool enabled);
  void RecordLocalText(std::string text, uint64_t sequence);
  bool TryQueueRemoteText(uint64_t generation, std::string text,
                          const std::string& remote_id, std::function<void(bool)> complete,
                          std::function<bool()> allowed, std::shared_ptr<RichWrite> rich = {});
  bool QueueRead(uint64_t generation, std::function<void(std::optional<std::string>)> complete);
  bool WebSessionActive(const std::string& remote_id,
                         const std::shared_ptr<WebSession>& session);
  int SendToController(const std::string& remote_id, const std::string& text);
  int SendNativeText(const std::string& remote, PeerEventHandler* events, const std::string& text,
                     const std::function<int(std::string_view)>& send, uint32_t request = 0);
  int SendToViewer(const gui_detail::RemoteSession& viewer, const std::string& text);
  void ReportTextError(const std::string& remote, size_t bytes, size_t limit);
  std::unordered_set<std::string> TextViewerDevices(const std::string& source_device = {}) const;
  void SendPendingViewerText();
  bool HasLocalRecipient();
  // Do fork sở hữu. Luồng giao diện: áp các lần máy đang xem tự sao chép.
  void ApplyViewerCopies();

  GuiRuntime &owner_;
  uint32_t event_type_ = 0;
  std::atomic<bool> events_enabled_{false};
  // Zero disables content. A fresh generation on resume rejects callbacks that
  // started before a pause, including a pause followed immediately by resume.
  std::atomic<uint64_t> sync_generation_{0};
  uint64_t next_sync_generation_ = 0;  // UI thread only
  std::mutex pending_mutex_;
  std::deque<std::function<void(std::optional<std::string>)>> pending_reads_;
  struct PendingWrite {
    std::string text, remote_id;
    std::weak_ptr<gui_detail::RemoteSession> session;
    uint64_t input_generation;
    std::function<void(bool)> complete;
    std::function<bool()> allowed;
    // Do fork sở hữu: khác rỗng khi là bundle giàu định dạng từ peer mới.
    std::shared_ptr<RichWrite> rich;
#ifdef _WIN32
    std::optional<uint64_t> retry_change{};
    std::chrono::steady_clock::time_point retry_at{};
#endif
  };
  std::optional<PendingWrite> pending_write_;
  void ApplyRichWrite(std::optional<PendingWrite>& write,
                      const std::shared_ptr<gui_detail::RemoteSession>& source);
  std::string last_text_;
  size_t oversized_text_bytes_ = 0;
  // UI thread. A reconnect may replace the session for the same device.
  std::unordered_set<std::string> pending_text_devices_;
  // A device resuming sync skips the OS copy that was current at enable time.
  std::unordered_map<std::string, uint64_t> excluded_text_changes_;
  // Do fork sở hữu: luồng mạng ghi lần máy đang xem tự sao chép khi stream không focus.
  viewer_copies::Inbox viewer_copies_;
  std::mutex web_sessions_mutex_;
  std::unordered_map<std::string, std::shared_ptr<WebSession>> web_sessions_;
  std::mutex file_sessions_mutex_;
  std::unordered_map<std::string, std::shared_ptr<FileSession>> file_sessions_;
  std::atomic<uint64_t> clipboard_revision_{0};
  std::vector<std::string> last_files_;
  // No sample until the first eligible peer establishes a local baseline.
  std::optional<uint64_t> sampled_change_;
  struct PausedText {
    // Zero denotes a previously sampled clipboard without an OS change counter.
    std::optional<uint64_t> change;
    bool external_copy = false;
    std::unordered_set<std::string> devices;
  } paused_text_;
  std::chrono::steady_clock::time_point next_poll_{};
  bool local_files_ = false;
  std::weak_ptr<gui_detail::RemoteSession> deferred_file_session_;
#ifdef _WIN32
  // UI thread. The system clipboard is shared by all stream windows.
  std::optional<uint64_t> file_sequence_on_capture_;
  uint64_t file_sequence_on_release_ = 0;
#endif
  struct PendingFiles {
    std::string remote;
    std::weak_ptr<FileSession> session;
    std::shared_ptr<ClipboardFilePromise> offer;
    uint64_t revision;
    uint32_t token;
#ifdef _WIN32
    uint64_t queued_sequence = local_clipboard::ChangeCount();
#endif
  };
  std::optional<PendingFiles> pending_files_;
  std::optional<PendingFiles> file_offer_;
  std::mutex file_progress_mutex_;
  std::atomic<uint64_t> next_file_progress_id_{0};
  uint64_t dismissed_file_progress_id_ = 0;
  std::optional<Notification> file_progress_, text_notice_;
  std::optional<uint64_t> text_notice_revision_;  // UI thread only
  std::weak_ptr<FileSession> file_progress_session_;
  // Do fork sở hữu. Luồng giao diện: nội dung giàu của lần sao chép gần nhất, và dấu
  // thay đổi clipboard ngay sau lần ghi gần nhất từ máy kia.
  std::shared_ptr<RichSnapshot> last_rich_;
  uint64_t last_remote_marker_ = 0;
  // Khai báo cuối để huỷ trước: worker của nó dùng các thành viên ở trên.
  std::shared_ptr<RichState> rich_;
};

} // namespace crossdesk

#endif // _CLIPBOARD_CONTROLLER_H_
