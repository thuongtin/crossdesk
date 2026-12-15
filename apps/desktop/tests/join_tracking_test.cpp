// Kiểm tra ở mức mã nguồn rằng đường kết nối theo ID vẫn dùng Join có theo dõi của
// MiniRTC (upstream v1.7.10, sửa issue 598 mà fork báo lên kunkundi/crossdesk). Trước đó phiên ID treo ở
// "P2P Connecting ..." mãi khi máy đích không trả lời, vì Join không có hạn chót.
// Test chỉ đọc mã nguồn, không include header MiniRTC: prove_regressions.py chép cây
// mã bằng git ls-files nên không có tệp của submodule.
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
  return source.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

bool Contains(const std::string& text, const std::string& needle) {
  return text.find(needle) != std::string::npos;
}

}  // namespace

int main() {
  bool ok = true;
  const std::string runtime = ReadSource("apps/desktop/src/gui/runtime/connection_runtime.cpp");
  const std::string application = ReadSource("apps/desktop/src/gui/application/gui_application.cpp");
  ok &= Expect(!runtime.empty(), "connection_runtime.cpp must be readable from the repo");
  ok &= Expect(!application.empty(), "gui_application.cpp must be readable from the repo");
  if (!ok) return 1;

  {
    // ConnectTo phải gửi Join qua MiniRtcStartTrackedJoin với hạn chót hữu hạn, không
    // quay lại MiniRtcJoinConnection không có hạn.
    const auto connect = Squash(FunctionBody(runtime, "int GuiRuntime::ConnectTo("));
    ok &= Expect(!connect.empty(), "GuiRuntime::ConnectTo not found");
    ok &= Expect(!Contains(connect, "MiniRtcJoinConnection("),
                 "ConnectTo must not send an untracked MiniRtcJoinConnection");
    const std::string call = "MiniRtcStartTrackedJoin(props->peer_,";
    const auto start = connect.find(call);
    ok &= Expect(start != std::string::npos,
                 "ConnectTo must start the ID join with MiniRtcStartTrackedJoin");
    if (start != std::string::npos) {
      const auto close = connect.find(");", start);
      const auto comma = connect.rfind(',', close);
      long timeout_ms = -1;
      try {
        timeout_ms = std::stol(connect.substr(comma + 1, close - comma - 1));
      } catch (...) {
      }
      ok &= Expect(timeout_ms > 0 && timeout_ms <= 60000,
                   "the tracked join timeout must be a literal between 1 and 60000 ms");
      const auto polling = connect.find("props->polling_join_=true;");
      const auto first_poll = connect.find("PollIdJoin(props);", start);
      ok &= Expect(polling != std::string::npos && polling < start,
                   "ConnectTo must mark the join as polled before starting it");
      ok &= Expect(first_poll != std::string::npos,
                   "ConnectTo must poll the join right after starting it");
    }
  }

  {
    // Khung hình GUI phải thăm dò mọi Join đang chờ, nếu không hạn chót không bao giờ tới.
    const auto pending = Squash(FunctionBody(runtime, "void GuiRuntime::PollPendingIdJoins("));
    ok &= Expect(Contains(pending, "props->polling_join_") && Contains(pending, "PollIdJoin(props);"),
                 "PollPendingIdJoins must poll every session with polling_join_");
    ok &= Expect(Contains(Squash(application), "PollPendingIdJoins();"),
                 "the GUI tick must call PollPendingIdJoins()");
  }

  {
    // Mỗi kiểu hết hạn phải thành lỗi hiện cho người dùng và đóng phiên.
    const auto poll = Squash(FunctionBody(runtime, "void GuiRuntime::PollIdJoin("));
    ok &= Expect(!poll.empty(), "GuiRuntime::PollIdJoin not found");
    for (const char* phase : {"LoginTimeout", "ResponseTimeout", "ReceivedTimeout", "SendFailed",
                              "SignalInterrupted", "RemoteLeft"}) {
      ok &= Expect(Contains(poll, std::string("caseMiniRtcJoinProgress") + phase + ":props->join_error_="),
                   std::string("PollIdJoin must turn ") + phase + " into a join_error_");
    }
    const auto failed = poll.find("if(props->join_error_){");
    ok &= Expect(failed != std::string::npos &&
                     poll.find("CloseRemoteSession(props);", failed) != std::string::npos,
                 "PollIdJoin must close the session when the join failed");
    ok &= Expect(Contains(poll, "props->polling_join_=false;"),
                 "PollIdJoin must stop polling a finished join");
  }

  {
    // Đóng phiên phải huỷ Join đang theo dõi để MiniRTC không giữ lần thử cũ.
    const auto close = Squash(FunctionBody(runtime, "void GuiRuntime::CloseRemoteSession("));
    ok &= Expect(Contains(close, "MiniRtcCancelTrackedJoin(props->peer_,props->join_attempt_);"),
                 "CloseRemoteSession must cancel the tracked join");
  }

  if (!ok) return 1;
  std::cout << "join_tracking_test passed\n";
  return 0;
}
