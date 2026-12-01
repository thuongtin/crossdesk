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

std::string ReadConnectionRuntime() {
  // Đi ngược từ thư mục chạy test lên gốc repo để đọc mã nguồn thật.
  for (auto dir = std::filesystem::current_path(); !dir.empty();
       dir = dir.parent_path()) {
    const auto file = dir / "apps/desktop/src/gui/runtime/connection_runtime.cpp";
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

}  // namespace

int main() {
  using crossdesk::JoinDeadline;
  using Expiry = JoinDeadline::Expiry;
  using std::chrono::seconds;
  const auto t0 = JoinDeadline::Clock::time_point{} + seconds(1000);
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
  }
  {
    JoinDeadline deadline;
    deadline.Start(t0);
    deadline.Answered();
    ok &= Expect(deadline.Check(t0 + answer) == Expiry::none,
                 "an answered join must not use the answer timeout");
    ok &= Expect(deadline.Check(t0 + connect - seconds(1)) == Expiry::none,
                 "an answered join gets the full connect timeout");
    ok &= Expect(deadline.Check(t0 + connect) == Expiry::stalled,
                 "a negotiation that never completes must time out");
    ok &= Expect(deadline.Expired() == Expiry::stalled, "a stalled expiry must be kept");
  }
  {
    JoinDeadline deadline;
    deadline.Start(t0);
    deadline.Stop();
    ok &= Expect(deadline.Check(t0 + connect * 10) == Expiry::none,
                 "a connected, failed or cancelled attempt must not time out");
    ok &= Expect(deadline.Expired() == Expiry::none, "a stopped deadline has no expiry");
  }
  {
    JoinDeadline deadline;
    deadline.Answered();
    deadline.Start(t0);
    ok &= Expect(deadline.Check(t0 + answer) == Expiry::no_answer,
                 "an answer before Join must not count for the next attempt");
  }
  {
    JoinDeadline deadline;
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
    deadline.Start(t0);
    ok &= Expect(deadline.Check(t0 + answer) == Expiry::no_answer, "attempt expires");
    deadline.Answered();
    ok &= Expect(deadline.Check(t0 + connect) == Expiry::none,
                 "a late offer after the timeout must not re-arm the deadline");
    ok &= Expect(deadline.Expired() == Expiry::no_answer,
                 "a late offer must not change the reported reason");
  }

  {
    // Offer của máy từ xa có thể tới (Answered) trước khi Join trả về, nên
    // ConnectTo phải bật hạn chót trước khi gọi Join, nếu không Start() sẽ
    // xoá mất dấu đã trả lời và phiên đang chạy bị đóng nhầm sau 30 giây.
    const std::string source = ReadConnectionRuntime();
    const auto start = source.find("join_deadline_.Start()");
    const auto join = source.find("MiniRtcJoinConnection(");
    ok &= Expect(!source.empty(), "connection_runtime.cpp must be readable from the repo");
    ok &= Expect(start != std::string::npos && join != std::string::npos && start < join,
                 "ConnectTo must arm the join deadline before calling Join");
  }

  if (ok) std::cout << "join_deadline_test passed\n";
  return ok ? 0 : 1;
}
