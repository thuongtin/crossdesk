// Kiểm mã nguồn cho phần nối lại phiên chạy trên luồng UI và luồng mạng: phần này gọi MiniRTC
// và Thumbnail nên không dựng được trong test độc lập, ta đọc mã thật và kiểm thứ tự các bước.
// Test chạy với thư mục làm việc là cây đang kiểm (run_checks.py), nên đi ngược lên gốc repo.

#ifndef CROSSDESK_TESTS_SESSION_RESUME_SOURCE_CHECKS_H_
#define CROSSDESK_TESTS_SESSION_RESUME_SOURCE_CHECKS_H_

#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

namespace session_resume_sources {

inline bool Check(bool condition, const std::string& message) {
  if (!condition) std::cerr << "FAIL: " << message << '\n';
  return condition;
}

inline std::string ReadSource(const char* relative) {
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
inline std::string Squash(const std::string& text) {
  std::string out;
  for (const char c : text)
    if (c != ' ' && c != '\n' && c != '\r' && c != '\t') out += c;
  return out;
}

// Thân hàm bắt đầu từ chữ ký tới dòng "}" đầu tiên ở cột 0, đã bỏ khoảng trắng.
inline std::string Body(const std::string& source, const std::string& signature) {
  const auto start = source.find(signature);
  if (start == std::string::npos) return {};
  const auto end = source.find("\n}\n", start);
  return Squash(source.substr(start, end == std::string::npos ? std::string::npos : end - start));
}

// Vị trí của needle trong text, hoặc npos; tiện để so thứ tự các bước trong một hàm.
inline size_t At(const std::string& text, const std::string& needle) { return text.find(needle); }

inline bool ResumeRuntimeOrder() {
  const auto runtime = ReadSource("apps/desktop/src/gui/runtime/session_resume_runtime.cpp");
  if (!Check(!runtime.empty(), "session_resume_runtime.cpp must be readable from the repo")) return false;
  const auto release = Body(runtime, "void GuiRuntime::ReleaseResumePeer(");
  const auto next = Body(runtime, "void GuiRuntime::ContinueResumeAttempt(");
  const auto eligible = Body(runtime, "bool GuiRuntime::ResumeEligible(");
  const auto update = Body(runtime, "bool GuiRuntime::UpdateSessionResume(");
  bool ok = Check(!release.empty() && !next.empty() && !eligible.empty() && !update.empty(),
                  "resume runtime functions not found");
  constexpr auto npos = std::string::npos;
  // Cờ đóng phiên phải được lấy cùng trạng thái nó mô tả: xoá thẳng cờ khi tracker đang hồi phục
  // làm mất lần Closed đến sau lúc đọc trạng thái, và cửa sổ kẹt mở. Gợi ý host sắp quay lại
  // cũng đi qua ConsumeLink: lấy nó trước khi đọc trạng thái thì Closed ghi ngay sau gợi ý bị
  // xử lý như một lần đóng hẳn.
  ok &= Check(At(update, "returnauto_resume::ConsumeLink(props->remote_close_pending_,"
                         "props->connection_status_,props->resume_hint_at_,"
                         "props->resume_seen_status_,on_hint,on_change,keep);") != npos &&
                  At(update, "remote_close_pending_.store(") == npos &&
                  At(update, "connection_status_.load(") == npos &&
                  At(update, "resume_hint_at_.exchange(") == npos,
              "UpdateSessionResume must take the close flag and restart hint with their status");
  // Callback cũ đã giữ lease vẫn đọc peer_events_ sau khi FindRemoteSession nhả khoá: thay
  // handler lúc nhả peer cũ là ghi đè shared_ptr trong khi luồng khác đang đọc nó.
  ok &= Check(At(release, "peer_events_=") == npos && At(release, "PeerEventHandler>(") == npos,
              "ReleaseResumePeer replaces the handler while old callbacks may still read it");
  const auto swap = At(next, "props->peer_events_=std::move(events);");
  const auto create = At(next, "CreateViewerPeer(*props)");
  ok &= Check(swap != npos && create != npos && swap < create,
              "ContinueResumeAttempt must install the new handler before it creates the peer");
  // Người dùng xoá thiết bị khỏi danh sách gần đây hoặc sửa mật khẩu đã lưu: không dùng lại.
  ok &= Check(At(eligible, "RecordGeneration(props.remote_id_)==props.history_generation_") != npos,
              "ResumeEligible ignores a deleted recent-device record");
  ok &= Check(At(eligible, "PasswordRevision(props.remote_id_)==props.history_password_revision_") !=
                  npos,
              "ResumeEligible ignores an edited saved password");
  const auto recheck = At(next, "if(!ResumeEligible(*props)){");
  const auto revoke = At(next, "props->resume_.Revoke();");
  const auto join = At(next, "connection_auth_.Begin(");
  ok &= Check(recheck != npos && revoke != npos && join != npos && recheck < revoke && revoke < join,
              "ContinueResumeAttempt must recheck the saved password before each join");
  return ok;
}

inline bool ViewerRestoresDisplay() {
  const auto app = ReadSource("apps/desktop/src/gui/application/gui_application.cpp");
  if (!Check(!app.empty(), "gui_application.cpp must be readable from the repo")) return false;
  const auto sync = Body(app, "void GuiApplication::SyncStreamDisplayTabs(");
  constexpr auto npos = std::string::npos;
  const auto observe = At(sync, "view.display_keeper.Observe(props->display_info_list_,");
  const auto clamp = At(sync, "if(props->selected_display_>=int(props->display_info_list_.size()))");
  const auto request = At(sync, "SwitchStreamDisplay(view,restore_display.request)");
  const auto done = At(sync, "view.display_keeper.Done();");
  // Keeper phải thấy lựa chọn trước khi dòng kẹp đưa nó về 0 lúc danh sách trống.
  bool ok = Check(observe != npos && clamp != npos && observe < clamp,
                  "SyncStreamDisplayTabs must show the selection to the keeper before the clamp");
  ok &= Check(request != npos && done != npos && request < done,
              "SyncStreamDisplayTabs must ask the host for the kept display after reconnecting");
  // Đi theo màn hình viewer khác đã chọn chỉ đổi lựa chọn cục bộ: gửi display_id sẽ chuyển host
  // của mọi viewer. SwitchStreamDisplay dùng chung phần cục bộ đó sau khi gửi.
  ok &= Check(At(sync, "if(restore_display.follow>=0)SelectStreamDisplay(view,restore_display.follow);") !=
                      npos &&
                  At(sync, "SwitchStreamDisplay(view,restore_display.follow)") == npos,
              "SyncStreamDisplayTabs must follow the host display locally without a display request");
  const auto select = Body(app, "void GuiApplication::SelectStreamDisplay(");
  const auto local = Body(app, "bool GuiApplication::SwitchStreamDisplay(");
  ok &= Check(At(select, "props->selected_display_=slot;") != npos &&
                  At(select, "view.resolution_choices={};") != npos &&
                  At(select, "MiniRtcSend") == npos && At(select, "legacy_display_input_") == npos &&
                  At(local, "SelectStreamDisplay(view,slot);returntrue;") != npos,
              "SelectStreamDisplay must reset the local display state and send nothing");
  // Host có một luồng chụp chung: keeper phải biết host đang chiếu màn hình nào để không giành
  // màn hình của viewer khác. Giá trị đó đọc từ tên luồng của khung hình chính, xoá khi mất kết
  // nối, và khung của cửa sổ màn hình tách riêng không được tính.
  ok &= Check(At(sync, "props->selected_display_.load(),props->host_display_.load());") != npos,
              "SyncStreamDisplayTabs must tell the keeper which display the host shows");
  const auto media = Body(ReadSource("apps/desktop/src/gui/runtime/peer_media_callbacks.cpp"),
                          "void PeerEventHandler::OnReceiveVideoBuffer(");
  const auto record = At(media, "if(!to_window)props->host_display_=auto_resume::StreamDisplayIndex(source);");
  const auto drop = At(media, "if(!main_view)return;");
  ok &= Check(record != npos && drop != npos && record < drop,
              "frames must record the host display before frames for other displays are dropped");
  const auto events = Squash(ReadSource("apps/desktop/src/gui/runtime/peer_event_handler.cpp"));
  ok &= Check(At(events, "props->received_display_=-1;props->host_display_=auto_resume::kNoHostFrame;") != npos,
              "a lost connection must forget which display the host showed");
  return ok;
}

}  // namespace session_resume_sources

#endif
