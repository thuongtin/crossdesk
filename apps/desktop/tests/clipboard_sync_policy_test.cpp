#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>

#include "features/clipboard/clipboard_sync_policy.h"

namespace {

using crossdesk::ClipboardTextHash;
using crossdesk::KeepFilesUnsent;
using crossdesk::LocalChangeLog;
using crossdesk::kMaxDeferredSendAttempts;
using crossdesk::LocalOnlyText;
using crossdesk::RelayTextToViewer;
using crossdesk::ResyncOnStreamFocus;
using crossdesk::RetryDeferredSend;
using crossdesk::ViewerClipboardRecords;

bool Expect(bool condition, const char* message) {
  if (condition) return true;
  std::cerr << message << '\n';
  return false;
}

std::string ReadSource(const char* relative) {
  // Đi ngược từ thư mục chạy test lên gốc repo để đọc mã nguồn thật.
  for (auto dir = std::filesystem::current_path(); !dir.empty();
       dir = dir.parent_path()) {
    const auto file = dir / relative;
    if (std::filesystem::exists(dir / "xmake.lua") && std::filesystem::exists(file)) {
      std::ifstream stream(file, std::ios::binary);
      std::ostringstream content;
      content << stream.rdbuf();
      return content.str();
    }
    if (dir == dir.parent_path()) break;
  }
  return {};
}

std::string FunctionBody(const std::string& source, const char* signature) {
  const auto start = source.find(signature);
  if (start == std::string::npos) return {};
  const auto end = source.find("\n}", start);
  return source.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

// Bản sao chép làm lúc chưa có phiên nhận clipboard phải tới máy kia khi cửa sổ
// stream có quyền điều khiển nhận focus.
bool FocusSendsACopyMadeWithoutRecipients() {
  bool ok = true;
  ok &= Expect(ResyncOnStreamFocus(true, true, 42, 41),
               "a copy made while nothing could receive it is sent on stream focus");
  ok &= Expect(!ResyncOnStreamFocus(true, true, 41, 41),
               "an unchanged clipboard stays a baseline on stream focus");
  return ok;
}

// Chỉ lúc nhận focus mới được gửi bù; các nguồn khác vẫn giữ hành vi baseline
// để máy vừa kết nối không nhận nội dung cũ.
bool OtherSamplesKeepTheBaseline() {
  bool ok = true;
  ok &= Expect(!ResyncOnStreamFocus(true, false, 42, 41),
               "a first sample from a poll or a new controller stays a baseline");
  ok &= Expect(!ResyncOnStreamFocus(false, true, 42, 41),
               "a sample that already went through the normal send path is not resent");
  return ok;
}

// Phiên nối lại: lần poll định kỳ ghi bản sao chép làm trong lúc mất kết nối làm
// mốc (số đếm 42, chưa gửi), rồi người dùng bấm lại vào cửa sổ stream.
bool ReconnectBaselineIsSentOnFocus() {
  return Expect(ResyncOnStreamFocus(true, true, 42, 41),
                "a baseline recorded by a poll before the stream regained focus is sent");
}

// Bản sao chép đã tới máy kia (số đếm 42 được ghi nhận), sau đó tắt rồi bật lại
// quyền điều khiển mà không sao chép gì mới: không gửi lại để ghi đè thứ máy kia
// vừa sao chép. Một bản sao chép mới (43) thì vẫn được gửi.
bool ReenabledControlDoesNotReplayASyncedCopy() {
  bool ok = true;
  ok &= Expect(!ResyncOnStreamFocus(true, true, 42, 42),
               "a copy the viewer already received is not replayed");
  ok &= Expect(ResyncOnStreamFocus(true, true, 43, 42),
               "a new copy made while control was off is sent");
  return ok;
}

// Linux không có số đếm thay đổi (luôn 0), nên không phân biệt được bản mới.
bool PlatformsWithoutChangeCountKeepTheBaseline() {
  return Expect(!ResyncOnStreamFocus(true, true, 0, 0),
                "a platform without a change count keeps the baseline");
}

// Lời mời nhận tệp chỉ là lời hứa: tệp được tải khi máy kia dán, và lời mời bị
// xóa khi kết nối rớt. Nếu SendLocalFiles ghi nhận nó là đã giao (cập nhật
// known_change_), lần nhận focus sau khi nối lại sẽ không mời lại và máy kia mất
// tệp đã sao chép.
bool FileOffersDoNotCountAsDelivered() {
  const auto source =
      ReadSource("apps/desktop/src/gui/features/clipboard/clipboard_files_controller.cpp");
  if (!Expect(!source.empty(), "clipboard_files_controller.cpp must be readable"))
    return false;
  const auto start = source.find("void ClipboardController::SendLocalFiles(");
  if (!Expect(start != std::string::npos, "SendLocalFiles must be defined there"))
    return false;
  const auto end = source.find("\n}", start);
  const auto body = source.substr(start, end == std::string::npos ? std::string::npos
                                                                  : end - start);
  return Expect(body.find("RecordViewerSync()") == std::string::npos,
                "a queued file offer must not be recorded as delivered");
}

// Máy điều khiển nối tới máy A và máy B. Văn bản sao chép trên A được ghi vào
// clipboard của máy điều khiển (số đếm 42, mốc khởi động là 7), nên số đếm bằng
// mốc chung của lần ghi đó. Khi cửa sổ stream của B nhận focus, B chưa giữ lần
// sao chép này nên phải nhận nó; A là máy nguồn (đã ghi nhận 42) nên không nhận lại.
bool TextFromOneHostReachesAnother() {
  bool ok = true;
  ok &= Expect(RelayTextToViewer(42, 7, 0),
               "text copied on host A is sent to host B when B gains focus");
  ok &= Expect(!RelayTextToViewer(42, 7, 42),
               "text is not echoed back to the host it came from");
  return ok;
}

// B đã nhận lần sao chép 42; một lần sao chép mới (43, từ A hoặc trên máy điều
// khiển, kể cả ra đúng văn bản cũ) vẫn phải tới B. Lần B đã nhận thì không gửi
// lại, để không ghi đè thứ người dùng bên đó sao chép sau đó.
bool AHostReceivesEachCopyOnce() {
  bool ok = true;
  ok &= Expect(RelayTextToViewer(43, 7, 42),
               "a host that holds an older copy receives the new copy");
  ok &= Expect(!RelayTextToViewer(42, 7, 42),
               "a host that already holds the copy does not receive it again");
  return ok;
}

// Nội dung có từ trước lúc khởi động không bao giờ được gửi tiếp, và nền tảng
// không có số đếm thay đổi (Linux) không phân biệt được nội dung đó.
bool ContentFromBeforeStartupIsNotRelayed() {
  bool ok = true;
  ok &= Expect(!RelayTextToViewer(7, 7, 0),
               "clipboard content from before startup is not relayed");
  ok &= Expect(!RelayTextToViewer(0, 0, 0),
               "a platform without a change count does not relay");
  return ok;
}

// B tự sao chép (bị bỏ vì cửa sổ stream của B không có focus) khi clipboard của
// máy điều khiển ở số đếm 42, nên 42 được ghi cho B. Lúc B nhận focus, bản của B
// mới hơn nên không bị ghi đè. Một lần sao chép mới hơn trên máy điều khiển (43)
// thì tới B.
bool AHostsOwnNewerCopyIsKept() {
  bool ok = true;
  ok &= Expect(!RelayTextToViewer(42, 7, 42),
               "a copy the host made after the controller's current copy is kept");
  ok &= Expect(RelayTextToViewer(43, 7, 42),
               "a newer copy on the controller reaches the host");
  return ok;
}

// Copy Password ghi mật khẩu truy cập của máy điều khiển vào clipboard mà không
// đồng bộ. Văn bản đó không bao giờ được gửi tiếp tới phiên xem nào, kể cả khi số
// đếm tăng thêm mà nội dung không đổi; văn bản khác thì vẫn được gửi.
bool CopiedPasswordsAreNeverRelayed() {
  const std::optional<size_t> password = ClipboardTextHash("access password");
  bool ok = true;
  ok &= Expect(LocalOnlyText(password, "access password"),
               "a copied access password is never relayed");
  ok &= Expect(!LocalOnlyText(password, "copied later"), "other text is still relayed");
  ok &= Expect(!LocalOnlyText(std::nullopt, "access password"),
               "nothing is held back before Copy Password is used");
  const auto source =
      ReadSource("apps/desktop/src/gui/features/clipboard/clipboard_controller.cpp");
  if (!Expect(!source.empty(), "clipboard_controller.cpp must be readable")) return false;
  const auto local = FunctionBody(source, "bool ClipboardController::SetLocalTextWithoutSync(");
  const auto apply = FunctionBody(source, "void ClipboardController::ApplyPendingWrite(");
  const auto relay = FunctionBody(source, "void ClipboardController::RelayTextToViewers(");
  ok &= Expect(local.find("local_only_text_ = ") != std::string::npos,
               "a write without sync marks its text as local only");
  ok &= Expect(apply.find("SetLocalTextWithoutSync(") == std::string::npos &&
                   apply.find("WriteLocalText(") != std::string::npos,
               "text from a remote host is written without the local-only mark");
  ok &= Expect(relay.find("LocalOnlyText(local_only_text_, last_text_)") != std::string::npos,
               "the relay honors the local-only mark");
  // Nhánh gửi thường cũng phải kiểm trước khi gửi, vì một lần lấy mẫu sau khi văn
  // bản đã đồng bộ bị xoá có thể đọc lại mật khẩu như một lần sao chép mới.
  const auto update = FunctionBody(source, "void ClipboardController::HandleLocalUpdate(");
  const auto guard = update.find("LocalOnlyText(local_only_text_, last_text_)");
  const auto send = update.find("SendToPeers(last_text_");
  ok &= Expect(guard != std::string::npos && send != std::string::npos && guard < send,
               "the normal send path honors the local-only mark");
  return ok;
}

// Phiên bị thay khi kết nối rớt rồi nối lại; bản ghi theo thiết bị vẫn còn, nên
// lần sao chép B đã nhận (42) không bị gửi lại và ghi đè thứ người dùng bên B
// sao chép trong lúc mất kết nối. Thiết bị chưa từng nhận nó (C) thì vẫn nhận.
bool ReconnectingKeepsWhatAHostHolds() {
  ViewerClipboardRecords records;
  records.Hold("host-b", 42);
  bool ok = true;
  ok &= Expect(!RelayTextToViewer(42, 7, records.Held("host-b")),
               "a reconnected host does not receive a copy it already holds");
  ok &= Expect(RelayTextToViewer(42, 7, records.Held("host-c")),
               "another host that never received the copy still receives it");
  records.Clear();
  ok &= Expect(records.Held("host-b") == 0, "clearing forgets every device");
  const auto source =
      ReadSource("apps/desktop/src/gui/features/clipboard/clipboard_controller.cpp");
  const auto hold = FunctionBody(source, "void ClipboardController::HoldChange(");
  ok &= Expect(hold.find("DeviceRecordId()") != std::string::npos,
               "records are keyed by the device, not by the session");
  return ok;
}

// B nhận văn bản ở lần sao chép 42, rồi một tệp thay clipboard của B (43). Văn
// bản giống hệt sao chép lại trên A (44) là lần sao chép khác nên vẫn tới B.
bool AFileOfferDoesNotHideLaterText() {
  return Expect(RelayTextToViewer(44, 7, 42),
                "the same text copied again after a file offer reaches the host");
}

// Bấm điều khiển trên DeskHub wall chỉ gửi bù văn bản; tệp vừa lấy mẫu vẫn là
// mốc chưa gửi để cửa sổ stream nhận focus sau đó mời nhận nó.
bool WallControlLeavesFilesForAStream() {
  bool ok = true;
  ok &= Expect(KeepFilesUnsent(false, true, true),
               "files sampled by wall control stay unsent");
  ok &= Expect(!KeepFilesUnsent(false, true, false),
               "files sampled on stream focus are offered");
  ok &= Expect(KeepFilesUnsent(true, false, false), "a baseline stays unsent");
  ok &= Expect(!KeepFilesUnsent(false, false, true),
               "a new copy seen during wall control goes through the normal path");
  const auto app =
      ReadSource("apps/desktop/src/gui/application/gui_application.cpp");
  const auto gallery = app.find("CLIPBOARD_LOG(\"Gallery control gained\")");
  ok &= Expect(gallery != std::string::npos &&
                   app.find("LocalUpdate::WallControl", gallery) < app.find("\n  }", gallery),
               "wall control resamples as WallControl");
  const auto source =
      ReadSource("apps/desktop/src/gui/features/clipboard/clipboard_controller.cpp");
  const auto update = FunctionBody(source, "void ClipboardController::HandleLocalUpdate(");
  ok &= Expect(update.find("KeepFilesUnsent(") != std::string::npos,
               "the file sample honors wall control");
  return ok;
}

// Bản bị bỏ vì cửa sổ stream không có focus phải được ghi nhận cho phiên đó;
// thiếu bước này thì lần nhận focus sau ghi đè bản máy kia tự sao chép.
bool DroppedHostCopiesAreRecorded() {
  const auto source = ReadSource("apps/desktop/src/gui/runtime/peer_data_callbacks.cpp");
  if (!Expect(!source.empty(), "peer_data_callbacks.cpp must be readable")) return false;
  const auto start = source.find("not focused, dropped");
  if (!Expect(start != std::string::npos, "the dropped clipboard path must exist"))
    return false;
  const auto end = source.find("return;", start);
  return Expect(source.substr(start, end - start).find("NoteViewerCopy(") != std::string::npos,
                "a dropped host copy must be recorded for its session");
}

// Bản máy kia tự sao chép tới trễ (chờ lần lấy mẫu của nó rồi qua mạng). Chỉ lần
// sao chép máy này đã thấy từ trước khoảng trễ đó mới được ghi là máy kia không
// cần nhận; lần vừa làm trên máy này vẫn tới máy kia khi cửa sổ stream nhận focus.
bool LateHostCopiesDoNotHideANewerCopy() {
  using std::chrono::milliseconds;
  const LocalChangeLog::Clock::time_point start{std::chrono::seconds(100)};
  bool ok = true;
  {
    LocalChangeLog log;
    log.Observe(40, start);
    for (int tick = 1; tick <= 12; ++tick) log.Observe(40, start + milliseconds(250 * tick));
    ok &= Expect(log.HeldBefore(40, start + milliseconds(3000)) == 40,
                 "a host copy arriving long after the local copy supersedes it");
  }
  {
    LocalChangeLog log;
    log.Observe(40, start);
    for (int tick = 1; tick <= 8; ++tick) log.Observe(40, start + milliseconds(250 * tick));
    log.Observe(41, start + milliseconds(2250));
    ok &= Expect(log.HeldBefore(41, start + milliseconds(2400)) == 40,
                 "a local copy seen just before the host copy arrived still reaches it");
    ok &= Expect(log.HeldBefore(41, start + milliseconds(3500)) == 41,
                 "once the lag has passed the local copy is older than the host copy");
    ok &= Expect(log.HeldBefore(42, start + milliseconds(2400)) == 40,
                 "a local copy not sampled yet while sampling runs still reaches it");
  }
  {
    LocalChangeLog log;
    log.Observe(40, start);
    ok &= Expect(log.HeldBefore(41, start + milliseconds(5000)) == 41,
                 "a copy made while sampling was paused counts as older than the host copy");
    log.Observe(41, start + milliseconds(5000));
    ok &= Expect(log.HeldBefore(41, start + milliseconds(5100)) == 41,
                 "the first copy seen when sampling resumes may be old");
  }
  {
    LocalChangeLog log;
    ok &= Expect(log.HeldBefore(41, start) == 41, "nothing sampled yet keeps the host copy");
    ok &= Expect(log.HeldBefore(0, start) == 0, "platforms without a change count hold nothing");
  }
  const auto source =
      ReadSource("apps/desktop/src/gui/features/clipboard/clipboard_controller.cpp");
  if (!Expect(!source.empty(), "clipboard_controller.cpp must be readable")) return false;
  ok &= Expect(FunctionBody(source, "void ClipboardController::NoteViewerCopy(")
                       .find("local_changes_.HeldBefore(") != std::string::npos,
               "a dropped host copy is placed against the local copies seen before it");
  ok &= Expect(FunctionBody(source, "void ClipboardController::HandleLocalUpdate(")
                       .find("local_changes_.Observe(change, now)") != std::string::npos,
               "every clipboard sample records the local copy it saw");
  return ok;
}

// Lần gửi lỗi tới phiên không có bản hoãn (điều khiển trên DeskHub wall) phải
// được thử lại ở các lần kiểm tra sau, vì clipboard không đổi nên không tự gửi.
bool FailedSendsWithoutADeferredCopyAreRetried() {
  const auto source =
      ReadSource("apps/desktop/src/gui/features/clipboard/clipboard_controller.cpp");
  if (!Expect(!source.empty(), "clipboard_controller.cpp must be readable")) return false;
  const auto update = FunctionBody(source, "void ClipboardController::HandleLocalUpdate(");
  const auto peers = FunctionBody(source, "int ClipboardController::SendToPeers(");
  bool ok = true;
  ok &= Expect(update.find("if (relay_pending_) RelayTextToViewers(change, true)") !=
                   std::string::npos,
               "an unchanged clipboard retries a pending relay");
  ok &= Expect(peers.find("relay_pending_ = true") != std::string::npos,
               "a failed send without a deferred copy arms the relay retry");
  return ok;
}

// Chống gửi ngược phụ thuộc vào việc ghi nhận máy nguồn khi áp dụng văn bản nó
// gửi sang; thiếu bước này thì cửa sổ stream của máy nguồn nhận lại văn bản.
bool AppliedTextIsRecordedForItsSource() {
  const auto source =
      ReadSource("apps/desktop/src/gui/features/clipboard/clipboard_controller.cpp");
  if (!Expect(!source.empty(), "clipboard_controller.cpp must be readable")) return false;
  const auto start = source.find("void ClipboardController::ApplyPendingWrite(");
  if (!Expect(start != std::string::npos, "ApplyPendingWrite must be defined there"))
    return false;
  const auto end = source.find("\n}", start);
  const auto body = source.substr(start, end == std::string::npos ? std::string::npos
                                                                  : end - start);
  return Expect(body.find("HoldChange(*source,") != std::string::npos,
                "text applied from a viewer session must be recorded for that session");
}

bool DeferredSendRetriesAreBounded() {
  bool ok = true;
  ok &= Expect(RetryDeferredSend(1), "the first failure is retried");
  ok &= Expect(RetryDeferredSend(kMaxDeferredSendAttempts - 1),
               "failures under the limit are retried");
  ok &= Expect(!RetryDeferredSend(kMaxDeferredSendAttempts),
               "the deferred copy is dropped at the limit");
  return ok;
}

}  // namespace

int main() {
  bool ok = true;
  ok &= FocusSendsACopyMadeWithoutRecipients();
  ok &= OtherSamplesKeepTheBaseline();
  ok &= ReconnectBaselineIsSentOnFocus();
  ok &= ReenabledControlDoesNotReplayASyncedCopy();
  ok &= PlatformsWithoutChangeCountKeepTheBaseline();
  ok &= DeferredSendRetriesAreBounded();
  ok &= FileOffersDoNotCountAsDelivered();
  ok &= TextFromOneHostReachesAnother();
  ok &= AHostReceivesEachCopyOnce();
  ok &= ContentFromBeforeStartupIsNotRelayed();
  ok &= AppliedTextIsRecordedForItsSource();
  ok &= AHostsOwnNewerCopyIsKept();
  ok &= DroppedHostCopiesAreRecorded();
  ok &= FailedSendsWithoutADeferredCopyAreRetried();
  ok &= CopiedPasswordsAreNeverRelayed();
  ok &= ReconnectingKeepsWhatAHostHolds();
  ok &= AFileOfferDoesNotHideLaterText();
  ok &= WallControlLeavesFilesForAStream();
  ok &= LateHostCopiesDoNotHideANewerCopy();
  if (ok) std::cout << "clipboard_sync_policy_test passed\n";
  return ok ? 0 : 1;
}
