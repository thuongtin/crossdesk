// Mô phỏng hai máy cho rich_clipboard_property_test (thuộc tính S1 tới S7 ghi ở đầu tệp .cpp).
// Mỗi hàm chép đúng các bước của mã thật (HandleLocalUpdate, SampleRich, SendRich,
// RichState::Install/Pump/Receive, ApplyRichWrite) và gọi chung các hàm thuần với mã thật.
#pragma once

#include "features/clipboard/clipboard_text_channels.h"
#include "features/clipboard/rich_clipboard_sync.h"
#include "rich_clipboard_test_support.h"

#include <deque>
#include <memory>
#include <optional>
#include <utility>

namespace rich_clipboard_test {

using Channels = crossdesk::ClipboardTextChannels;
using WriteState = Channels::WriteState;

namespace sim {

enum class Update { kCheck, kExternal };
inline const std::string kRemote = "peer";
inline std::mt19937* sim_random = nullptr;
// Khác null khi người dùng được phép sao chép giữa lúc đọc text và lúc đọc HTML hay ảnh. Lần
// sao chép xen giữa dùng bộ sinh riêng để các nhánh khác của mỗi seed vẫn chạy như trước.
inline uint32_t* sim_next_tag = nullptr;
inline std::mt19937* sim_race_random = nullptr;
// Phần trăm lần lấy mẫu gặp clipboard bận; test có kịch bản cố định đặt về 0.
inline size_t sim_busy_percent = 5;

struct Clip {
  std::string text, html, image;
  rc::ImageKind kind = rc::ImageKind::kNone;
  bool operator==(const Clip&) const = default;
};

// Ảnh của RichSnapshot: luồng giao diện đọc html, digest, formats; worker đổi ảnh sang PNG.
struct Snapshot {
  std::string html, image;
  rc::ImageKind kind = rc::ImageKind::kNone;
  uint64_t digest = 0;
  uint32_t formats = 0;
};

inline std::shared_ptr<const Snapshot> MakeSnapshot(std::string html, std::string image, rc::ImageKind kind) {
  auto snapshot = std::make_shared<Snapshot>();
  snapshot->digest = rc::Digest(html, image, uint32_t(kind));
  snapshot->formats = (html.empty() ? 0 : rc::kFormatHtml) | (image.empty() ? 0 : rc::kFormatPng);
  snapshot->html = std::move(html);
  snapshot->image = std::move(image);
  snapshot->kind = kind;
  return snapshot;
}

struct Job {
  uint32_t formats = 0;
  uint64_t revision = 0;
  std::string text;
  std::shared_ptr<const Snapshot> snapshot;
  std::shared_ptr<Channels::Receipt> receipt;
};

struct Transfer {
  Job job;
  rc::Sender sender;
};

struct Write {
  rc::Bundle bundle;
  uint64_t start_marker = 0;
  uint32_t id = 0, request = 0;
};

// Mốc để kiểm S2: số lần sao chép và nội dung clipboard lúc lần truyền bắt đầu.
struct Start {
  uint64_t copies = 0;
  Clip clip;
  bool event_pending = false;
  // Wayland: watch đã đếm một lần sao chép mà giao diện chưa lấy mẫu khi chunk đầu tới.
  bool unsampled = false;
};

struct Message {
  bool legacy = false;
  std::string bytes;
};

struct Copy {
  Clip clip;
  std::string png;
};

struct Machine {
  // counter: có số đếm của hệ điều hành (macOS, Windows). Không có thì là Linux; watch là
  // Wayland gốc, nơi watch SDL đếm lần sao chép của ứng dụng khác ngay lúc SDL xếp sự kiện.
  bool counter = true, watch = false, modern = true, controlling = false;
  uint32_t advertised = rc::kKnownFormats;
  // Hệ điều hành.
  Clip clip;
  uint64_t os_change = 1;
  bool external_pending = false;
  // Lần ghi của chính tiến trình: SDL xếp CLIPBOARD_UPDATE có owner (lấy mẫu như Check), macOS
  // thăm dò mỗi 250 ms.
  bool check_pending = false;
  // ClipboardController (luồng giao diện). watch_change là sdl_clipboard_changes_, unwatched
  // là unwatched_changes_.
  std::optional<uint64_t> sampled_change;
  std::string last_text;
  std::shared_ptr<const Snapshot> last_rich;
  uint64_t revision = 0, last_remote_marker = 0, watch_change = 1, unwatched = 0;
  // copied_text_counted_: CopyText đã đếm một bản sao mà chưa lần lấy mẫu nào tăng revision.
  bool copied_text_counted = false;
  uint32_t peer_formats = 0;
  Channels channels;
  std::vector<std::shared_ptr<Channels::Receipt>> receipts;
  // RichState (worker và luồng mạng).
  std::optional<Job> queued;
  std::optional<Transfer> active;
  uint32_t next_id = 0;
  rc::Assembler assembler;
  uint64_t start_marker = 0;
  Start start, pending_start;
  std::optional<Write> pending;
  // Lịch sử để kiểm thuộc tính.
  std::vector<Copy> copies;
  uint64_t user_copies = 0;
};

struct World {
  Machine machines[2];
  std::deque<Message> wire[2];  // wire[i]: gói máy i gửi sang máy kia, đúng thứ tự
};

struct Stats {
  size_t copies = 0, rich_applied = 0, legacy_applied = 0, dropped_newer_local = 0;
  size_t aborted = 0, cancels = 0, superseded = 0, windowed = 0, old_peer_seeds = 0;
  size_t linux_seeds = 0, exempt = 0, busy = 0, mid_sample_copies = 0, resampled = 0;
  size_t wayland_seeds = 0, late_samples = 0, own_copies = 0, in_app_copies = 0;
};
inline Stats stats;

inline void Reject(const std::shared_ptr<Channels::Receipt>& receipt) {
  if (!receipt) return;
  auto expected = WriteState::Pending;
  receipt->state.compare_exchange_strong(expected, WriteState::Rejected);
}

inline void CheckLegacyOrigin(const Machine& machine, const std::string& text) {
  for (auto it = machine.copies.rbegin(); it != machine.copies.rend(); ++it)
    if (it->clip.text == text) return;
  Fail("S1 legacy text sent that no user copied on this machine (echo)");
}

// S1 và S6: bundle gửi đi phải đúng là bundle của một lần sao chép trên chính máy này.
inline void CheckRichOrigin(const Machine& machine, const rc::Bundle& bundle, uint32_t formats) {
  for (auto it = machine.copies.rbegin(); it != machine.copies.rend(); ++it) {
    if (!bundle.png.empty() && bundle.png != it->png) continue;
    if (!bundle.html.empty() && bundle.html != it->clip.html) continue;
    const auto expected = rc::MakeBundle(it->clip.text, formats & rc::kFormatHtml ? it->clip.html : "",
                                         formats & rc::kFormatPng ? it->png : "");
    if (expected == bundle) return;
  }
  Fail("S1/S6 bundle sent that is not one user copy of this machine (echo or mixed copies), text=" +
       std::to_string(bundle.text.size()) + " html=" + std::to_string(bundle.html.size()) +
       " png=" + std::to_string(bundle.png.size()));
}

// LocalChangeCount: số đếm của hệ điều hành, số đếm của watch SDL trên Wayland gốc, còn lại 0.
inline uint64_t LocalChange(const Machine& machine) {
  return machine.counter ? machine.os_change : machine.watch ? machine.watch_change : 0;
}

// RichChangeMarker.
inline uint64_t Marker(const Machine& machine, uint64_t change) {
  return machine.watch ? rc::WatchedChangeMarker(machine.watch_change, machine.unwatched)
                       : rc::ChangeMarker(change, machine.revision);
}

inline void RecordLocalText(Machine& machine, const std::string& text, uint64_t sequence) {
  machine.sampled_change = sequence;
  machine.last_text = text;
  machine.last_rich.reset();
  ++machine.revision;
  ++machine.unwatched;  // watch SDL bỏ qua lần ghi của chính tiến trình
}

// SendPendingViewerText / SendToController -> SendRich, hoặc đường text cũ.
inline void Send(World& world, int from) {
  auto& machine = world.machines[from];
  const auto& text = machine.last_text;
  if (machine.modern && machine.peer_formats) {
    const auto snapshot = machine.last_rich;
    if (rc::RouteFor(!text.empty(), snapshot ? snapshot->formats : 0, machine.peer_formats) ==
        rc::Route::kNone) return;
    auto receipt = machine.controlling ? machine.channels.StartWrite(kRemote, machine.revision) : nullptr;
    if (receipt) machine.receipts.push_back(receipt);
    machine.queued = Job{machine.peer_formats, machine.revision, text, snapshot, receipt};
    return;
  }
  if (text.empty()) return;
  CheckLegacyOrigin(machine, text);
  world.wire[from].push_back({true, text});
}

inline void UserCopy(World& world, int index, std::mt19937& random, uint32_t& next_tag, bool fresh);

// ClipboardController::HandleLocalUpdate với SampleRich, phần liên quan tới text và nội dung giàu.
inline void SampleOnce(World& world, int index, Update update) {
  auto& machine = world.machines[index];
  // Clipboard bận (GetFiles, TryGetText hay ReadLocal thất bại): HandleLocalUpdate trả về
  // trước khi đổi trạng thái; lượt Poll sau đọc lại nên sự kiện vẫn coi như còn chờ.
  if (Chance(*sim_random, sim_busy_percent)) {
    ++stats.busy;
    return;
  }
  if (update == Update::kExternal) machine.external_pending = false;
  machine.check_pending = false;
  const uint64_t change = LocalChange(machine);
  // Linux luôn đọc lại nội dung (kPollClipboardContents), kể cả khi số đếm của watch không đổi.
  if (machine.counter && machine.sampled_change == change) return;
  const bool baseline = !machine.sampled_change;
  const std::string text = machine.clip.text;
  bool rich_content = false, same_rich = true;
  if (!machine.modern || !machine.peer_formats) {
    machine.last_rich.reset();
  } else if (!rc::ShouldSampleRich(change, baseline, update == Update::kExternal,
                                   text != machine.last_text)) {
    rich_content = machine.last_rich && machine.last_rich->formats;
  } else {
    // Text và phần giàu được đọc ở hai lần mở clipboard: người dùng có thể sao chép xen giữa.
    if (sim_next_tag && Chance(*sim_race_random, 5)) {
      UserCopy(world, index, *sim_race_random, *sim_next_tag, false);
      ++stats.mid_sample_copies;
    }
    const auto text_after = change ? std::optional<std::string>{} : std::optional<std::string>{machine.clip.text};
    if (!rc::SameCopy(change, LocalChange(machine), text, text_after)) {
      ++stats.resampled;
      return;
    }
    const uint64_t previous = machine.last_rich ? machine.last_rich->digest : 0;
    if (machine.clip.html.empty() && machine.clip.image.empty()) {
      machine.last_rich.reset();
      same_rich = previous == 0;
    } else {
      auto snapshot = MakeSnapshot(machine.clip.html, machine.clip.image, machine.clip.kind);
      rich_content = true;
      same_rich = snapshot->digest == previous;
      if (!same_rich) machine.last_rich = std::move(snapshot);
    }
  }
  const bool new_copy = change ? machine.sampled_change != change : update == Update::kExternal;
  if (text.empty() && !rich_content) {
    machine.sampled_change = change;
    if (!baseline && (new_copy || !machine.last_text.empty())) ++machine.revision;
    machine.last_text.clear();
    return;
  }
  machine.sampled_change = change;
  // Linux: text_notice_revision_ chỉ được đặt khi hiện thông báo text; mô phỏng không có.
  const bool repeated_copy = !baseline && new_copy && change;
  if (text == machine.last_text && same_rich && !repeated_copy) return;
  machine.last_text = text;
  if (baseline) return;
  ++machine.revision;
  Send(world, index);
}

// HandleLocalUpdate cùng CountUnwatched: revision tăng ở lần lấy mẫu này là thay đổi watch bỏ
// sót, trừ khi CopyText đã đếm nó hoặc watch đã tiến từ lần lấy mẫu trước (watch đã đếm lần
// sao chép đó).
inline void Sample(World& world, int index, Update update) {
  auto& machine = world.machines[index];
  const auto revision = machine.revision;
  const auto previous = machine.sampled_change;
  SampleOnce(world, index, update);
  if (machine.revision == revision) return;
  if (std::exchange(machine.copied_text_counted, false)) return;
  const bool watched = machine.watch && previous && machine.sampled_change &&
                       *machine.sampled_change != *previous;
  if (!watched) ++machine.unwatched;
}

inline void Abort(World& world, int from) {
  auto& machine = world.machines[from];
  ++stats.aborted;
  if (machine.active->sender.offset()) {
    world.wire[from].push_back({false, rc::CancelPacket(machine.active->sender.id())});
    ++stats.cancels;
  }
  Reject(machine.active->job.receipt);
  machine.active.reset();
}

inline void Install(World& world, int from, Job job) {
  auto& machine = world.machines[from];
  if (machine.active) Abort(world, from);
  if (job.revision != machine.revision) {
    Reject(job.receipt);
    return;
  }
  std::string html, png;
  if (job.snapshot) {
    if (job.formats & rc::kFormatHtml) html = job.snapshot->html;
    if (job.formats & rc::kFormatPng) png = rc::PortableToPng(job.snapshot->image, job.snapshot->kind);
  }
  const auto bundle = rc::MakeBundle(std::move(job.text), std::move(html), std::move(png));
  if (bundle.Empty()) {
    Reject(job.receipt);
    return;
  }
  CheckRichOrigin(machine, bundle, job.formats);
  const uint32_t request = job.receipt ? job.receipt->id : 0;
  auto encoded = rc::Encode(bundle);
  if (encoded.size() > rc::kWindowBytes) ++stats.windowed;
  machine.active.emplace(Transfer{std::move(job), rc::Sender(rc::NextId(machine.next_id), request,
                                                             std::move(encoded))});
}

inline void Pump(World& world, int from, std::mt19937& random) {
  auto& machine = world.machines[from];
  if (machine.queued) {
    auto job = std::move(*machine.queued);
    machine.queued.reset();
    Install(world, from, std::move(job));
  }
  if (!machine.active) return;
  if (machine.active->job.revision != machine.revision) {
    Abort(world, from);
    return;
  }
  for (auto budget = Pick(random, 1, 8); budget && machine.active->sender.CanSend(); --budget) {
    world.wire[from].push_back({false, machine.active->sender.NextPacket()});
    machine.active->sender.Advance();
  }
}

inline void Reply(World& world, int index, std::string packet) {
  world.wire[index].push_back({false, std::move(packet)});
}

// RichState::Receive (luồng mạng) và HandleIncoming.
inline void Deliver(World& world, int from) {
  auto message = std::move(world.wire[from].front());
  world.wire[from].pop_front();
  const int to = 1 - from;
  auto& machine = world.machines[to];
  if (message.legacy) {
    CHECK(!message.bytes.empty(), "S4 legacy text is never empty");
    machine.clip = Clip{message.bytes, {}, {}};
    const uint64_t sequence = machine.counter ? ++machine.os_change : LocalChange(machine);
    RecordLocalText(machine, message.bytes, sequence);
    ++stats.legacy_applied;
    return;
  }
  if (!machine.modern) {
    Fail("S4 rich packet reached an old peer");
    return;
  }
  const auto& packet = message.bytes;
  const auto type = static_cast<unsigned char>(packet[0]);
  if (type == rc::kProgress) {
    uint32_t id = 0, received = 0;
    if (rc::ParseProgress(packet, &id, &received) && machine.active)
      machine.active->sender.Acknowledge(id, received);
    return;
  }
  if (type == rc::kResult) {
    rc::Result result;
    CHECK(rc::ParseResult(packet, &result), "result packet parses");
    if (machine.controlling && result.request)
      machine.channels.Acknowledge(kRemote, result.request, result.applied);
    if (machine.active && machine.active->sender.id() == result.id) {
      if (!result.applied) Reject(machine.active->job.receipt);
      machine.active.reset();
    }
    return;
  }
  if (type == rc::kCancel) {
    uint32_t id = 0;
    if (rc::ParseCancel(packet, &id)) machine.assembler.Cancel(id);
    return;
  }
  const bool first = rc::Read32(packet.data() + 13) == 0;
  const uint64_t marker = first ? Marker(machine, LocalChange(machine)) : 0;
  auto event = machine.assembler.Receive(packet);
  if (event.started) {
    machine.start_marker = marker;
    machine.start = Start{machine.user_copies, machine.clip, machine.external_pending,
                          machine.watch && machine.sampled_change != machine.watch_change};
  }
  if (event.failed) {
    Fail("assembler failed on an ordered stream");
    Reply(world, to, rc::ResultPacket(event.id, event.request, false));
    return;
  }
  if (event.progress) Reply(world, to, rc::ProgressPacket(event.id, event.received));
  if (!event.complete) return;
  rc::Bundle bundle;
  if (!rc::Decode(event.bundle, &bundle)) {
    Fail("received bundle does not decode");
    Reply(world, to, rc::ResultPacket(event.id, event.request, false));
    return;
  }
  // Lần sao chép mới hơn từ cùng máy thay lần cũ chưa kịp ghi.
  if (machine.pending) {
    ++stats.superseded;
    Reply(world, to, rc::ResultPacket(machine.pending->id, machine.pending->request, false));
  }
  machine.pending = Write{std::move(bundle), machine.start_marker, event.id, event.request};
  machine.pending_start = machine.start;
}

// ClipboardController::ApplyRichWrite trên luồng giao diện.
inline void Apply(World& world, int index) {
  auto& machine = world.machines[index];
  if (!machine.pending) return;
  auto write = std::move(*machine.pending);
  machine.pending.reset();
  Sample(world, index, Update::kCheck);
  const uint64_t current = Marker(machine, LocalChange(machine));
  if (rc::LocalCopyIsNewer(write.start_marker, current, machine.last_remote_marker)) {
    ++stats.dropped_newer_local;
    // Linux không có watch chỉ thấy lần sao chép khi lấy mẫu, có thể sau chunk đầu. Watch trên
    // Wayland đếm lúc SDL xếp sự kiện nên không được hưởng ngoại lệ này (PR 58 Devin).
    CHECK(machine.user_copies != machine.pending_start.copies ||
              (!machine.counter && !machine.watch && machine.pending_start.event_pending),
          "S7 remote write dropped without a newer local copy");
    Reply(world, index, rc::ResultPacket(write.id, write.request, false));
    return;
  }
  const auto& start = machine.pending_start;
  if (machine.user_copies != start.copies) {
    // Linux không có số đếm: chỉ biết lần sao chép qua sự kiện hoặc text đổi. Sự kiện còn chờ
    // hay nội dung trở lại đúng như lúc bắt đầu là giới hạn đã ghi trong docs/VERIFY.md.
    // Watch trên Wayland đếm mọi lần sao chép nên không có giới hạn này.
    const bool linux_limit = !machine.counter && !machine.watch &&
                             (start.event_pending || machine.external_pending || machine.clip == start.clip);
    if (linux_limit) ++stats.exempt;
    else Fail("S2 remote write overwrote a newer local copy");
  }
  const auto& bundle = write.bundle;
  machine.clip = Clip{bundle.text, bundle.html, bundle.png,
                      bundle.png.empty() ? rc::ImageKind::kNone : rc::ImageKind::kPng};
  const uint64_t sequence = machine.counter ? ++machine.os_change : LocalChange(machine);
  RecordLocalText(machine, bundle.text, sequence);
  if (bundle.Formats()) machine.last_rich = MakeSnapshot(bundle.html, bundle.png, rc::ImageKind::kPng);
  machine.last_remote_marker = Marker(machine, sequence);
  if (start.unsampled) ++stats.late_samples;
  ++stats.rich_applied;
  Reply(world, index, rc::ResultPacket(write.id, write.request, true));
}

inline Clip RandomCopy(std::mt19937& random, const Machine& machine, uint32_t tag, bool fresh) {
  Clip clip;
  const auto label = "[c" + std::to_string(tag) + "]";
  // Text mới, giữ đúng text hiện tại (chỉ HTML hay ảnh đổi), hoặc không có text.
  const auto text_kind = fresh ? (Chance(random, 85) ? 0 : 9) : Pick(random, 0, 9);
  if (text_kind < 6) {
    clip.text = label + " " + RandomText(random, Pick(random, 1, 40));
    if (Chance(random, 4)) clip.text += std::string(Pick(random, 100000, 300000), 'x');
    else if (Chance(random, 1)) clip.text += std::string(Pick(random, 1100000, 1500000), 'y');
  } else if (text_kind < 8) {
    clip.text = machine.clip.text;
  }
  if (Chance(random, 40))
    clip.html = Chance(random, 15) ? "<img src=\"" + label + ".png\">"
                                   : "<p><b>" + label + "</b> đoạn văn</p>";
  if (Chance(random, 35) || (fresh && clip.text.empty())) {
    const auto width = uint32_t(Pick(random, 1, 12)), height = uint32_t(Pick(random, 1, 12));
    auto rgba = RandomRgba(random, width, height);
    // Điểm ảnh đầu mang tag để hai lần sao chép không bao giờ có cùng ảnh.
    rgba[0] = tag & 0xff;
    rgba[1] = (tag >> 8) & 0xff;
    rgba[2] = (tag >> 16) & 0xff;
    if (machine.counter && Chance(random, 50)) {
      clip.image = rc::RgbaToDibV5(rgba.data(), width, height);
      clip.kind = rc::ImageKind::kDib;
    } else {
      clip.image = Png(rgba, width, height);
      clip.kind = rc::ImageKind::kPng;
    }
  }
  return clip;
}

inline void UserCopy(World& world, int index, std::mt19937& random, uint32_t& next_tag, bool fresh) {
  auto& machine = world.machines[index];
  auto clip = !fresh && Chance(random, 15) ? machine.clip : RandomCopy(random, machine, ++next_tag, fresh);
  auto png = rc::PortableToPng(clip.image, clip.kind);
  machine.copies.push_back({clip, std::move(png)});
  machine.clip = std::move(clip);
  ++machine.user_copies;
  ++stats.copies;
  if (machine.counter) ++machine.os_change;
  if (machine.watch) ++machine.watch_change;
  machine.external_pending = true;
}

// Copy Password (SetLocalTextWithoutSync): người dùng sao chép ngay trong CrossDesk. Không gửi
// sang máy kia (không vào copies, nên gửi đi là lỗi S1), không có sự kiện của ứng dụng khác và
// watch SDL bỏ qua, nhưng vẫn là bản sao cục bộ mới mà lần ghi từ xa cũ hơn không được đè lên.
inline void OwnCopy(World& world, int index, uint32_t& next_tag) {
  auto& machine = world.machines[index];
  const auto text = "[p" + std::to_string(++next_tag) + "] password";
  machine.clip = Clip{text, {}, {}};
  ++machine.user_copies;
  ++stats.own_copies;
  const uint64_t sequence = machine.counter ? ++machine.os_change : LocalChange(machine);
  RecordLocalText(machine, text, sequence);
}

// Copy Device ID, chẩn đoán, LAN hay thông tin ghép đôi (CopyText): ghi thẳng vào clipboard rồi
// gửi đi như mọi bản sao khác (nên vào copies). Watch SDL bỏ qua lần ghi của chính tiến trình,
// và lần lấy mẫu sau có thể gán bản sao này cho một bản sao watch đã đếm mà chưa ai lấy mẫu,
// nên CopyText tự đếm nó (PR 58 Devin).
inline void InAppCopy(World& world, int index, uint32_t& next_tag) {
  auto& machine = world.machines[index];
  machine.clip = Clip{"[d" + std::to_string(++next_tag) + "] device id", {}, {}};
  machine.copies.push_back({machine.clip, {}});
  ++machine.user_copies;
  ++stats.copies;
  ++stats.in_app_copies;
  if (machine.counter) ++machine.os_change;
  ++machine.unwatched;
  machine.copied_text_counted = true;
  machine.check_pending = true;
}

inline bool Quiet(const World& world) {
  for (int i = 0; i < 2; ++i) {
    const auto& machine = world.machines[i];
    if (!world.wire[i].empty() || machine.queued || machine.active || machine.pending ||
        machine.external_pending || machine.check_pending) return false;
  }
  return true;
}

inline void Settle(World& world, std::mt19937& random) {
  for (int round = 0; round < 20000; ++round) {
    if (Quiet(world)) return;
    for (int i = 0; i < 2; ++i) {
      if (world.machines[i].external_pending) Sample(world, i, Update::kExternal);
      Sample(world, i, Update::kCheck);
      Pump(world, i, random);
    }
    for (int i = 0; i < 2; ++i)
      while (!world.wire[i].empty()) Deliver(world, i);
    for (int i = 0; i < 2; ++i) Apply(world, i);
  }
  Fail("S3 clipboards never settle (stuck transfer or echo loop)");
}

inline Clip ExpectedAt(const Machine& source, const Machine& target, const Copy& copy) {
  if (source.modern && target.modern) {
    const auto formats = source.peer_formats;
    const uint32_t content = (copy.clip.html.empty() ? 0 : rc::kFormatHtml) |
                             (copy.clip.image.empty() ? 0 : rc::kFormatPng);
    if (rc::RouteFor(!copy.clip.text.empty(), content, formats) != rc::Route::kRich) return target.clip;
    const auto bundle = rc::MakeBundle(copy.clip.text, formats & rc::kFormatHtml ? copy.clip.html : "",
                                       formats & rc::kFormatPng ? copy.png : "");
    if (bundle.Empty()) return target.clip;
    return Clip{bundle.text, bundle.html, bundle.png,
                bundle.png.empty() ? rc::ImageKind::kNone : rc::ImageKind::kPng};
  }
  return copy.clip.text.empty() ? target.clip : Clip{copy.clip.text, {}, {}};
}

inline void RunSeed(uint32_t seed) {
  std::mt19937 random(seed), race_random(seed ^ 0x9e3779b9u);
  sim_random = &random;
  sim_race_random = &race_random;
  context_label = "seed " + std::to_string(seed);
  World world;
  uint32_t next_tag = 0;
  for (int i = 0; i < 2; ++i) {
    auto& machine = world.machines[i];
    machine.counter = Chance(random, 60);
    // Bộ sinh riêng để các nhánh khác của mỗi seed vẫn chạy như trước.
    machine.watch = !machine.counter && Chance(race_random, 50);
    machine.modern = Chance(random, 80);
    machine.controlling = i == 0;
    machine.advertised = Chance(random, 80) ? rc::kKnownFormats
                                            : (Chance(random, 50) ? rc::kFormatHtml : rc::kFormatPng);
    if (!machine.counter) ++stats.linux_seeds;
    if (machine.watch) ++stats.wayland_seeds;
  }
  const bool both_modern = world.machines[0].modern && world.machines[1].modern;
  if (!both_modern) ++stats.old_peer_seeds;
  for (int i = 0; i < 2; ++i)
    world.machines[i].peer_formats = both_modern ? world.machines[1 - i].advertised : 0;
  if (both_modern) world.machines[0].channels.SetSupport(kRemote, true, true);
  for (int i = 0; i < 2; ++i) {
    auto& machine = world.machines[i];
    machine.clip = RandomCopy(random, machine, ++next_tag, false);
    machine.copies.push_back({machine.clip, rc::PortableToPng(machine.clip.image, machine.clip.kind)});
    Sample(world, i, Update::kCheck);
  }

  sim_next_tag = &next_tag;
  for (auto steps = Pick(random, 10, 80); steps; --steps) {
    const int i = int(Pick(random, 0, 1));
    auto& machine = world.machines[i];
    switch (Pick(random, 0, 9)) {
      case 0:
      case 1: UserCopy(world, i, random, next_tag, false); break;
      case 2:
        Sample(world, i, machine.external_pending && Chance(random, 70) ? Update::kExternal
                                                                         : Update::kCheck);
        break;
      case 3:
      case 4: Pump(world, i, random); break;
      case 5:
      case 6:
      case 7:
        for (auto count = Pick(random, 1, 6); count && !world.wire[i].empty(); --count) Deliver(world, i);
        break;
      case 8: Apply(world, i); break;
      default:
        if (Chance(random, 20)) Settle(world, random);
        else if (Chance(race_random, 30)) OwnCopy(world, i, next_tag);
        // Linux không có số đếm lẫn watch chỉ thấy bản sao này khi đọc lại nội dung, có thể sau
        // chunk đầu: giới hạn đã ghi trong docs/VERIFY.md, nên không mô phỏng ở đó.
        else if ((machine.counter || machine.watch) && Chance(race_random, 30)) InAppCopy(world, i, next_tag);
        break;
    }
  }
  Settle(world, random);
  // Lần sao chép cuối phải là lần cuối, để kiểm được máy kia nhận đúng nó.
  sim_next_tag = nullptr;
  for (int i = 0; i < 2; ++i)
    for (const auto& receipt : world.machines[i].receipts)
      CHECK(receipt->state.load() != WriteState::Pending, "S5 every paste receipt resolves");

  const int source = int(Pick(random, 0, 1));
  const auto receipts_before = world.machines[0].receipts.size();
  UserCopy(world, source, random, next_tag, true);
  const auto& copy = world.machines[source].copies.back();
  const auto expected = ExpectedAt(world.machines[source], world.machines[1 - source], copy);
  Settle(world, random);
  CHECK(world.machines[source].clip == copy.clip, "S3 the copying machine keeps its copy");
  CHECK(world.machines[1 - source].clip == expected, "S3 the other machine gets the last copy");
  const bool expect_ack = source == 0 && both_modern && !(expected == world.machines[1].clip &&
                                                          world.machines[0].receipts.size() == receipts_before);
  if (expect_ack) {
    CHECK(world.machines[0].receipts.size() > receipts_before &&
              world.machines[0].receipts.back()->state.load() == WriteState::Applied,
          "S5 the last copy is acknowledged as applied");
  }
}

}  // namespace sim

}  // namespace rich_clipboard_test
