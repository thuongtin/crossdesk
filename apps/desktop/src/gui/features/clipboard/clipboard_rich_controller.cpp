// Do fork sở hữu. Đồng bộ clipboard giàu định dạng (HTML, ảnh PNG) giữa hai máy desktop.
//
// Peer quảng bá rich_clipboard_formats nhận mọi lần sao chép (kể cả chỉ có text) dưới dạng
// bundle trên luồng clipboard_files, nên các lần sao chép tới đúng thứ tự. Peer cũ, web và
// mobile không quảng bá nên vẫn đi đường text cũ y như trước.
//
// Luồng: luồng mạng ráp chunk (Receive); một worker chuyển ảnh sang PNG, cắt chunk, giữ cửa
// sổ xác nhận và giải mã bundle nhận được; luồng giao diện đọc và ghi clipboard hệ điều hành.
// mutex của RichState là khoá trong cùng: khi giữ nó không gọi hàm nào khác có khoá.

#include <SDL3/SDL_clipboard.h>
#include <SDL3/SDL_error.h>
#include <rich_clipboard_protocol.h>

#include <condition_variable>
#include <deque>
#include <memory>
#include <shared_mutex>
#include <thread>

#include "features/clipboard/clipboard_controller.h"
#include "features/clipboard/clipboard_log_limiter.h"
#include "features/clipboard/rich_clipboard_sync.h"
#include "rd_log.h"
#include "rich_clipboard.h"
#include "features/clipboard/local_clipboard.h"
#include "rich_clipboard_formats.h"
#include "runtime/gui_runtime.h"
#include "stream_names.h"

namespace crossdesk {
namespace rc = rich_clipboard;
namespace {

using Clock = std::chrono::steady_clock;
using WriteState = ClipboardTextChannels::WriteState;

// Không có xác nhận tiến độ trong chừng này thì huỷ lần truyền.
constexpr auto kStallTimeout = std::chrono::seconds(10);
constexpr auto kBusyRetry = std::chrono::milliseconds(5);
constexpr auto kIdleWait = std::chrono::milliseconds(1000);
constexpr size_t kMaxIncoming = 4;
constexpr size_t kMaxControls = 256;

#ifndef __OHOS__
// Text clipboard đọc lại giống HandleLocalUpdate; nullopt khi clipboard đang bận hay lỗi.
std::optional<std::string> CurrentText() {
#ifdef _WIN32
  return local_clipboard::TryGetText();
#else
  if (!local_clipboard::HasText()) return std::string{};
  std::unique_ptr<char, decltype(&SDL_free)> text(local_clipboard::GetText(), SDL_free);
  if (!text) return std::nullopt;
  return std::string(text.get());
#endif
}
#endif

void Reject(const std::shared_ptr<ClipboardTextChannels::Receipt>& receipt) {
  if (!receipt) return;
  // Chỉ đổi biên nhận còn chờ: kết quả Applied đã tới thì giữ nguyên.
  auto expected = WriteState::Pending;
  receipt->state.compare_exchange_strong(expected, WriteState::Rejected);
}

#ifndef __OHOS__
rc::WriteResult WriteToClipboard(const rc::PreparedWrite& prepared,
                                 std::optional<uint64_t> expected, uint64_t* sequence) {
  const auto& bundle = prepared.bundle;
  if (!bundle.html.empty() || !bundle.png.empty()) return local_clipboard::WriteRich(prepared, expected, sequence);
  // Bundle chỉ có text: ghi đúng như đường text cũ để hành vi dán văn bản không đổi.
#ifdef _WIN32
  switch (local_clipboard::TrySetText(bundle.text, expected, sequence)) {
    case Clipboard::TextWriteResult::Written: return rc::WriteResult::kWritten;
    case Clipboard::TextWriteResult::Busy: return rc::WriteResult::kBusy;
    case Clipboard::TextWriteResult::Superseded: return rc::WriteResult::kSuperseded;
    default: return rc::WriteResult::kFailed;
  }
#else
  if (!local_clipboard::SetText(bundle.text.c_str())) {
    LOG_ERROR("Failed to write clipboard text: {}", SDL_GetError());
    return rc::WriteResult::kFailed;
  }
  *sequence = local_clipboard::ChangeCount();
  return rc::WriteResult::kWritten;
#endif
}
#endif

}  // namespace

// Nội dung giàu của một lần sao chép. Luồng giao diện chỉ đọc html, digest, formats; worker
// gọi Png() để chuyển ảnh nguồn sang PNG đúng một lần rồi bỏ ảnh nguồn cho nhẹ bộ nhớ.
struct ClipboardController::RichSnapshot {
  RichSnapshot(std::string html_value, std::string image, rc::ImageKind kind)
      : html(std::move(html_value)),
        digest(rc::Digest(html, image, static_cast<uint32_t>(kind))),
        formats((html.empty() ? 0 : rc::kFormatHtml) | (image.empty() ? 0 : rc::kFormatPng)),
        image_(std::move(image)),
        kind_(kind) {}

  const std::string& Png() {
    std::call_once(png_once_, [this] {
      if (image_.empty()) return;
#ifndef __OHOS__
      png_ = rc::ToPng(image_, kind_);
#endif
      if (png_.empty())
        LOG_WARN("Rich clipboard image not sent: source_bytes={}, kind={}", image_.size(),
                 static_cast<uint32_t>(kind_));
      std::string{}.swap(image_);
    });
    return png_;
  }

  const std::string html;
  const uint64_t digest;
  const uint32_t formats;

 private:
  std::string image_;
  rc::ImageKind kind_;
  std::once_flag png_once_;
  std::string png_;
};

struct ClipboardController::RichWrite {
  rc::PreparedWrite prepared;
  uint64_t start_marker = 0;
};

struct ClipboardController::RichState : std::enable_shared_from_this<RichState> {
  // Một đích gửi: controlling nghĩa là máy này điều khiển remote (remote là RemoteSession).
  struct Target {
    std::string remote;
    std::weak_ptr<PeerEventHandler> events;
    std::weak_ptr<gui_detail::RemoteSession> viewer;
    bool controlling = false;
    // input_generation_ của phiên lúc bản sao được xếp gửi: tắt rồi bật đồng bộ thiết bị thì
    // lần gửi cũ dừng, như đường chữ thường bỏ bản sao có trước lúc bật lại.
    uint64_t input_generation = 0;
  };
  struct Peer {
    Target target;
    uint32_t formats = 0;
  };
  struct Inbound {
    std::weak_ptr<PeerEventHandler> events;
    rc::Assembler assembler;
    // Thế hệ đồng bộ, dấu thay đổi và input_generation lúc lần truyền đang ráp bắt đầu.
    uint64_t generation = 0, start_marker = 0, input_generation = 0;
  };
  struct Outgoing {
    Target target;
    uint32_t formats = 0;
    uint64_t revision = 0;
    std::string text;
    std::shared_ptr<RichSnapshot> snapshot;
    std::shared_ptr<ClipboardTextChannels::Receipt> receipt;
  };
  struct Control {
    Target target;
    std::string packet;
  };
  struct Incoming {
    Target target;
    uint64_t generation = 0, input_generation = 0, start_marker = 0;
    uint32_t id = 0, request = 0;
    std::string bundle;
  };
  struct Ack {
    uint32_t id = 0, received = 0;
  };
  struct Transfer {
    Outgoing job;
    rc::Sender sender;
    Clock::time_point progress_at, retry_at;
  };
  enum class SendStatus { kSent, kBusy, kClosed };

  explicit RichState(ClipboardController& controller) : owner(controller) {}
  ~RichState() { Stop(); }

  // Luồng mạng.
  void SetPeer(Target target, uint32_t formats) {
    std::lock_guard lock(mutex);
    std::erase_if(peers, [](const auto& entry) { return entry.second.target.events.expired(); });
    if (!formats) {
      peers.erase(target.remote);
      return;
    }
    auto remote = target.remote;
    peers[std::move(remote)] = Peer{std::move(target), formats};
  }

  std::optional<Peer> FindPeer(const std::string& remote) {
    std::lock_guard lock(mutex);
    const auto found = peers.find(remote);
    if (found == peers.end()) return std::nullopt;
    return found->second;
  }

  bool HasPeers() {
    std::lock_guard lock(mutex);
    std::erase_if(peers, [](const auto& entry) { return entry.second.target.events.expired(); });
    return !peers.empty();
  }

  // Gọi khi giữ mutex. Worker khởi động khi có việc đầu tiên.
  bool AcceptingLocked() {
    if (stopping || !owner.events_enabled_.load(std::memory_order_acquire)) return false;
    if (!thread.joinable()) thread = std::thread([this] { Run(); });
    return true;
  }

  bool Enqueue(Outgoing job) {
    {
      std::lock_guard lock(mutex);
      if (!AcceptingLocked()) return false;
      // Chỉ lần sao chép mới nhất cho mỗi peer có ý nghĩa.
      auto remote = job.target.remote;
      jobs[std::move(remote)] = std::move(job);
    }
    wake.notify_one();
    return true;
  }

  void PushControl(Target target, std::string packet) {
    {
      std::lock_guard lock(mutex);
      if (!AcceptingLocked()) return;
      if (controls.size() >= kMaxControls) controls.pop_front();
      controls.push_back({std::move(target), std::move(packet)});
    }
    wake.notify_one();
  }

  void Stop() {
    {
      std::lock_guard lock(mutex);
      stopping = true;
    }
    wake.notify_all();
    if (thread.joinable() && thread.get_id() != std::this_thread::get_id()) thread.join();
    std::lock_guard lock(mutex);
    for (auto& [_, job] : jobs) Reject(job.receipt);
    for (auto& [_, transfer] : active) Reject(transfer.job.receipt);
    jobs.clear();
    active.clear();
    controls.clear();
    retry_controls.clear();
    incoming.clear();
    acks.clear();
    results.clear();
    inbound.clear();
    peers.clear();
    // Cho phép khởi động lại sau Initialize.
    stopping = false;
  }

  // Luồng mạng: mọi gói rich trên luồng clipboard_files.
  void Receive(std::string_view packet, const std::string& remote, PeerEventHandler* source);
  // Worker.
  void Run();
  void Install(Outgoing job);
  void HandleIncoming(Incoming task);
  Clock::duration Pump();
  SendStatus Send(const Target& target, std::string_view packet, bool control);
  void Abort(Transfer& transfer, const char* reason);

  ClipboardController& owner;
  std::mutex mutex;
  std::condition_variable wake;
  std::unordered_map<std::string, Peer> peers;
  std::unordered_map<std::string, Inbound> inbound;
  std::unordered_map<std::string, Outgoing> jobs;
  std::deque<Control> controls;
  std::deque<Incoming> incoming;
  // Mỗi peer chỉ giữ xác nhận và kết quả mới nhất: mỗi peer chỉ có một lần truyền đang chạy
  // nên bản mới nhất là bản có ích, và peer gửi dồn dập không làm hàng đợi phình ra.
  std::unordered_map<std::string, Ack> acks;
  std::unordered_map<std::string, rc::Result> results;
  std::thread thread;
  bool stopping = false;
  // Chỉ worker dùng.
  uint32_t next_id = 0;
  std::unordered_map<std::string, Transfer> active;
  std::deque<Control> retry_controls;
};

void ClipboardController::RichState::Receive(std::string_view packet, const std::string& remote,
                                             PeerEventHandler* source) {
  auto& runtime = owner.owner_;
  if (!owner.events_enabled_.load(std::memory_order_acquire) || runtime.unattended_host_) return;
  const auto viewer = runtime.FindRemoteSession(remote);
  const auto events = viewer ? viewer->peer_events_ : runtime.ControllerEvents(remote);
  if (!events || events.get() != source || !events->DataAllowed() ||
      (!viewer && !runtime.IsAuthorizedController(remote))) return;
  const Target target{remote, events, viewer, viewer != nullptr};
  const auto type = static_cast<unsigned char>(packet[0]);
  if (type == rc::kProgress) {
    uint32_t id = 0, received = 0;
    if (!rc::ParseProgress(packet, &id, &received)) return;
    {
      std::lock_guard lock(mutex);
      if (!AcceptingLocked()) return;
      acks[remote] = Ack{id, received};
    }
    wake.notify_one();
    return;
  }
  if (type == rc::kResult) {
    rc::Result result;
    if (!rc::ParseResult(packet, &result)) return;
    // Biên nhận của phím dán chỉ có ở chiều máy này điều khiển remote.
    if (viewer && result.request)
      events->ClipboardText().Acknowledge(remote, result.request, result.applied);
    {
      std::lock_guard lock(mutex);
      if (!AcceptingLocked()) return;
      results[remote] = result;
    }
    wake.notify_one();
    return;
  }
  if (type == rc::kCancel) {
    uint32_t id = 0;
    if (!rc::ParseCancel(packet, &id)) return;
    std::lock_guard lock(mutex);
    const auto found = inbound.find(remote);
    if (found != inbound.end() && found->second.events.lock() == events)
      found->second.assembler.Cancel(id);
    return;
  }
  if (packet.size() <= rc::kChunkHeaderBytes) return;
  const auto chunk_id = rc::Read32(packet.data() + 1), chunk_request = rc::Read32(packet.data() + 5);
  const bool first = rc::Read32(packet.data() + 13) == 0;
  const auto generation = owner.sync_generation_.load();
  const bool focused = !viewer || viewer->CanSyncClipboard();
  if (!generation || !focused) {
    // Máy kia tự sao chép lúc stream không focus: bỏ, nhưng nhớ rằng nó mới hơn nội dung
    // máy này đang có, giống đường text (remote_copy_notices_ của ReceiveNativeText).
    if (!focused && first && generation && viewer->clipboard_sync_enabled_) {
      std::lock_guard notice_lock(owner.pending_mutex_);
      const auto& device = viewer->device_preference_key_;
      if (generation == owner.sync_generation_.load() && owner.events_enabled_.load() &&
          !viewer->closing_ && !viewer->view_only_ && !device.empty())
        owner.remote_copy_notices_[device] = {owner.LocalChangeCount(), viewer, 0};
    }
    uint32_t request = chunk_request;
    bool cancelled = false;
    {
      std::lock_guard lock(mutex);
      const auto found = inbound.find(remote);
      if (found != inbound.end() && !first)
        cancelled = found->second.assembler.Cancel(chunk_id, &request);
    }
    if (first || cancelled)
      PushControl(target, rc::ResultPacket(chunk_id, request, false));
    return;
  }
  // Dấu thay đổi lúc bắt đầu nhận: lúc ghi, nếu clipboard đã đổi vì người dùng sao chép
  // thì không đè lên. GetClipboardSequenceNumber và changeCount đọc được ở mọi luồng.
  // LocalChangeCount is the counter HandleLocalUpdate samples (the SDL watch on native
  // Wayland, where the native counter stays zero), so every marker uses the same one.
  const auto marker = first ? rc::ChangeMarker(owner.LocalChangeCount(), owner.clipboard_revision_.load()) : 0;
  const auto input = viewer ? viewer->input_generation_.load() : 0;
  rc::Assembler::Event event;
  uint64_t start_marker = 0, start_input = 0, start_generation = 0;
  bool stale = false;
  uint32_t stale_request = chunk_request;
  {
    std::lock_guard lock(mutex);
    if (stopping) return;
    if (!inbound.contains(remote))
      std::erase_if(inbound, [](const auto& entry) { return entry.second.events.expired(); });
    auto& slot = inbound[remote];
    if (slot.events.lock() != events) {
      slot = Inbound{};
      slot.events = events;
    }
    // Lần truyền bắt đầu trước khi tắt rồi bật lại đồng bộ thuộc thế hệ cũ: huỷ thay vì ráp
    // tiếp, để lần sao chép gửi trước khi tắt không được ghi sau khi bật lại.
    if (!first && slot.generation != generation) {
      stale = slot.assembler.Cancel(chunk_id, &stale_request);
    } else {
      event = slot.assembler.Receive(packet);
      if (event.started) {
        slot.generation = generation;
        slot.start_marker = marker;
        slot.input_generation = input;
      }
    }
    start_generation = slot.generation;
    start_marker = slot.start_marker;
    start_input = slot.input_generation;
  }
  if (stale) {
    PushControl(target, rc::ResultPacket(chunk_id, stale_request, false));
    return;
  }
  if (event.failed) {
    PushControl(target, rc::ResultPacket(event.id, event.request, false));
    return;
  }
  if (event.progress) PushControl(target, rc::ProgressPacket(event.id, event.received));
  if (!event.complete) return;
  {
    std::lock_guard lock(mutex);
    if (!AcceptingLocked()) return;
    // Lần sao chép mới hơn từ cùng máy thay lần cũ chưa kịp xử lý; hàng đợi có giới hạn.
    auto stale = std::find_if(incoming.begin(), incoming.end(),
                              [&remote](const Incoming& task) { return task.target.remote == remote; });
    if (stale == incoming.end() && incoming.size() >= kMaxIncoming) stale = incoming.begin();
    if (stale != incoming.end()) {
      if (controls.size() >= kMaxControls) controls.pop_front();
      controls.push_back({stale->target, rc::ResultPacket(stale->id, stale->request, false)});
      incoming.erase(stale);
    }
    incoming.push_back({target, start_generation, start_input, start_marker, event.id,
                        event.request, std::move(event.bundle)});
  }
  wake.notify_one();
}

void ClipboardController::RichState::Run() {
  std::unique_lock lock(mutex);
  while (!stopping) {
    auto new_jobs = std::exchange(jobs, {});
    auto new_controls = std::exchange(controls, {});
    auto new_acks = std::exchange(acks, {});
    auto new_results = std::exchange(results, {});
    std::optional<Incoming> task;
    if (!incoming.empty()) {
      task = std::move(incoming.front());
      incoming.pop_front();
    }
    lock.unlock();

    for (auto& control : new_controls) retry_controls.push_back(std::move(control));
    const auto now = Clock::now();
    for (const auto& [remote, ack] : new_acks) {
      const auto found = active.find(remote);
      if (found != active.end() && found->second.sender.Acknowledge(ack.id, ack.received))
        found->second.progress_at = now;
    }
    for (const auto& [remote, result] : new_results) {
      const auto found = active.find(remote);
      if (found == active.end() || found->second.sender.id() != result.id) continue;
      CLIPBOARD_LOG("Rich clipboard delivered: bytes={} applied={}", found->second.sender.total(),
                    result.applied);
      if (!result.applied) Reject(found->second.job.receipt);
      active.erase(found);
    }
    for (auto& [_, job] : new_jobs) Install(std::move(job));
    if (task) HandleIncoming(std::move(*task));
    auto wait = Pump();
    while (!retry_controls.empty()) {
      const auto status = Send(retry_controls.front().target, retry_controls.front().packet, true);
      if (status == SendStatus::kBusy) {
        wait = std::min<Clock::duration>(wait, kBusyRetry);
        break;
      }
      retry_controls.pop_front();
    }

    lock.lock();
    if (!stopping && jobs.empty() && controls.empty() && acks.empty() && results.empty() &&
        incoming.empty())
      wake.wait_for(lock, wait);
  }
}

void ClipboardController::RichState::Install(Outgoing job) {
  const auto previous = active.find(job.target.remote);
  if (previous != active.end()) {
    Abort(previous->second, "superseded");
    active.erase(previous);
  }
  if (job.revision != owner.clipboard_revision_.load()) {
    Reject(job.receipt);
    return;
  }
  std::string html, png;
  if (job.snapshot) {
    if (job.formats & rc::kFormatHtml) html = job.snapshot->html;
    if (job.formats & rc::kFormatPng) png = job.snapshot->Png();
  }
  job.snapshot.reset();
  const auto text_bytes = job.text.size();
  const auto bundle = rc::MakeBundle(std::move(job.text), std::move(html), std::move(png));
  if (bundle.Empty()) {
    CLIPBOARD_LOG("Rich clipboard copy not sent: no valid format, text_bytes={}", text_bytes);
    Reject(job.receipt);
    return;
  }
  const uint32_t request = job.receipt ? job.receipt->id : 0;
  rc::Sender sender(rc::NextId(next_id), request, rc::Encode(bundle));
  const auto now = Clock::now();
  CLIPBOARD_LOG("Rich clipboard sending: bytes={} formats={} to_viewer={}", sender.total(),
                bundle.Formats(), job.target.controlling);
  auto remote = job.target.remote;
  active.emplace(std::move(remote), Transfer{std::move(job), std::move(sender), now, now});
}

void ClipboardController::RichState::Abort(Transfer& transfer, const char* reason) {
  CLIPBOARD_LOG("Rich clipboard transfer stopped: {}, sent={} of {}", reason,
                transfer.sender.offset(), transfer.sender.total());
  if (transfer.sender.offset()) Send(transfer.job.target, rc::CancelPacket(transfer.sender.id()), true);
  Reject(transfer.job.receipt);
}

ClipboardController::RichState::SendStatus ClipboardController::RichState::Send(
    const Target& target, std::string_view packet, bool control) {
  auto& runtime = owner.owner_;
  const auto events = target.events.lock();
  if (!events) return SendStatus::kClosed;
  const auto callback = events->EnterCallback();
  if (!callback || !events->DataAllowed()) return SendStatus::kClosed;
  if (!target.controlling) {
    if (!runtime.IsAuthorizedController(target.remote) ||
        runtime.ControllerEvents(target.remote) != events) return SendStatus::kClosed;
    // -1 cũng là lúc cửa sổ gửi đầy: thử lại, quá lâu thì kStallTimeout huỷ.
    return runtime.SendControllerData(target.remote, packet.data(), packet.size(),
                                      kClipboardFilesStream) == 0
               ? SendStatus::kSent
               : SendStatus::kBusy;
  }
  const auto viewer = target.viewer.lock();
  std::shared_lock lock(runtime.remote_sessions_mutex_);
  if (!viewer || viewer->closing_ || !viewer->peer_ || viewer->peer_events_ != events)
    return SendStatus::kClosed;
  // Gói điều khiển (xác nhận, kết quả, huỷ) vẫn đi khi phiên chỉ xem hay tắt đồng bộ.
  if (!control && (viewer->view_only_ || !viewer->clipboard_sync_enabled_ ||
                   viewer->input_generation_.load() != target.input_generation))
    return SendStatus::kClosed;
  return MiniRtcSendReliableDataFrame(viewer->peer_, packet.data(), packet.size(),
                                      kClipboardFilesStream) == 0
             ? SendStatus::kSent
             : SendStatus::kBusy;
}

Clock::duration ClipboardController::RichState::Pump() {
  Clock::duration wait = kIdleWait;
  const auto now = Clock::now();
  for (auto it = active.begin(); it != active.end();) {
    auto& transfer = it->second;
    const char* stop = nullptr;
    if (transfer.job.target.events.expired()) stop = "peer closed";
    else if (transfer.job.revision != owner.clipboard_revision_.load()) stop = "local clipboard changed";
    else if (now - transfer.progress_at > kStallTimeout) stop = "timed out";
    while (!stop && transfer.sender.CanSend() && now >= transfer.retry_at) {
      const auto status = Send(transfer.job.target, transfer.sender.NextPacket(), false);
      if (status == SendStatus::kSent) {
        transfer.sender.Advance();
      } else if (status == SendStatus::kBusy) {
        transfer.retry_at = now + kBusyRetry;
      } else {
        stop = "peer unavailable";
      }
    }
    if (stop) {
      Abort(transfer, stop);
      it = active.erase(it);
      continue;
    }
    if (transfer.sender.CanSend()) wait = std::min<Clock::duration>(wait, kBusyRetry);
    ++it;
  }
  return wait;
}

void ClipboardController::RichState::HandleIncoming(Incoming task) {
  const auto reply = [weak = weak_from_this(), target = task.target, id = task.id,
                      request = task.request](bool applied) {
    if (const auto state = weak.lock()) state->PushControl(target, rc::ResultPacket(id, request, applied));
  };
  rc::Bundle bundle;
  const bool decoded = rc::Decode(task.bundle, &bundle);
  std::string{}.swap(task.bundle);
  if (!decoded) {
    LOG_WARN("Rich clipboard bundle rejected: malformed");
    reply(false);
    return;
  }
  auto write = std::make_shared<RichWrite>();
#ifndef __OHOS__
  write->prepared = rc::PrepareWrite(std::move(bundle));
#endif
  write->start_marker = task.start_marker;
  auto allowed = [&controller = owner, target = task.target, input = task.input_generation] {
    const auto events = target.events.lock();
    if (!events) return false;
    if (target.controlling) {
      const auto viewer = target.viewer.lock();
      return viewer && viewer->peer_events_ == events && viewer->input_generation_.load() == input;
    }
    return controller.owner_.IsAuthorizedController(target.remote) &&
           controller.owner_.ControllerEvents(target.remote) == events;
  };
  if (!owner.TryQueueRemoteText(task.generation, {}, {}, task.target.controlling ? task.target.remote : std::string{},
                                reply, std::move(allowed), std::move(write)))
    reply(false);
}

std::shared_ptr<ClipboardController::RichState> ClipboardController::MakeRichState(
    ClipboardController& owner) {
  return std::make_shared<RichState>(owner);
}

void ClipboardController::StopRich() { rich_->Stop(); }

void ClipboardController::SetRichSupport(const std::string& remote, PeerEventHandler* source,
                                         uint32_t formats) {
#ifndef __OHOS__
  if (!events_enabled_.load() || owner_.unattended_host_) return;
  const auto viewer = owner_.FindRemoteSession(remote);
  const auto events = viewer ? viewer->peer_events_ : owner_.ControllerEvents(remote);
  if (!events || events.get() != source || !events->DataAllowed()) return;
  const auto accepted = formats & rc::kKnownFormats;
  CLIPBOARD_LOG("Rich clipboard peer: formats={} to_viewer={}", accepted, viewer != nullptr);
  rich_->SetPeer({remote, events, viewer, viewer != nullptr}, accepted);
#endif
}

bool ClipboardController::ReceiveRich(const char* data, size_t size, const std::string& remote,
                                      PeerEventHandler* source) {
  if (!rc::IsPacket(data, size)) return false;
  rich_->Receive(std::string_view(data, size), remote, source);
  return true;
}

std::optional<int> ClipboardController::SendRich(const std::string& remote, const std::string& text,
                                                 const gui_detail::RemoteSession* viewer) {
  const auto peer = rich_->FindPeer(remote);
  if (!peer || peer->target.controlling != (viewer != nullptr)) return std::nullopt;
  const auto events = peer->target.events.lock();
  // Không gọi FindRemoteSession: SendPendingViewerText đang giữ remote_sessions_mutex_.
  if (!events || (viewer ? peer->target.viewer.lock().get() != viewer || viewer->peer_events_ != events
                         : owner_.ControllerEvents(remote) != events)) return std::nullopt;
  const auto snapshot = last_rich_ && text == last_text_ ? last_rich_ : nullptr;
  if (rc::RouteFor(!text.empty(), snapshot ? snapshot->formats : 0, peer->formats) == rc::Route::kNone)
    return 0;
  const auto revision = clipboard_revision_.load();
  auto receipt = viewer ? events->ClipboardText().StartWrite(remote, revision) : nullptr;
  RichState::Outgoing job{peer->target, peer->formats, revision, text, snapshot, receipt};
  if (viewer) job.target.input_generation = viewer->input_generation_.load();
  if (rich_->Enqueue(std::move(job))) return 0;
  Reject(receipt);
  return -1;
}

bool ClipboardController::SampleRich(LocalUpdate update, uint64_t change, bool baseline,
                                     std::string_view text, bool* has_rich, bool* same_rich) {
  *has_rich = false;
  *same_rich = true;
#ifndef __OHOS__
  if (!rich_->HasPeers()) {
    last_rich_.reset();
    return true;
  }
  if (!rc::ShouldSampleRich(change, baseline, update == LocalUpdate::ExternalChange,
                           text != last_text_)) {
    *has_rich = last_rich_ && last_rich_->formats;
    return true;
  }
  auto content = local_clipboard::ReadRich();
  if (!content) return false;
  // Có lần sao chép xen giữa lúc đọc text và lúc đọc phần giàu: bỏ mẫu này, lượt sau đọc lại.
  const auto text_after = change ? std::optional<std::string>{} : CurrentText();
  // `change` came from LocalChangeCount; comparing it with the native counter fails every
  // sample on native Wayland, where only the SDL watch counts copies.
  if (!rc::SameCopy(change, LocalChangeCount(), text, text_after)) {
    CLIPBOARD_LOG("Rich clipboard sample retried: clipboard changed while reading");
    return false;
  }
  if (content->dropped_image_bytes)
    CLIPBOARD_LOG("Rich clipboard image too large: {} bytes", content->dropped_image_bytes);
  const auto previous = last_rich_ ? last_rich_->digest : 0;
  if (!content->Formats()) {
    last_rich_.reset();
    *same_rich = previous == 0;
    return true;
  }
  auto snapshot = std::make_shared<RichSnapshot>(std::move(content->html), std::move(content->image),
                                                 content->image_kind);
  *has_rich = true;
  *same_rich = snapshot->digest == previous;
  if (!*same_rich) last_rich_ = std::move(snapshot);
#endif
  return true;
}

bool ClipboardController::LastCopyHasRichContent() const { return last_rich_ && last_rich_->formats; }

void ClipboardController::ApplyRichWrite(std::optional<PendingWrite>& write,
                                         const std::shared_ptr<gui_detail::RemoteSession>& source) {
  const auto finish = [&write](bool applied) {
    if (write->complete) write->complete(applied);
  };
#ifdef __OHOS__
  finish(false);
#else
  const auto rich = write->rich;
  const auto& bundle = rich->prepared.bundle;
  // Lấy mẫu lần sao chép cục bộ có thể chưa được báo, như ApplyPendingFiles.
  HandleLocalUpdate();
  const auto change = LocalChangeCount();
  const auto current = rc::ChangeMarker(change, clipboard_revision_.load());
  if (rc::LocalCopyIsNewer(rich->start_marker, current, last_remote_marker_)) {
    CLIPBOARD_LOG("Rich clipboard write dropped: newer local copy, formats={}", bundle.Formats());
    finish(false);
    return;
  }
  uint64_t sequence = 0;
#ifdef _WIN32
  if (Clock::now() >= write->expires_at) {
    LOG_WARN("Rich clipboard write timed out: formats={}", bundle.Formats());
    finish(false);
    return;
  }
  // Write conditionally from the first attempt on the sequence just checked: a copy made after
  // that check makes Write return kSuperseded instead of overwriting the newer copy.
  if (!write->local.change) write->local.change = change;
  const auto result = WriteToClipboard(rich->prepared, write->local.change, &sequence);
  if (result == rc::WriteResult::kBusy) {
    write->retry_at = Clock::now() + std::chrono::milliseconds(50);
    std::lock_guard lock(pending_mutex_);
    if (!pending_write_) {
      write.swap(pending_write_);
      return;
    }
  }
#else
  ClearFileOffer();
  const auto result = WriteToClipboard(rich->prepared, std::nullopt, &sequence);
#endif
  const bool written = result == rc::WriteResult::kWritten;
#if defined(__linux__) && !defined(__OHOS__)
  // WriteToClipboard returns the native counter, which stays zero on native Wayland. Record
  // this write on the SDL watch counter HandleLocalUpdate compares, as SetLocalTextWithoutSync
  // does; the watch skips updates this process owns.
  if (written && sdl_clipboard_changes_.load()) sequence = LocalChangeCount();
#endif
  if (written) {
#ifdef _WIN32
    ClearFileOffer();
#endif
    RecordLocalText(bundle.text, sequence);
    if (bundle.Formats())
      last_rich_ = std::make_shared<RichSnapshot>(bundle.html, bundle.png, rc::ImageKind::kPng);
    last_remote_marker_ = rc::ChangeMarker(sequence, clipboard_revision_.load());
    if (source) pending_text_devices_ = TextViewerDevices(source->device_preference_key_);
  } else if (result == rc::WriteResult::kFailed) {
    LOG_ERROR("Failed to write rich clipboard content");
  }
  CLIPBOARD_LOG("Rich clipboard applied: text={} html={} png={} written={} from_viewer={}",
                bundle.text.size(), bundle.html.size(), bundle.png.size(), written, source != nullptr);
  finish(written);
#endif
}

}  // namespace crossdesk
