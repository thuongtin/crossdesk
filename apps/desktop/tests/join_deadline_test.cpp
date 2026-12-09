#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

#include "runtime/join_deadline.h"

namespace {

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

// Bỏ mọi khoảng trắng để so đoạn mã mà không phụ thuộc cách xuống dòng.
std::string Squash(const std::string& text) {
  std::string out;
  for (const char c : text) {
    if (c != ' ' && c != '\n' && c != '\r' && c != '\t') out += c;
  }
  return out;
}

}  // namespace

int main() {
  using crossdesk::JoinDeadline;
  using Expiry = JoinDeadline::Expiry;
  using std::chrono::seconds;
  const auto t0 = JoinDeadline::Clock::time_point{} + seconds(1000);
  const auto signaling = JoinDeadline::kSignalingTimeout;
  const auto answer = JoinDeadline::kAnswerTimeout;
  const auto connect = JoinDeadline::kConnectTimeout;

  bool ok = true;
  ok &= Expect(answer < connect, "the answer deadline must come before the total deadline");

  {
    JoinDeadline deadline;
    ok &= Expect(deadline.Check(t0 + connect * 10) == Expiry::none,
                 "a deadline that never started must not expire");
    ok &= Expect(deadline.Expired() == Expiry::none, "a fresh deadline has no expiry");
  }
  {
    JoinDeadline deadline;
    deadline.SignalStatus(true, t0 - seconds(5));
    deadline.Start(t0);
    ok &= Expect(deadline.Check(t0 + answer - seconds(1)) == Expiry::none,
                 "a silent remote gets the full answer timeout");
    ok &= Expect(deadline.Check(t0 + answer) == Expiry::no_answer,
                 "a remote that never sends an offer must time out");
    ok &= Expect(deadline.Expired() == Expiry::no_answer, "the expiry reason must be kept");
    ok &= Expect(deadline.Check(t0 + connect) == Expiry::none,
                 "an expired deadline must report only once");
    ok &= Expect(deadline.Expired() == Expiry::no_answer,
                 "the expiry reason must survive later checks");
    ok &= Expect(deadline.ConfirmExpiry(t0 + connect),
                 "a remote that stayed silent must be closed");
    ok &= Expect(!deadline.Answered(t0 + connect),
                 "an offer after the close was committed must be dropped");
    ok &= Expect(!deadline.Settled(true),
                 "a Connected status after the close was committed must be dropped");
    ok &= Expect(deadline.Expired() == Expiry::no_answer,
                 "a dropped status must not change the reported reason");
  }
  {
    JoinDeadline deadline;
    deadline.SignalStatus(true, t0);
    deadline.Start(t0);
    deadline.Answered();
    ok &= Expect(deadline.Check(t0 + answer) == Expiry::none,
                 "an answered join must not use the answer timeout");
    ok &= Expect(deadline.Check(t0 + connect - seconds(1)) == Expiry::none,
                 "an answered join gets the full connect timeout");
    ok &= Expect(deadline.Check(t0 + connect) == Expiry::stalled,
                 "a negotiation that never completes must time out");
    ok &= Expect(deadline.Expired() == Expiry::stalled, "a stalled expiry must be kept");
    ok &= Expect(deadline.Answered(t0 + connect), "an offer before the commit is accepted");
    ok &= Expect(deadline.ConfirmExpiry(t0 + connect),
                 "a stalled negotiation must not be resumed by another offer callback");
  }
  {
    JoinDeadline deadline;
    deadline.SignalStatus(true, t0);
    deadline.Start(t0);
    deadline.Stop();
    ok &= Expect(deadline.Check(t0 + connect * 10) == Expiry::none,
                 "a connected, failed or cancelled attempt must not time out");
    ok &= Expect(deadline.Expired() == Expiry::none, "a stopped deadline has no expiry");
  }
  {
    JoinDeadline deadline;
    deadline.SignalStatus(true, t0);
    deadline.Answered();
    deadline.Start(t0);
    ok &= Expect(deadline.Check(t0 + answer) == Expiry::no_answer,
                 "an answer before Join must not count for the next attempt");
  }
  {
    JoinDeadline deadline;
    deadline.SignalStatus(true, t0);
    deadline.Start(t0);
    ok &= Expect(deadline.Check(t0 + answer) == Expiry::no_answer, "first attempt expires");
    const auto t1 = t0 + seconds(100);
    deadline.Start(t1);
    ok &= Expect(deadline.Expired() == Expiry::none, "a new Join must clear the old expiry");
    ok &= Expect(deadline.Check(t1 + answer - seconds(1)) == Expiry::none,
                 "a new Join must restart the clock");
    deadline.Answered();
    ok &= Expect(deadline.Check(t1 + connect) == Expiry::stalled,
                 "a restarted attempt must still have a total deadline");
  }
  {
    JoinDeadline deadline;
    deadline.SignalStatus(true, t0);
    deadline.Start(t0);
    ok &= Expect(deadline.Check(t0 + answer) == Expiry::no_answer, "attempt expires");
    deadline.Answered();
    ok &= Expect(deadline.Check(t0 + connect) == Expiry::none,
                 "a late offer after the timeout must not re-arm the deadline");
    ok &= Expect(deadline.Expired() == Expiry::no_answer,
                 "a late offer must not change the reported reason");
  }

  {
    // Peer của phiên còn đang đăng nhập: Join nằm chờ trong MiniRTC, nên thời
    // gian đăng nhập không được tính vào thời gian chờ máy từ xa trả lời.
    JoinDeadline deadline;
    deadline.Start(t0);
    const auto login = t0 + seconds(20);
    deadline.SignalStatus(true, login);
    ok &= Expect(deadline.Check(login + answer - seconds(1)) == Expiry::none,
                 "a slow signaling login must not shorten the answer timeout");
    ok &= Expect(deadline.Check(login + answer) == Expiry::no_answer,
                 "the answer timeout must count from the queued Join being sent");
  }
  {
    JoinDeadline deadline;
    deadline.Start(t0);
    deadline.SignalStatus(true, t0 + seconds(10));
    deadline.Answered();
    ok &= Expect(deadline.Check(t0 + seconds(10) + connect - seconds(1)) == Expiry::none,
                 "the connect timeout must count from the queued Join being sent");
    ok &= Expect(deadline.Check(t0 + seconds(10) + connect) == Expiry::stalled,
                 "a delayed Join must still have a total deadline");
  }
  {
    JoinDeadline deadline;
    deadline.Start(t0);
    ok &= Expect(deadline.Check(t0 + signaling - seconds(1)) == Expiry::none,
                 "a session still signing in gets the full signaling timeout");
    ok &= Expect(deadline.Check(t0 + signaling) == Expiry::signaling,
                 "a session that never signs in must report a signaling timeout");
    ok &= Expect(deadline.Expired() == Expiry::signaling,
                 "a signaling expiry must not be reported as a silent remote");
    deadline.SignalStatus(true, t0 + signaling + seconds(1));
    ok &= Expect(deadline.Check(t0 + signaling * 10) == Expiry::none,
                 "a late login after the timeout must not re-arm the deadline");
  }
  {
    JoinDeadline deadline;
    deadline.SignalStatus(true, t0 - seconds(5));
    deadline.SignalStatus(false, t0 - seconds(1));
    deadline.Start(t0);
    ok &= Expect(deadline.Check(t0 + signaling) == Expiry::signaling,
                 "a reconnecting session must wait for login before timing the answer");
  }
  {
    // Signaling kết nối lại sau khi Join đã gửi không được gia hạn lần thử.
    JoinDeadline deadline;
    deadline.SignalStatus(true, t0);
    deadline.Start(t0);
    deadline.SignalStatus(false, t0 + seconds(10));
    deadline.SignalStatus(true, t0 + seconds(20));
    ok &= Expect(deadline.Check(t0 + answer) == Expiry::no_answer,
                 "a signaling reconnect must not extend an attempt already sent");
  }
  {
    // Offer có thể tới trước callback đăng nhập của cùng lần thử.
    JoinDeadline deadline;
    deadline.Start(t0);
    const auto offer = t0 + seconds(5);
    deadline.Answered(offer);
    ok &= Expect(deadline.Check(t0 + signaling) == Expiry::none,
                 "an answered Join must not report a signaling timeout");
    deadline.SignalStatus(true, t0 + seconds(40));
    ok &= Expect(deadline.Check(offer + connect) == Expiry::stalled,
                 "a login callback after the answer must not extend the attempt");
  }
  {
    // Offer tới trước callback đăng nhập: Join được gửi muộn nhất lúc có offer,
    // nên hạn tổng không được tính cả thời gian chờ đăng nhập.
    JoinDeadline deadline;
    deadline.Start(t0);
    const auto offer = t0 + seconds(20);
    deadline.Answered(offer);
    deadline.SignalStatus(true, offer + seconds(5));
    ok &= Expect(deadline.Check(t0 + connect) == Expiry::none,
                 "time spent signing in must not shorten the connect timeout");
    ok &= Expect(deadline.Check(offer + connect - seconds(1)) == Expiry::none,
                 "an offer before the login callback gets the full connect timeout");
    ok &= Expect(deadline.Check(offer + connect) == Expiry::stalled,
                 "an offer before the login callback must still have a total deadline");
  }
  {
    // Offer tới giữa Check() và lúc luồng UI đóng phiên: phiên được giữ lại.
    JoinDeadline deadline;
    deadline.SignalStatus(true, t0);
    deadline.Start(t0);
    ok &= Expect(deadline.Check(t0 + answer) == Expiry::no_answer, "attempt expires");
    ok &= Expect(deadline.Answered(t0 + answer), "a late offer before the commit is accepted");
    const auto resumed = t0 + answer + seconds(1);
    ok &= Expect(!deadline.ConfirmExpiry(resumed),
                 "an offer right after the expiry check must keep the session");
    ok &= Expect(deadline.Expired() == Expiry::none,
                 "a resumed session must not report a timeout");
    ok &= Expect(deadline.Check(resumed + connect - seconds(1)) == Expiry::none,
                 "a resumed session gets the full connect timeout");
    ok &= Expect(deadline.Check(resumed + connect) == Expiry::stalled,
                 "a resumed session must still have a total deadline");
    ok &= Expect(deadline.ConfirmExpiry(resumed + connect), "a late offer resumes only once");
  }
  {
    // Offer tới sau khi hết hạn ở bước đăng nhập cũng chứng tỏ Join đã tới nơi.
    JoinDeadline deadline;
    deadline.Start(t0);
    ok &= Expect(deadline.Check(t0 + signaling) == Expiry::signaling, "login expires");
    deadline.Answered(t0 + signaling);
    ok &= Expect(!deadline.ConfirmExpiry(t0 + signaling),
                 "an offer after a signaling expiry must keep the session");
  }
  {
    // Trạng thái kết thúc khác Connected hoặc lần thử mới xoá dấu offer muộn.
    JoinDeadline deadline;
    deadline.SignalStatus(true, t0);
    deadline.Start(t0);
    deadline.Check(t0 + answer);
    deadline.Answered(t0 + answer);
    ok &= Expect(deadline.Settled(false), "a failure before the commit is accepted");
    ok &= Expect(deadline.ConfirmExpiry(t0 + answer),
                 "a failed attempt must not be resumed by an earlier late offer");
    deadline.Start(t0 + seconds(100));
    ok &= Expect(deadline.Answered(t0 + seconds(100)),
                 "a new Join must accept statuses again after a committed close");
    deadline.Start(t0 + seconds(200));
    deadline.Check(t0 + seconds(200) + answer);
    ok &= Expect(deadline.ConfirmExpiry(t0 + seconds(200) + answer),
                 "a new Join must not inherit a late offer");
  }
  {
    // Kết nối hoàn tất ngay sau khi hết hạn: lý do hết hạn được rút lại.
    JoinDeadline deadline;
    deadline.SignalStatus(true, t0);
    deadline.Start(t0);
    deadline.Answered(t0);
    ok &= Expect(deadline.Check(t0 + connect) == Expiry::stalled, "attempt stalls");
    ok &= Expect(deadline.Settled(true), "a Connected status before the commit is accepted");
    ok &= Expect(!deadline.ConfirmExpiry(t0 + connect),
                 "a session that connected at the deadline must be kept");
    ok &= Expect(deadline.Expired() == Expiry::none,
                 "a session that connected at the deadline must not report a timeout");
    ok &= Expect(deadline.Check(t0 + connect * 2) == Expiry::none,
                 "a withdrawn expiry must not re-arm the deadline");
  }

  {
    // Offer của máy từ xa có thể tới (Answered) trước khi Join trả về, nên
    // ConnectTo phải bật hạn chót trước khi gọi Join, nếu không Start() sẽ
    // xoá mất dấu đã trả lời và phiên đang chạy bị đóng nhầm sau 30 giây.
    const std::string source =
        ReadSource("apps/desktop/src/gui/runtime/connection_runtime.cpp");
    const auto start = source.find("join_deadline_.Start()");
    const auto join = source.find("MiniRtcJoinConnection(");
    ok &= Expect(!source.empty(), "connection_runtime.cpp must be readable from the repo");
    ok &= Expect(start != std::string::npos && join != std::string::npos && start < join,
                 "ConnectTo must arm the join deadline before calling Join");
    // Callback Connected hoặc offer có thể tới giữa Check() và lúc đóng peer,
    // nên HandleJoinTimeouts phải hỏi ConfirmExpiry() và bỏ qua phiên được giữ
    // (continue) thay vì rơi xuống đoạn đóng peer.
    const auto handler = source.find("void GuiRuntime::HandleJoinTimeouts");
    const auto handler_end = handler == std::string::npos
                                 ? std::string::npos
                                 : source.find("\nvoid GuiRuntime::", handler + 1);
    const std::string body = Squash(handler == std::string::npos
                                        ? std::string{}
                                        : source.substr(handler, handler_end - handler));
    const auto close = body.find("CloseRemoteSession(props);");
    const auto confirm =
        body.find("if(!props->join_deadline_.ConfirmExpiry(now))continue;");
    ok &= Expect(close != std::string::npos, "HandleJoinTimeouts must close expired sessions");
    ok &= Expect(confirm != std::string::npos && confirm < close,
                 "HandleJoinTimeouts must skip, not close, a session that progressed");

    // Callback trạng thái phải báo cho hạn chót trước khi lưu trạng thái, và
    // bỏ trạng thái khi luồng UI đã chốt đóng, nếu không Connected tới sau
    // ConfirmExpiry() vẫn có tác dụng sau lúc đóng.
    const std::string events =
        Squash(ReadSource("apps/desktop/src/gui/runtime/peer_event_handler.cpp"));
    const auto dispatch = events.find("voidPeerEventHandler::DispatchConnectionStatus(");
    const auto report = dispatch == std::string::npos
                            ? std::string::npos
                            : events.find("props->join_deadline_.Settled(", dispatch);
    const auto drop = report == std::string::npos ? std::string::npos
                                                  : events.find(")))return;", report);
    // Upstream đổi store() thành exchange() để giữ trạng thái trước; cả hai
    // đều là chỗ lưu trạng thái mà lệnh bỏ phải đứng trước.
    auto store = dispatch == std::string::npos
                     ? std::string::npos
                     : events.find("props->connection_status_.store(status);", dispatch);
    if (store == std::string::npos && dispatch != std::string::npos)
      store = events.find("props->connection_status_.exchange(status);", dispatch);
    ok &= Expect(report != std::string::npos && drop != std::string::npos &&
                     store != std::string::npos && drop < store,
                 "the status callback must be dropped once the timeout committed to closing");
  }
  {
    // Nếu không ai báo trạng thái signaling của peer phiên, mọi lần thử đều
    // hết hạn ở bước đăng nhập dù Join đã được gửi. Peer phiên đăng nhập bằng
    // "C-" cộng ID của chính máy điều khiển, nên tra phiên theo ID trong
    // callback (FindRemoteSession) không bao giờ ra phiên của máy đích. Trạng
    // thái phải đi qua phiên đã gắn với handler từ ConnectTo.
    const std::string handler =
        ReadSource("apps/desktop/src/gui/runtime/peer_event_handler.cpp");
    const auto on_status = handler.find("void PeerEventHandler::OnSignalStatus");
    const auto bound = on_status == std::string::npos
                           ? std::string::npos
                           : handler.find("handler->BoundSession()", on_status);
    const auto report = on_status == std::string::npos
                            ? std::string::npos
                            : handler.find("join_deadline_.SignalStatus(", on_status);
    const auto lookup = on_status == std::string::npos
                            ? std::string::npos
                            : handler.find("FindRemoteSession(remote_id)", on_status);
    ok &= Expect(bound != std::string::npos && report != std::string::npos && bound < report,
                 "OnSignalStatus must report signaling state through the bound session");
    ok &= Expect(lookup == std::string::npos || report < lookup,
                 "the deadline must not depend on the login-ID session lookup");
    ok &= Expect(handler.find("props->join_deadline_.SignalStatus(") == std::string::npos,
                 "the login-ID lookup never finds the joining session");

    const std::string runtime =
        ReadSource("apps/desktop/src/gui/runtime/connection_runtime.cpp");
    const auto bind = runtime.find("peer_events_->BindSession(props)");
    // Peer theo ID được tạo qua ConfigCenter::CreateIdPeer (gói proxy của
    // upstream); bản cũ gọi thẳng MiniRtcCreatePeerWithVideoCodec.
    auto create = runtime.find("CreateIdPeer(");
    if (create == std::string::npos) create = runtime.find("MiniRtcCreatePeerWithVideoCodec(");
    ok &= Expect(bind != std::string::npos && create != std::string::npos && bind < create,
                 "ConnectTo must bind the session before its peer can report status");
  }

  if (ok) std::cout << "join_deadline_test passed\n";
  return ok ? 0 : 1;
}
