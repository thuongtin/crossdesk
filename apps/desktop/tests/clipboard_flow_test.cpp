// Kiểm tra ở mức mã nguồn luồng clipboard của upstream v1.7.10 thay cho chính sách
// clipboard riêng mà fork từng có (issue 599 đến 601 mà fork báo lên kunkundi/crossdesk):
// - mật khẩu truy cập vừa sao chép chỉ nằm ở máy này, không gửi sang máy khác;
// - bản sao chuyển tiếp được đánh dấu theo thiết bị (device_preference_key_), không
//   theo phiên, và không gửi ngược về chính thiết bị nguồn (vòng lặp echo);
// - bản sao lúc chưa có người nhận được giữ lại để gửi khi có người nhận;
// - lấy lại focus cửa sổ stream hay quyền điều khiển trên DeskHub phải đồng bộ lại;
// - bản máy đang xem tự sao chép lúc stream không focus được ghi nhận (viewer_copies.h)
//   để bản cũ hơn đang chờ của máy này không ghi đè lên nó khi lấy lại focus hay khi dán.
// - host tắt đồng bộ clipboard thì không quảng bá xác nhận ghi, và gửi lại HostInfo khi
//   cài đặt đổi, để máy điều khiển không chặn mãi phím dán vì biên nhận bị từ chối.
// Test chỉ đọc mã nguồn nên không cần SDL hay MiniRTC để biên dịch.
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

namespace {

bool Expect(bool condition, const std::string& message) {
  if (condition) return true;
  std::cerr << message << '\n';
  return false;
}

std::string ReadSource(const char* relative) {
  // Đi ngược từ thư mục chạy test lên gốc repo để đọc mã nguồn thật.
  for (auto dir = std::filesystem::current_path(); !dir.empty(); dir = dir.parent_path()) {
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

// Bỏ mọi khoảng trắng để so đoạn mã mà không phụ thuộc cách xuống dòng.
std::string Squash(const std::string& text) {
  std::string out;
  for (const char c : text) {
    if (c != ' ' && c != '\n' && c != '\r' && c != '\t') out += c;
  }
  return out;
}

// Thân hàm bắt đầu từ chữ ký tới dòng "}" đầu tiên ở cột 0.
std::string FunctionBody(const std::string& source, const std::string& signature) {
  const auto start = source.find(signature);
  if (start == std::string::npos) return {};
  const auto end = source.find("\n}\n", start);
  return Squash(source.substr(start, end == std::string::npos ? std::string::npos : end - start));
}

bool Contains(const std::string& text, const std::string& needle) {
  return text.find(needle) != std::string::npos;
}

}  // namespace

int main() {
  bool ok = true;
  const std::string controller =
      ReadSource("apps/desktop/src/gui/features/clipboard/clipboard_controller.cpp");
  const std::string application = ReadSource("apps/desktop/src/gui/application/gui_application.cpp");
  const std::string peer_events = ReadSource("apps/desktop/src/gui/runtime/peer_event_handler.cpp");
  ok &= Expect(!controller.empty(), "clipboard_controller.cpp must be readable from the repo");
  ok &= Expect(!application.empty(), "gui_application.cpp must be readable from the repo");
  ok &= Expect(!peer_events.empty(), "peer_event_handler.cpp must be readable from the repo");
  if (!ok) return 1;

  {
    // Mật khẩu sao chép từ màn hình chính đi qua SetLocalTextWithoutSync, và hàm đó ghi
    // nhận lần ghi trước khi SDL báo thay đổi, để lần thăm dò sau không coi đó là bản sao
    // mới cần gửi.
    const auto squashed = Squash(application);
    const auto copy = squashed.find("main->on_copy_password(");
    ok &= Expect(copy != std::string::npos, "on_copy_password handler not found");
    if (copy != std::string::npos) {
      const auto end = squashed.find("});", copy);
      ok &= Expect(Contains(squashed.substr(copy, end - copy), "clipboard_.SetLocalTextWithoutSync("),
                   "copying the access password must use SetLocalTextWithoutSync");
    }
    const auto without_sync =
        FunctionBody(controller, "bool ClipboardController::SetLocalTextWithoutSync(");
    ok &= Expect(Contains(without_sync, "RecordLocalText(std::move(text),sequence);returntrue;"),
                 "SetLocalTextWithoutSync must record the write it made");
    const auto record = FunctionBody(controller, "void ClipboardController::RecordLocalText(");
    ok &= Expect(Contains(record, "sampled_change_=sequence;"),
                 "RecordLocalText must mark the OS sequence of its own write as seen");
    ok &= Expect(Contains(record, "pending_text_devices_.clear();"),
                 "RecordLocalText must drop relays queued for an older value");
  }

  {
    // Người nhận được chọn theo thiết bị và không gồm thiết bị nguồn.
    const auto devices = FunctionBody(controller, "ClipboardController::TextViewerDevices(");
    ok &= Expect(Contains(devices, "constauto&device=session->device_preference_key_;"),
                 "relay targets must be keyed by device_preference_key_, not by session");
    ok &= Expect(Contains(devices, "device!=source_device"),
                 "a relayed copy must not be sent back to the device it came from");
    const auto apply = FunctionBody(controller, "void ClipboardController::ApplyPendingWrite(");
    ok &= Expect(Contains(apply, "pending_text_devices_=TextViewerDevices(source->device_preference_key_);"),
                 "a write from a viewer must be relayed to every other viewer device");
  }

  {
    // Không có người nhận thì giữ bản sao lại (paused_text_) thay vì bỏ qua.
    const auto update = FunctionBody(controller, "void ClipboardController::HandleLocalUpdate(");
    const auto paused = update.find("if(!HasLocalRecipient()){");
    ok &= Expect(paused != std::string::npos, "HandleLocalUpdate must check for a recipient first");
    if (paused != std::string::npos) {
      const auto keep = update.find("paused_text_.change=sampled_change_;", paused);
      const auto reset = update.find("sampled_change_.reset();", paused);
      ok &= Expect(keep != std::string::npos && reset != std::string::npos && keep < reset,
                   "a copy made with no recipient must be kept in paused_text_");
    }
  }

  {
    // Lấy lại focus hay quyền điều khiển phải gọi RestoreClipboardFocus, và hàm đó phải
    // đánh dấu focus rồi thăm dò lại clipboard.
    const auto restore = FunctionBody(application, "void GuiApplication::RestoreClipboardFocus(");
    ok &= Expect(Contains(restore, "session.clipboard_focused_=true;") &&
                     Contains(restore, "clipboard_.HandleLocalUpdate();"),
                 "RestoreClipboardFocus must mark focus and resync the clipboard");
    const auto squashed = Squash(application);
    ok &= Expect(Contains(squashed, "if(focus_on_stream_window_&&owns_input){RestoreClipboardFocus(*props);return;}"),
                 "refocusing the stream window that owns input must restore clipboard focus");
    ok &= Expect(Contains(squashed, "RestoreClipboardFocus(*controlled);"),
                 "the DeskHub control source must restore clipboard focus every tick");
  }

  {
    // Máy đang xem tự sao chép lúc stream không focus: upstream bỏ gói đó, fork ghi lại
    // số đếm clipboard của máy này rồi áp ở luồng giao diện trước khi gửi hay dán.
    const auto receive = FunctionBody(controller, "void ClipboardController::ReceiveNativeText(");
    const auto unfocused = receive.find("if(data&&viewer&&!viewer->CanSyncClipboard()){");
    ok &= Expect(unfocused != std::string::npos,
                 "ReceiveNativeText must handle text from an unfocused viewer on its own");
    if (unfocused != std::string::npos) {
      const auto note = receive.find(
          "viewer_copies_.Note(viewer->device_preference_key_,ClipboardChangeCount());", unfocused);
      const auto done = receive.find("return;}", unfocused);
      ok &= Expect(note != std::string::npos && done != std::string::npos && note < done,
                   "a copy made on an unfocused viewer must be noted before it is dropped");
    }
    const auto apply = FunctionBody(controller, "void ClipboardController::ApplyViewerCopies(");
    ok &= Expect(Contains(apply, "viewer_copies::Apply(copies,sampled_change_?sampled_change_:paused_text_.change,"
                                 "pending_text_devices_,excluded_text_changes_);"),
                 "ApplyViewerCopies must compare against the sampled or paused local change");
    const auto update = FunctionBody(controller, "void ClipboardController::HandleLocalUpdate(");
    const auto applied = update.find("ApplyViewerCopies();");
    const auto recipient = update.find("if(!HasLocalRecipient()){");
    ok &= Expect(applied != std::string::npos && recipient != std::string::npos && applied < recipient,
                 "HandleLocalUpdate must apply viewer copies before it sends or pauses");
    const auto external = update.find("excluded_text_changes_.clear();paused_text_.external_copy=true;");
    ok &= Expect(external == std::string::npos || applied < external,
                 "a real Linux copy must still clear the exclusions just applied");
    const auto paste = FunctionBody(controller, "ClipboardController::PreparePaste(");
    const auto paste_apply = paste.find("ApplyViewerCopies();");
    const auto paste_wait = paste.find("if(pending_text_devices_.contains(");
    ok &= Expect(paste_apply != std::string::npos && paste_wait != std::string::npos && paste_apply < paste_wait,
                 "PreparePaste must apply viewer copies before waiting for queued text");
    const auto reset = FunctionBody(controller, "void ClipboardController::ResetLocalSamples(");
    ok &= Expect(Contains(reset, "viewer_copies_.Take();"),
                 "turning sync off and on must forget viewer copies noted before");
  }

  {
    // Host tắt đồng bộ clipboard từ chối mọi lần ghi; nếu vẫn quảng bá xác nhận ghi thì
    // máy điều khiển giữ biên nhận bị từ chối và nuốt mọi phím dán (Devin, PR 33).
    const auto host_info = FunctionBody(peer_events, "nlohmann::json GuiRuntime::BuildHostInformation(");
    ok &= Expect(Contains(host_info,
                          "action.i.supports_clipboard_write_ack=UserSessionFeaturesAvailable()&&clipboard_.SyncEnabled();"),
                 "a host with clipboard sync off must not advertise clipboard write acknowledgments");
    const auto save = FunctionBody(application, "bool GuiApplication::SaveClipboardSyncSetting(");
    const auto toggled = save.find("clipboard_.SetSyncEnabled(enabled);");
    const auto announced = save.find("if(IsAuthorizedController(id))AnnounceHostCapabilities(id);");
    ok &= Expect(toggled != std::string::npos && announced != std::string::npos && toggled < announced,
                 "changing clipboard sync must resend HostInfo to connected controllers");
  }

  if (!ok) return 1;
  std::cout << "clipboard_flow_test passed\n";
  return 0;
}
