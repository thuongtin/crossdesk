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
using crossdesk::kMaxDeferredSendAttempts;
using crossdesk::RelayTextToViewer;
using crossdesk::ResyncOnStreamFocus;
using crossdesk::RetryDeferredSend;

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
// mốc chung của lần ghi đó. Khi cửa sổ stream của B nhận focus, B chưa giữ văn
// bản này nên phải nhận nó; A là máy nguồn nên không nhận lại.
bool TextFromOneHostReachesAnother() {
  const auto text = ClipboardTextHash("copied on host A");
  const std::optional<size_t> host_a = text;
  const std::optional<size_t> host_b;
  bool ok = true;
  ok &= Expect(RelayTextToViewer(42, 7, 0, host_b, text),
               "text copied on host A is sent to host B when B gains focus");
  ok &= Expect(!RelayTextToViewer(42, 7, 0, host_a, text),
               "text is not echoed back to the host it came from");
  return ok;
}

// B đã nhận văn bản cũ; một văn bản mới (từ A hoặc sao chép trên máy điều khiển)
// vẫn phải tới B. Văn bản B đã nhận thì không gửi lại, để không ghi đè thứ người
// dùng bên đó sao chép sau đó.
bool AHostReceivesOnlyTextItDoesNotHold() {
  const std::optional<size_t> host_b = ClipboardTextHash("older text");
  bool ok = true;
  ok &= Expect(RelayTextToViewer(43, 7, 0, host_b, ClipboardTextHash("newer text")),
               "a host that holds older text receives the new text");
  ok &= Expect(!RelayTextToViewer(43, 7, 0, host_b, ClipboardTextHash("older text")),
               "a host that already holds the text does not receive it again");
  return ok;
}

// Nội dung có từ trước lúc khởi động không bao giờ được gửi tiếp, và nền tảng
// không có số đếm thay đổi (Linux) không phân biệt được nội dung đó.
bool ContentFromBeforeStartupIsNotRelayed() {
  const auto text = ClipboardTextHash("copied before CrossDesk started");
  bool ok = true;
  ok &= Expect(!RelayTextToViewer(7, 7, 0, std::nullopt, text),
               "clipboard content from before startup is not relayed");
  ok &= Expect(!RelayTextToViewer(0, 0, 0, std::nullopt, text),
               "a platform without a change count does not relay");
  return ok;
}

// B tự sao chép (bị bỏ vì cửa sổ stream của B không có focus) khi clipboard của
// máy điều khiển ở số đếm 42. Lúc B nhận focus, bản của B mới hơn nên không bị
// ghi đè, kể cả khi văn bản B nhận trước đó đã cũ. Một bản sao chép mới hơn trên
// máy điều khiển (43) thì tới B, kể cả khi đó là văn bản B từng nhận.
bool AHostsOwnNewerCopyIsKept() {
  const auto text = ClipboardTextHash("text the controller holds");
  const std::optional<size_t> host_b = ClipboardTextHash("text sent to B earlier");
  bool ok = true;
  ok &= Expect(!RelayTextToViewer(42, 7, 42, host_b, text),
               "a copy the host made after the controller's current text is kept");
  ok &= Expect(!RelayTextToViewer(42, 7, 42, std::nullopt, text),
               "a host that never received text still keeps its own newer copy");
  ok &= Expect(RelayTextToViewer(43, 7, 42, text, text),
               "a newer copy on the controller reaches the host even if it held that text");
  ok &= Expect(!RelayTextToViewer(7, 7, 6, std::nullopt, text),
               "content from before startup is still not relayed");
  return ok;
}

std::string FunctionBody(const std::string& source, const char* signature) {
  const auto start = source.find(signature);
  if (start == std::string::npos) return {};
  const auto end = source.find("\n}", start);
  return source.substr(start, end == std::string::npos ? std::string::npos : end - start);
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
  return Expect(body.find("HoldText(*source,") != std::string::npos,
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
  ok &= AHostReceivesOnlyTextItDoesNotHold();
  ok &= ContentFromBeforeStartupIsNotRelayed();
  ok &= AppliedTextIsRecordedForItsSource();
  ok &= AHostsOwnNewerCopyIsKept();
  ok &= DroppedHostCopiesAreRecorded();
  ok &= FailedSendsWithoutADeferredCopyAreRetried();
  if (ok) std::cout << "clipboard_sync_policy_test passed\n";
  return ok ? 0 : 1;
}
