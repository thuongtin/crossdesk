// Kiểm việc ConnectTo làm khi người dùng bấm kết nối tới thiết bị đã có phiên: duyệt hết mọi tổ
// hợp đầu vào của PlanManualConnect, rồi đọc mã ConnectTo để chắc nó dùng đúng kết quả đó.

#ifndef CROSSDESK_TESTS_MANUAL_CONNECT_CHECKS_H_
#define CROSSDESK_TESTS_MANUAL_CONNECT_CHECKS_H_

#include <iostream>
#include <string>

#include "gui/runtime/session_resume.h"
#include "session_resume_source_checks.h"

namespace manual_connect_checks {

using crossdesk::auto_resume::Phase;
using crossdesk::auto_resume::PlanManualConnect;
using crossdesk::auto_resume::ReconnectStep;

inline bool Check(bool condition, const std::string& message) {
  if (!condition) std::cerr << "FAIL: " << message << '\n';
  return condition;
}

inline const char* Name(ReconnectStep step) {
  switch (step) {
    case ReconnectStep::proceed: return "proceed";
    case ReconnectStep::keep_resuming: return "keep_resuming";
    case ReconnectStep::wait_cooldown: return "wait_cooldown";
    case ReconnectStep::replace_session: return "replace_session";
  }
  return "?";
}

// Mọi tổ hợp: phiên đang đóng hay không, số lần nối lại, pha của tracker và thời gian server bắt
// chờ. Kết quả mong đợi viết lại từ luật chứ không gọi lại hàm.
inline bool PlanCoversEveryCase() {
  bool ok = true;
  for (const bool closing : {false, true})
    for (const int attempts : {0, 1, 3})
      for (const Phase phase : {Phase::idle, Phase::recovering, Phase::gave_up, Phase::closed})
        for (const int retry_after : {0, 1, 30}) {
          const auto step = PlanManualConnect(closing, attempts, phase, retry_after);
          const bool resumed = !closing && attempts > 0;
          ReconnectStep expected = ReconnectStep::proceed;
          if (resumed && phase == Phase::recovering) expected = ReconnectStep::keep_resuming;
          else if (retry_after > 0) expected = ReconnectStep::wait_cooldown;
          else if (resumed) expected = ReconnectStep::replace_session;
          // Trong lúc server bắt chờ, không lối nào được gửi lời join mới.
          const bool joins = step == ReconnectStep::proceed || step == ReconnectStep::replace_session;
          if (!Check(step == expected && !(retry_after > 0 && joins),
                     std::string("manual connect closing=") + (closing ? "1" : "0") +
                         " attempts=" + std::to_string(attempts) + " phase=" +
                         std::to_string(static_cast<int>(phase)) + " retry_after=" +
                         std::to_string(retry_after) + " gave " + Name(step) + ", want " +
                         Name(expected)))
            ok = false;
        }
  // Đúng tình huống Codex nêu: lần tự nối lại bị từ chối vì sai mật khẩu, server bắt chờ 30 s,
  // người dùng bấm Kết nối lại. Phiên không được thay bằng phiên mới quên mất thời gian chờ.
  ok &= Check(PlanManualConnect(false, 2, Phase::gave_up, 30) == ReconnectStep::wait_cooldown,
              "a manual retry after a rejected resume replaced the session during the server cooldown");
  ok &= Check(PlanManualConnect(false, 2, Phase::gave_up, 0) == ReconnectStep::replace_session,
              "a manual retry after the cooldown kept the given-up session");
  return ok;
}

// ConnectTo phải hỏi PlanManualConnect trước mọi nhánh khác, với thời gian chờ thật của phiên.
inline bool ConnectToUsesPlan() {
  using session_resume_sources::At;
  const auto runtime = session_resume_sources::ReadSource("apps/desktop/src/gui/runtime/connection_runtime.cpp");
  if (!Check(!runtime.empty(), "connection_runtime.cpp must be readable from the repo")) return false;
  const auto connect = session_resume_sources::Body(runtime, "int GuiRuntime::ConnectTo(");
  constexpr auto npos = std::string::npos;
  const auto plan = At(connect, "auto_resume::PlanManualConnect(stale->closing_,stale->resume_.attempts(),"
                                "stale->resume_.phase(),stale->connection_auth_.Get().retry_after)");
  const auto wait = At(connect, "if(step==ReconnectStep::wait_cooldown){");
  const auto replace = At(connect, "if(step==ReconnectStep::replace_session){");
  const auto close = At(connect, "CloseRemoteSession(stale);");
  const auto background = At(connect, "if(background){");
  bool ok = Check(plan != npos && wait != npos && replace != npos && close != npos && background != npos &&
                      plan < wait && wait < replace && replace < close && close < background,
                  "ConnectTo must check the server cooldown before it replaces a given-up resume");
  ok &= Check(At(connect, "if(step==ReconnectStep::keep_resuming)return0;") != npos,
              "ConnectTo must leave a running resume alone");
  // Nhánh cũ kiểm cooldown riêng sau nhánh thay phiên đã bị gộp vào kế hoạch.
  ok &= Check(At(connect, "if(stale&&stale->connection_auth_.Get().retry_after>0)") == npos,
              "ConnectTo still has a separate cooldown check after the resume branch");
  return ok;
}

}  // namespace manual_connect_checks

#endif
