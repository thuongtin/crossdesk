// Kiểm tra ở mức mã nguồn luồng clipboard của upstream v1.7.10 thay cho chính sách
// clipboard riêng mà fork từng có (issue 599 đến 601 mà fork báo lên kunkundi/crossdesk):
// - mật khẩu truy cập vừa sao chép chỉ nằm ở máy này, không gửi sang máy khác;
// - bản sao chuyển tiếp được đánh dấu theo thiết bị (device_preference_key_), không
//   theo phiên, và không gửi ngược về chính thiết bị nguồn (vòng lặp echo);
// - bản sao lúc chưa có người nhận được giữ lại để gửi khi có người nhận;
// - lấy lại focus cửa sổ stream hay quyền điều khiển trên DeskHub phải đồng bộ lại;
// - bản máy đang xem tự sao chép lúc stream không focus được ghi nhận (remote_copy_notices_)
//   để bản cũ hơn đang chờ của máy này không ghi đè lên nó khi lấy lại focus hay khi dán.
// - host tắt đồng bộ clipboard thì không quảng bá xác nhận ghi, và gửi lại HostInfo khi
//   cài đặt đổi, để máy điều khiển không chặn mãi phím dán vì biên nhận bị từ chối.
// - clipboard giàu định dạng (HTML, ảnh) đi qua đúng các hàm thuần mà
//   rich_clipboard_property_test mô phỏng, và chỉ quảng bá ở nơi clipboard tệp chạy được.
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

// Gốc repo: thư mục tổ tiên đầu tiên có xmake.lua và apps/desktop/src.
std::filesystem::path RepoRoot() {
  for (auto dir = std::filesystem::current_path(); !dir.empty(); dir = dir.parent_path()) {
    if (std::filesystem::exists(dir / "xmake.lua") && std::filesystem::exists(dir / "apps/desktop/src"))
      return dir;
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
    // Máy đang xem tự sao chép lúc stream không focus: upstream v1.7.11 (sửa issue 938 mà
    // fork báo) ghi số đếm clipboard của máy này vào remote_copy_notices_ rồi áp ở luồng giao
    // diện trước khi gửi hay dán. Fork chỉ thêm đường clipboard giàu định dạng vào cùng cơ chế.
    const auto receive = FunctionBody(controller, "void ClipboardController::ReceiveNativeText(");
    ok &= Expect(Contains(receive, "if(notice||!viewer->clipboard_focused_){"),
                 "ReceiveNativeText must handle text from an unfocused viewer on its own");
    ok &= Expect(Contains(receive, "remote_copy_notices_[device]={LocalChangeCount(),viewer,notice};return;"),
                 "a copy made on an unfocused viewer must be noted before it is dropped");
    const auto update = FunctionBody(controller, "void ClipboardController::HandleLocalUpdate(");
    const auto applied = update.find("ApplyRemoteCopyNotices();");
    const auto recipient = update.find("if(!HasLocalRecipient()){");
    ok &= Expect(applied != std::string::npos && recipient != std::string::npos && applied < recipient,
                 "HandleLocalUpdate must apply viewer copies before it sends or pauses");
    const auto external = update.find("excluded_text_changes_.clear();paused_text_.external_copy=true;");
    ok &= Expect(external == std::string::npos || applied < external,
                 "a real Linux copy must still clear the exclusions just applied");
    const auto paste = FunctionBody(controller, "ClipboardController::PreparePaste(");
    ok &= Expect(Contains(paste, "if(sample_local){HandleLocalUpdate(PendingLocalUpdate());") &&
                     Contains(paste, "}else{ApplyRemoteCopyNotices();}"),
                 "PreparePaste must apply viewer copies before waiting for queued text");
    const auto disable = FunctionBody(controller, "void ClipboardController::SetSyncEnabled(");
    ok &= Expect(Contains(disable, "remote_copy_notices_.clear();"),
                 "turning sync off and on must forget viewer copies noted before");
    const auto rich = ReadSource("apps/desktop/src/gui/features/clipboard/clipboard_rich_controller.cpp");
    ok &= Expect(Contains(Squash(rich),
                          "owner.remote_copy_notices_[device]={owner.LocalChangeCount(),viewer,0};"),
                 "a rich copy made on an unfocused viewer must be noted like text");
  }

  {
    // Host tắt đồng bộ clipboard từ chối mọi lần ghi; nếu vẫn quảng bá xác nhận ghi thì
    // máy điều khiển giữ biên nhận bị từ chối và nuốt mọi phím dán (Devin, PR 33).
    const auto host_info = FunctionBody(peer_events, "nlohmann::json GuiRuntime::BuildHostInformation(");
    const auto announce = FunctionBody(peer_events, "void GuiRuntime::SendHostInformation(");
    ok &= Expect(Contains(host_info, "action.i.supports_clipboard_write_ack=SupportsClipboardWriteAck();") &&
                     Contains(announce, "[\"supports_clipboard_write_ack\"]=SupportsClipboardWriteAck();"),
                 "HostInfo must take clipboard write acknowledgments from SupportsClipboardWriteAck");
    const auto write_ack = FunctionBody(peer_events, "bool GuiRuntime::SupportsClipboardWriteAck(");
    ok &= Expect(Contains(write_ack, "returnUserSessionFeaturesAvailable()&&clipboard_.SyncEnabled();"),
                 "a host with clipboard sync off must not advertise clipboard write acknowledgments");
    const auto save = FunctionBody(application, "bool GuiApplication::SaveClipboardSyncSetting(");
    const auto toggled = save.find("clipboard_.SetSyncEnabled(enabled);");
    const auto announced = save.find("RefreshHostCapabilities();");
    ok &= Expect(toggled != std::string::npos && announced != std::string::npos && toggled < announced,
                 "changing clipboard sync must resend HostInfo to connected controllers");
  }

  {
    // Clipboard giàu định dạng (HTML, ảnh): các hàm thuần đã được rich_clipboard_property_test
    // mô phỏng; ở đây chỉ giữ cho mã thật còn gọi đúng các hàm đó, đúng chỗ, đúng thứ tự.
    const auto rich = ReadSource("apps/desktop/src/gui/features/clipboard/clipboard_rich_controller.cpp");
    const auto files = ReadSource("apps/desktop/src/gui/features/clipboard/clipboard_files_controller.cpp");
    const auto peer_data = ReadSource("apps/desktop/src/gui/runtime/peer_data_callbacks.cpp");
    const auto windows = ReadSource("apps/desktop/src/platform/windows/rich_clipboard.cpp");
    ok &= Expect(!rich.empty() && !files.empty() && !peer_data.empty() && !windows.empty(),
                 "rich clipboard sources must be readable from the repo");
    const auto receive_files = FunctionBody(files, "void ClipboardController::ReceiveFiles(");
    const auto dispatch = receive_files.find("if(ReceiveRich(data,size,remote,source))return;");
    ok &= Expect(dispatch != std::string::npos && receive_files.rfind(';', dispatch) == std::string::npos,
                 "ReceiveFiles must hand rich packets to ReceiveRich before anything else");
    const auto update = FunctionBody(controller, "void ClipboardController::HandleLocalUpdate(");
    ok &= Expect(Contains(update, "if(!SampleRich(update,change,baseline,text,&rich_content,&same_rich))return;"),
                 "HandleLocalUpdate must sample rich content with the text");
    ok &= Expect(Contains(update, "if(text==last_text_&&same_rich&&!repeated_copy"),
                 "a copy that only changes the HTML or the image must still be sent");
    ok &= Expect(Contains(update, "if(text.empty()&&!rich_content){"),
                 "an image-only copy must not be treated as an empty clipboard");
    const auto paste = FunctionBody(controller, "ClipboardController::PreparePaste(");
    ok &= Expect(Contains(paste, "(!last_text_.empty()||LastCopyHasRichContent())"),
                 "pasting an image-only copy must wait for its write receipt");
    ok &= Expect(Contains(Squash(controller), "if(constautorich=SendRich(remote_id,text,nullptr))return*rich;"
                                              "if(text.empty())return0;") &&
                     Contains(Squash(controller), "if(constautorich=SendRich(viewer.remote_id_,text,&viewer))"
                                                  "return*rich==0?SendResult::Sent:SendResult::Failed;"
                                                  "if(text.empty())returnSendResult::Sent;"),
                 "both send paths must try the rich route before the legacy text path");
    const auto send = FunctionBody(rich, "std::optional<int> ClipboardController::SendRich(");
    ok &= Expect(Contains(send, "constautosnapshot=last_rich_&&text==last_text_?last_rich_:nullptr;") &&
                     Contains(send, "if(rc::RouteFor(!text.empty(),snapshot?snapshot->formats:0,peer->formats)"),
                 "SendRich must route with RouteFor and never pair the text with another copy's snapshot");
    const auto rich_send = FunctionBody(
        rich, "ClipboardController::RichState::SendStatus ClipboardController::RichState::Send(");
    ok &= Expect(Contains(send, "if(viewer)job.target.input_generation=viewer->input_generation_.load();") &&
                     Contains(rich_send, "if(!control&&(viewer->view_only_||!viewer->clipboard_sync_enabled_||"
                                         "viewer->input_generation_.load()!=target.input_generation))"
                                         "returnSendStatus::kClosed;"),
                 "a rich send must stop when the device's sync is turned off and on again");
    const auto sample = FunctionBody(rich, "bool ClipboardController::SampleRich(");
    ok &= Expect(Contains(sample, "rc::ShouldSampleRich(change,baseline,update==LocalUpdate::ExternalChange,"
                                  "text!=last_text_)"),
                 "SampleRich must use ShouldSampleRich with the text change");
    const auto read = sample.find("autocontent=local_clipboard::ReadRich();");
    const auto same_copy = sample.find("if(!rc::SameCopy(change,LocalChangeCount(),text,text_after)){");
    ok &= Expect(read != std::string::npos && same_copy != std::string::npos && read < same_copy &&
                     Contains(sample, "constautotext_after=change?std::optional<std::string>{}:CurrentText();") &&
                     Contains(sample.substr(same_copy), "returnfalse;}"),
                 "SampleRich must drop a sample when another copy lands between the text and rich reads");
    const auto apply = FunctionBody(rich, "void ClipboardController::ApplyRichWrite(");
    const auto sampled = apply.find("HandleLocalUpdate();");
    const auto newer = apply.find("if(rc::LocalCopyIsNewer(rich->start_marker,current,last_remote_marker_)){");
    ok &= Expect(sampled != std::string::npos && newer != std::string::npos && sampled < newer &&
                     Contains(apply, "constautochange=LocalChangeCount();"
                                     "constautocurrent=RichChangeMarker(change);"),
                 "ApplyRichWrite must sample local copies, then refuse to overwrite a newer one");
    ok &= Expect(Contains(apply, "if(!write->local.change)write->local.change=change;"
                                 "constautoresult=WriteToClipboard(rich->prepared,write->local.change,&sequence);"),
                 "the first Windows rich write must be conditional on the sequence just checked");
    ok &= Expect(Contains(apply, "last_remote_marker_=RichChangeMarker(sequence);"),
                 "ApplyRichWrite must remember the marker of its own write");
    const auto install = FunctionBody(rich, "void ClipboardController::RichState::Install(");
    ok &= Expect(Contains(install, "rc::MakeBundle(std::move(job.text),std::move(html),std::move(png));"),
                 "Install must build the bundle with MakeBundle");
    const auto receive = FunctionBody(rich, "void ClipboardController::RichState::Receive(");
    ok &= Expect(Contains(receive, "first?owner.RichChangeMarker(owner.LocalChangeCount()):0;"),
                 "a transfer must record the local change marker on its first chunk");
    // The SDL watch on native Wayland skips this process's own writes (Copy Password, remote
    // writes), so the rich marker there must also carry the changes the watch misses (PR 58 Devin).
    const auto marker = FunctionBody(controller, "uint64_t ClipboardController::RichChangeMarker(");
    ok &= Expect(Contains(marker, "if(!local_clipboard::ChangeCount())returnrich_clipboard::WatchedChangeMarker("
                                  "sdl_clipboard_changes_.load(),unwatched_changes_.load());") &&
                     Contains(marker, "returnrich_clipboard::ChangeMarker(change,clipboard_revision_.load());"),
                 "RichChangeMarker must carry the SDL watch counter and the unwatched changes on native Wayland");
    // The revision a sample adds for a copy the watch already counted must not move that marker
    // again, or a transfer whose first chunk arrived between the copy and its sample is dropped
    // (PR 58 Devin). Every return of HandleLocalUpdate settles it through CountUnwatched.
    const auto guard = update.find("}count_unwatched{*this,clipboard_revision_.load(),"
                                   "sampled_change_?sampled_change_:paused_text_.change};");
    const std::string sync_check = "if(!sync_generation_.load())return;";
    const auto first_return = update.find("return;");
    ok &= Expect(first_return != std::string::npos && update.find(sync_check) + sync_check.size() ==
                                                          first_return + 7 &&
                     guard != std::string::npos && update.find("return;", first_return + 1) > guard &&
                     Contains(update, "~CountUnwatched(){self.CountUnwatchedSample(revision,previous);}"),
                 "HandleLocalUpdate must count unwatched changes on every return after the sync check");
    const auto count = FunctionBody(controller, "void ClipboardController::CountUnwatchedSample(");
    ok &= Expect(Contains(count, "if(clipboard_revision_.load()==revision)return;") &&
                     Contains(count, "if(sdl_clipboard_changes_.load()&&previous&&sampled_change_&&"
                                     "*sampled_change_!=*previous)return;#endif++unwatched_changes_;"),
                 "a sample may skip the unwatched count only when the SDL watch advanced since the previous one");
    // A revision bump outside HandleLocalUpdate (this process's own write, a file offer, a sync
    // toggle) is a change the SDL watch never sees, so it must advance unwatched_changes_ too.
    const auto update_start = controller.find("void ClipboardController::HandleLocalUpdate(");
    const auto update_end = controller.find("\n}\n", update_start);
    size_t bumps = 0, unpaired = 0;
    for (const auto* source : {&controller, &rich, &files}) {
      for (auto at = source->find("++clipboard_revision_;"); at != std::string::npos;
           at = source->find("++clipboard_revision_;", at + 1)) {
        if (source == &controller && at > update_start && at < update_end) continue;
        ++bumps;
        if (Squash(source->substr(at, 80)).rfind("++clipboard_revision_;++unwatched_changes_;", 0) != 0)
          ++unpaired;
      }
    }
    ok &= Expect(update_end != std::string::npos && bumps >= 3 && unpaired == 0,
                 "every revision bump outside HandleLocalUpdate must also advance unwatched_changes_");
    // Buttons that copy in CrossDesk (device ID, diagnostics, LAN or pairing details) write through
    // CopyText, which counts the write the SDL watch skips on native Wayland. A sample may credit
    // a direct write to an earlier watched copy it never saw, and a transfer then overwrites the
    // newer copy (PR 58 Devin).
    const auto copy_text = FunctionBody(controller, "bool ClipboardController::CopyText(");
    ok &= Expect(Contains(copy_text, "if(!local_clipboard::SetText(text))returnfalse;") &&
                     Contains(copy_text, "++unwatched_changes_;copied_text_counted_=true;returntrue;"),
                 "CopyText must count the copy it writes in unwatched_changes_ and mark it counted");
    ok &= Expect(Contains(count, "if(std::exchange(copied_text_counted_,false))return;"
                                 "#ifdefined(__linux__)&&!defined(__OHOS__)"),
                 "a sample must not count again a copy CopyText already counted");
    ok &= Expect(Contains(FunctionBody(controller, "void ClipboardController::ResetLocalSamples("),
                          "copied_text_counted_=false;"),
                 "ResetLocalSamples must forget a copy CopyText counted");
    size_t copy_buttons = 0;
    for (auto at = application.find("clipboard_.CopyText("); at != std::string::npos;
         at = application.find("clipboard_.CopyText(", at + 1))
      ++copy_buttons;
    ok &= Expect(copy_buttons >= 4, "the device ID, diagnostics, LAN and pairing copy buttons must use CopyText");
    // No code outside the clipboard layer may write the clipboard behind the controller's back.
    const auto root = RepoRoot();
    ok &= Expect(!root.empty(), "repo root with apps/desktop/src not found");
    size_t scanned = 0;
    if (!root.empty()) {
      for (const auto& entry : std::filesystem::recursive_directory_iterator(root / "apps/desktop/src")) {
        const auto extension = entry.path().extension().string();
        if (!entry.is_regular_file() || (extension != ".cpp" && extension != ".h" && extension != ".mm"))
          continue;
        ++scanned;
        const auto relative = std::filesystem::relative(entry.path(), root).generic_string();
        std::ifstream stream(entry.path(), std::ios::binary);
        std::ostringstream content;
        content << stream.rdbuf();
        const auto text = content.str();
        // ClipboardController itself, whose own writes go through RecordLocalText.
        const bool controller_file =
            relative == "apps/desktop/src/gui/features/clipboard/clipboard_controller.cpp" ||
            relative == "apps/desktop/src/gui/features/clipboard/clipboard_rich_controller.cpp";
        ok &= Expect(controller_file || (!Contains(text, "local_clipboard::SetText(") &&
                                         !Contains(text, "local_clipboard::TrySetText(")),
                     relative + " writes the clipboard directly; use ClipboardController::CopyText");
        ok &= Expect(relative == "apps/desktop/src/gui/features/clipboard/local_clipboard.h" ||
                         !Contains(text, "SDL_SetClipboardText("),
                     relative + " calls SDL_SetClipboardText; use ClipboardController::CopyText");
      }
    }
    ok &= Expect(scanned > 100, "the clipboard write scan must cover the desktop sources");
    ok &= Expect(!Contains(rich, "rc::ChangeMarker("),
                 "every rich transfer marker must come from RichChangeMarker");
    // Upstream v1.7.11 counts native Wayland copies with an SDL clipboard watch because the
    // native counter stays zero there; HandleLocalUpdate passes LocalChangeCount to SampleRich.
    // Mixing the two counters made SampleRich drop every local copy once the peer took rich
    // content, so the rich code must read the native counter only where it writes.
    ok &= Expect(Contains(apply, "if(written&&sdl_clipboard_changes_.load())sequence=LocalChangeCount();"),
                 "ApplyRichWrite must record its own write on the SDL watch counter on native Wayland");
    const auto write_text = FunctionBody(rich, "rc::WriteResult WriteToClipboard(");
    size_t native_reads = 0, outside_write = 0;
    for (auto at = rich.find("ChangeCount("); at != std::string::npos; at = rich.find("ChangeCount(", at + 1)) {
      if (at >= 5 && rich.compare(at - 5, 5, "Local") == 0) continue;
      ++native_reads;
      const auto line_start = rich.rfind('\n', at) + 1;
      if (!Contains(write_text, Squash(rich.substr(line_start, rich.find('\n', at) - line_start)))) ++outside_write;
    }
    ok &= Expect(native_reads == 1 && outside_write == 0 && !Contains(rich, "uint64_t ChangeCount()"),
                 "rich clipboard code must compare copies with LocalChangeCount, not the native counter");
    ok &= Expect(Contains(receive, "if(!first&&slot.generation!=generation){"
                                   "stale=slot.assembler.Cancel(chunk_id,&stale_request);}") &&
                     Contains(receive, "if(event.started){slot.generation=generation;") &&
                     Contains(receive, "incoming.push_back({target,start_generation,"),
                 "a transfer started before a sync toggle must be cancelled, not applied after it");
    ok &= Expect(Contains(receive, "acks[remote]=Ack{id,received};") &&
                     Contains(receive, "results[remote]=result;"),
                 "acks and results must keep only the latest per peer");
    const auto read_local = FunctionBody(windows, "std::optional<LocalContent> ReadLocal(");
    ok &= Expect(Contains(read_local, "content.html=NormalizeHtml(SelectionHtml(DecodeCfHtml(html)));"),
                 "Windows must send the selected HTML, not the whole CF_HTML document");
    const auto write = FunctionBody(windows, "WriteResult Write(");
    const auto allocated = write.find("if(!ok||blocks.empty())returnWriteResult::kFailed;");
    const auto opened = write.find("if(!OpenClipboard(owner))");
    ok &= Expect(allocated != std::string::npos && opened != std::string::npos && allocated < opened &&
                     !Contains(windows, "SetGlobal("),
                 "Windows must allocate every format before it empties the clipboard");
    const auto host_info = FunctionBody(peer_events, "nlohmann::json GuiRuntime::BuildHostInformation(");
    ok &= Expect(Contains(host_info, "action.i.rich_clipboard_formats=action.i.supports_file_clipboard&&"
                                     "!unattended_host_?rich_clipboard::kKnownFormats:0;"),
                 "HostInfo must advertise rich formats only where the file clipboard works");
    ok &= Expect(Contains(Squash(peer_data), "runtime->clipboard_.SetRichSupport(remote_id,handler,"
                                             "remote_action.i.rich_clipboard_formats);"),
                 "HostInfo from a peer must update its rich clipboard formats");
  }

  if (!ok) return 1;
  std::cout << "clipboard_flow_test passed\n";
  return 0;
}
