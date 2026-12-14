// Phần ứng dụng desktop của chức năng đánh thức máy, không cần mạng hay cửa sổ:
// - lời văn của hộp thoại ở mọi trạng thái, mọi lý do từ chối và mọi ngôn ngữ;
// - phiên nền mở để nhờ máy khác gửi hộ không bao giờ hiện ra như một kết nối của người dùng;
// - trạng thái của phiên đó, để lượt đánh thức không chờ một phiên đã hỏng;
// - cỡ thông điệp tin cậy, vì thông tin máy dài từng bị bỏ và làm mất khả năng đánh thức.
#include <cstdio>
#include <nlohmann/json.hpp>
#include <set>
#include <string>
#include <vector>

#include "display_resolution.h"
#include "runtime/device_trust_message.h"
#include "runtime/session_start_mode.h"
#include "runtime/wake_session_state.h"
#include "ui/wake_dialog_view.h"

namespace {

using crossdesk::DescribeWake;
using crossdesk::WakeDialogView;
using crossdesk::gui_detail::SessionStartMode;
using crossdesk::gui_detail::WakeSessionFacts;
using crossdesk::gui_detail::WakeSessionState;
using crossdesk::wake::AttemptTiming;
using crossdesk::wake::RelayStatus;
using crossdesk::wake::SessionState;
using crossdesk::wake::WakeAttempt;
using crossdesk::wake::WakeProgress;
using Action = WakeDialogView::Action;
using State = WakeAttempt::State;

// Tên và ID giả.
constexpr const char* kHelperId = "100000002";
constexpr const char* kHelperName = "Study PC {0}";

const std::vector<RelayStatus> kRefusals = {RelayStatus::kNotAuthorized, RelayStatus::kUnknownTarget,
                                            RelayStatus::kNotSameLan,    RelayStatus::kRateLimited,
                                            RelayStatus::kSendFailed,    RelayStatus::kNotSupported,
                                            RelayStatus::kNoConnection};

int failures = 0;

void Check(bool value, const std::string& message) {
  if (value) return;
  ++failures;
  std::fprintf(stderr, "%s\n", message.c_str());
}

bool Has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

WakeDialogView View(const WakeProgress& progress, int language) {
  return DescribeWake(
      progress, [](const std::string& id) { return id == kHelperId ? std::string(kHelperName) : "unexpected " + id; },
      language);
}

// Không chuỗi nào còn chỗ trống chưa điền, dòng trống, hay tên máy không phải của máy được nhờ.
void CheckText(const WakeDialogView& view, const std::string& label) {
  std::string names_removed;
  for (const auto* text : {&view.title, &view.message, &view.hint, &view.remaining}) {
    std::string rest = *text;
    // Tên máy do người dùng đặt có thể chứa chính ký hiệu chỗ trống; nó phải được giữ nguyên.
    for (auto at = rest.find(kHelperName); at != std::string::npos; at = rest.find(kHelperName))
      rest.erase(at, std::string(kHelperName).size());
    names_removed += rest + "|";
    Check(rest.empty() || (rest.front() != '\n' && rest.back() != '\n' && !Has(rest, "\n\n")),
          label + ": no text may start or end with an empty line");
  }
  Check(!Has(names_removed, "{0}"), label + ": every placeholder must be filled");
  Check(!Has(names_removed, "unexpected"), label + ": only the helper may be named");
  Check(!view.title.empty(), label + ": the dialog needs a title");
  Check(!view.message.empty(), label + ": the dialog must say what happened");
}

void CheckLanguage(int language) {
  const auto where = [&](const char* what) { return std::string(what) + " (language " + std::to_string(language) + ")"; };
  std::set<std::string> titles, refusals;

  WakeProgress progress;
  progress.target_id = "100000001";
  progress.state = State::kRunning;
  progress.remaining_ms = AttemptTiming{}.timeout_ms;
  const auto searching = View(progress, language);
  CheckText(searching, where("searching"));
  Check(searching.running && searching.action == Action::kNone, where("a running attempt only offers to stop"));
  Check(searching.progress == 0.0f, where("the progress bar starts empty"));
  Check(Has(searching.remaining, "3:00"), where("a new attempt shows the full three minutes"));
  titles.insert(searching.title);

  progress.sent_direct = true;
  const auto direct = View(progress, language);
  CheckText(direct, where("sent directly"));
  Check(direct.message != searching.message, where("sending on this network must be reported"));

  progress.asking = kHelperId;
  const auto asking = View(progress, language);
  CheckText(asking, where("asking a helper"));
  Check(Has(asking.message, kHelperName), where("the helper being asked must be named"));

  progress.sent_through = kHelperId;
  const auto relayed = View(progress, language);
  CheckText(relayed, where("sent by a helper"));
  Check(Has(relayed.message, kHelperName) && relayed.message != asking.message,
        where("a helper that sent the signal must be named as done, not as being asked"));

  progress.state = State::kOnline;
  const auto online = View(progress, language);
  CheckText(online, where("online"));
  Check(!online.running && online.action == Action::kConnect, where("a device that woke up can be connected to"));
  titles.insert(online.title);

  // Hết giờ: nói tín hiệu đã đi đường nào và vì sao máy được nhờ không gửi, nếu có.
  progress.state = State::kTimedOut;
  const auto timed_out = View(progress, language);
  CheckText(timed_out, where("timed out"));
  Check(!timed_out.running && timed_out.action == Action::kRetry && !timed_out.hint.empty(),
        where("a timed out attempt needs advice and a retry"));
  Check(timed_out.remaining.empty(), where("a finished attempt has no time left to show"));
  titles.insert(timed_out.title);

  progress.refused_by = kHelperId;
  progress.refusal = RelayStatus::kNotSameLan;
  Check(View(progress, language).message == timed_out.message,
        where("an earlier refusal no longer matters once a helper sent the signal"));

  progress.sent_through.clear();
  progress.asking.clear();
  for (const auto refusal : kRefusals) {
    progress.refusal = refusal;
    progress.state = State::kTimedOut;
    const auto late = View(progress, language);
    CheckText(late, where("timed out after a refusal"));
    Check(Has(late.message, direct.message) && Has(late.message, kHelperName),
          where("a timeout must report both the direct signal and the refusal"));

    // Thiết bị này không gửi được gì trong mạng của mình: chỉ còn lý do của máy được nhờ.
    progress.sent_direct = false;
    const auto refused_only = View(progress, language);
    CheckText(refused_only, where("timed out with only a refusal"));
    Check(Has(refused_only.message, kHelperName) && !Has(refused_only.message, direct.message),
          where("a timeout must not claim a signal that was never sent"));

    progress.state = State::kUnreachable;
    const auto unreachable = View(progress, language);
    progress.sent_direct = true;
    CheckText(unreachable, where("unreachable"));
    Check(unreachable.action == Action::kRetry && !unreachable.hint.empty(),
          where("an attempt nobody could send needs advice and a retry"));
    titles.insert(unreachable.title);
    refusals.insert(unreachable.message);
  }
  Check(titles.size() == 4, where("running, online, timed out and unreachable need different titles"));
  Check(refusals.size() == kRefusals.size(), where("every refusal needs its own explanation"));
}

void CheckEmptyOutcome() {
  // Chưa gửi được và cũng không có máy nào để nhờ: lời nhắn không có lý do nào để trích, nhưng hộp
  // thoại vẫn phải nói việc cần làm.
  WakeProgress progress;
  progress.state = State::kUnreachable;
  const auto view = View(progress, 1);
  Check(!view.title.empty() && !view.hint.empty() && !Has(view.message + view.hint, "{0}"),
        "an attempt without any helper must still say what to do");
}

void CheckClock() {
  WakeProgress progress;
  const auto at = [&](std::int64_t remaining) {
    progress.remaining_ms = remaining;
    return View(progress, 1);
  };
  Check(Has(at(60'000).remaining, "1:00"), "one minute must show as 1:00");
  Check(Has(at(59'999).remaining, "1:00") && Has(at(59'000).remaining, "0:59"), "seconds must round up");
  Check(Has(at(9'000).remaining, "0:09"), "seconds must have two digits");
  Check(Has(at(1).remaining, "0:01"), "a running attempt must not show 0:00");
  Check(Has(at(-5).remaining, "0:00") && at(-5).progress == 1.0f, "a late tick must not show a negative time");
  // Cửa sổ chỉ vẽ lại khi nội dung đổi, nên trong cùng một giây mọi thứ phải đứng yên.
  Check(at(42'900).progress == at(42'100).progress && at(42'900).remaining == at(42'100).remaining,
        "the view must stay the same within one second");
  float last = -1;
  for (std::int64_t remaining = AttemptTiming{}.timeout_ms; remaining >= 0; remaining -= 1'000) {
    const float now = at(remaining).progress;
    Check(now > last && now <= 1.0f, "the progress bar must only move forward");
    last = now;
  }
}

void CheckStartMode() {
  const SessionStartMode window{}, wall{true, false, false}, wake{true, true, true};
  Check(!window.OnWall(), "a normal connection opens a window, not a DeskHub tile");
  Check(wall.OnWall(), "a background connection of the user belongs on DeskHub");
  Check(!wake.OnWall(), "the session that asks a helper must never show up on DeskHub");
  // Mọi cặp yêu cầu dùng chung một phiên: chỉ khi cả hai đều ẩn thì phiên mới được ẩn.
  for (const auto& first : {window, wall, wake})
    for (const auto& second : {window, wall, wake}) {
      auto shared = first;
      shared.Share(second);
      Check(shared.hidden == (first.hidden && second.hidden),
            "a session the user also asked for must become visible");
    }
}

void CheckSessionState() {
  // Cả 64 tổ hợp, so với luật phát biểu theo hướng ngược lại: điều gì phải đúng ở mỗi kết luận.
  for (int bits = 0; bits < 64; ++bits) {
    const auto bit = [&](int index) { return (bits >> index & 1) != 0; };
    const WakeSessionFacts facts{bit(0), bit(1), bit(2), bit(3), bit(4), bit(5)};
    const auto state = WakeSessionState(facts);
    const auto label = "session facts " + std::to_string(bits) + ": ";
    if (facts.waiting) {
      Check(state == SessionState::kConnecting, label + "a queued reconnect is still connecting");
    } else if (!facts.exists) {
      Check(state == SessionState::kNone, label + "no session means none");
    } else {
      Check((state == SessionState::kReady) == facts.connected, label + "only a connected session is ready");
      Check(state != SessionState::kNone, label + "an existing session is never none");
      if (!facts.connected && facts.needs_password)
        Check(state == SessionState::kFailed, label + "nobody will type a password into a hidden session");
      if (!facts.connected && !facts.validating && !facts.connecting)
        Check(state == SessionState::kFailed, label + "a dropped session must not be waited for");
    }
  }
}

void CheckMessageSize() {
  using crossdesk::IsDeviceTrustMessageSize;
  const std::string host = R"({"host_info":{"displays":[)";
  const auto message = [](std::string start, std::size_t size) { return start.append(size - start.size(), ' '); };
  Check(IsDeviceTrustMessageSize("{}"), "a small message is always read");
  Check(IsDeviceTrustMessageSize(message("{", 4096)) && !IsDeviceTrustMessageSize(message("{", 4097)),
        "other messages keep the 4 KiB limit");
  Check(IsDeviceTrustMessageSize(message(host, 4097)) && IsDeviceTrustMessageSize(message(host, 512 * 1024)),
        "host information with many display modes must still be read");
  Check(!IsDeviceTrustMessageSize(message(host, 512 * 1024 + 1)), "even host information has a limit");

  // Danh sách chế độ dài nhất mà bộ đọc của giao thức chấp nhận.
  nlohmann::json mode = {{"width", 32768}, {"height", 32768}};
  nlohmann::json display = {{"display_id", 31}, {"display_key", std::string(256, 'k')}, {"width", 32768},
                            {"height", 32768},  {"pixel_size", mode}};
  display["modes"] = std::vector<nlohmann::json>(crossdesk::kMaxDisplayResolutionModes, mode);
  nlohmann::json longest;
  longest["host_info"]["display_resolutions"] =
      std::vector<nlohmann::json>(crossdesk::kMaxResolutionDisplays, display);
  Check(IsDeviceTrustMessageSize(longest.dump()), "the longest valid list of display modes must be read");
}

}  // namespace

int main() {
  for (int language = 0; language < crossdesk::localization::kSystemLanguage; ++language) CheckLanguage(language);
  CheckEmptyOutcome();
  CheckClock();
  CheckStartMode();
  CheckSessionState();
  CheckMessageSize();
  if (failures) return std::fprintf(stderr, "%d wake desktop checks failed\n", failures), 1;
  std::puts("wake desktop: dialog texts, hidden sessions and message sizes passed");
  return 0;
}
