// Phần ứng dụng desktop của chức năng đánh thức máy, không cần mạng hay cửa sổ:
// - lời văn của hộp thoại ở mọi trạng thái, mọi lý do từ chối và mọi ngôn ngữ;
// - phiên nền mở để nhờ máy khác gửi hộ không bao giờ hiện ra như một kết nối của người dùng;
// - trạng thái của phiên đó, để lượt đánh thức không chờ một phiên đã hỏng;
// - thông điệp tin cậy dài: thông tin máy dài từng bị bỏ và làm mất khả năng đánh thức, còn mọi thông
//   điệp dài khác thì phải bị bỏ.
#include <cstdio>
#include <nlohmann/json.hpp>
#include <random>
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
using crossdesk::gui_detail::OnlyHidden;
using crossdesk::gui_detail::OpenControlWindow;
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

constexpr int kHostInformationType = 3;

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
  // Đóng DeskHub giữ lại thiết bị chỉ có phiên ẩn. Yêu cầu đang chờ thắng phiên cũ đang đóng.
  for (const auto& waiting : {window, wall, wake})
    for (int bits = 0; bits < 4; ++bits)
      Check(OnlyHidden(&waiting, (bits & 1) != 0, (bits & 2) != 0) == waiting.hidden,
            "the queued request decides whose connection this is");
  Check(OnlyHidden(nullptr, true, false), "a session only a wake request uses is not the user's");
  Check(!OnlyHidden(nullptr, true, true), "a session the user sees is the user's");
  Check(!OnlyHidden(nullptr, false, false), "a device without any connection has nothing hidden to keep");
}

// Các cờ của RemoteSession mà OpenControlWindow đụng tới.
struct SessionFlags {
  bool wall_managed_ = false, stream_window_open_ = false, view_only_ = false;
  bool control_mouse_ = false, enable_mouse_control_ = false, audio_capture_button_pressed_ = false;
  bool ShownToUser() const { return wall_managed_ || stream_window_open_; }
};

void CheckOpenControlWindow() {
  for (int bits = 0; bits < 64; ++bits) {
    const auto flag = [bits](int index) { return (bits >> index & 1) != 0; };
    const SessionFlags before{flag(0), flag(1), flag(2), flag(3), flag(4), flag(5)};
    auto after = before;
    OpenControlWindow(after);
    const auto label = "session flags " + std::to_string(bits) + ": ";
    Check(after.stream_window_open_ && after.wall_managed_ == before.wall_managed_ &&
              after.view_only_ == before.view_only_, label + "opening the window only opens the window");
    if (before.ShownToUser()) {
      Check(after.control_mouse_ == before.control_mouse_ &&
                after.enable_mouse_control_ == before.enable_mouse_control_ &&
                after.audio_capture_button_pressed_ == before.audio_capture_button_pressed_,
            label + "a session the user already had keeps its input and sound");
    } else {
      Check(after.control_mouse_ == !before.view_only_ && after.enable_mouse_control_ == !before.view_only_,
            label + "a hidden session the user takes over must accept input unless it is view only");
      Check(after.audio_capture_button_pressed_, label + "a hidden session the user takes over must have sound");
    }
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

// Danh sách chế độ dài nhất mà bộ đọc của giao thức chấp nhận.
nlohmann::json LongestHostInformation() {
  const nlohmann::json mode = {{"width", 32768}, {"height", 32768}};
  nlohmann::json display = {{"display_id", 31}, {"display_key", std::string(256, 'k')}, {"width", 32768},
                            {"height", 32768},  {"pixel_size", mode}, {"viewport_limit", mode}};
  display["modes"] = std::vector<nlohmann::json>(crossdesk::kMaxDisplayResolutionModes, mode);
  nlohmann::json message = {{"type", kHostInformationType}, {"device_trust_version", 1}};
  message["host_info"]["display_resolutions"] =
      std::vector<nlohmann::json>(crossdesk::kMaxResolutionDisplays, display);
  return message;
}

void CheckMessageLimits() {
  using crossdesk::ReadDeviceTrustMessage;
  const auto padded = [](std::string text, std::size_t size) { return text.append(size - text.size(), ' '); };
  const std::string host = R"({"type":3,"host_info":{},"device_trust_version":1})";
  Check(ReadDeviceTrustMessage(R"({"type":"device_trust_proof","text":"a"})")["text"] == "a",
        "a small message is read whole");
  for (const std::string other : {R"({"type":"device_trust_proof"})", R"({"type":7,"host_info":{}})",
                                  R"({"type":"\"host_info\""})", R"({"type":3,"host_info":[]})", R"({"type":3})",
                                  R"({"type":3,"nested":{"host_info":{}}})", R"({"host_info":{}})", "[3]", "3"}) {
    Check(ReadDeviceTrustMessage(padded(other, 4096)) == nlohmann::json::parse(other),
          "a message of 4 KiB is read as before: " + other);
    Check(!ReadDeviceTrustMessage(padded(other, 4097)).is_object(), "only host information may be larger: " + other);
  }
  for (const std::size_t size : {4097, 512 * 1024}) {
    const auto read = ReadDeviceTrustMessage(padded(host, size));
    Check(read.is_object() && read["device_trust_version"] == 1, "long host information must still be read");
  }
  Check(!ReadDeviceTrustMessage(padded(host, 512 * 1024 + 1)).is_object(), "even host information has a limit");
  auto wide = nlohmann::json::parse(host);
  for (int field = 0; field < 1000; ++field) wide["field" + std::to_string(field)] = field;
  Check(!ReadDeviceTrustMessage(wide.dump()).is_object(), "a peer must not choose how many fields are kept");

  const auto longest = LongestHostInformation().dump();
  const auto read = ReadDeviceTrustMessage(longest);
  Check(longest.size() > 4096 && read["device_trust_version"] == 1,
        "the longest valid list of display modes must be read");
  Check(read.dump().size() < 200, "the list of display modes is not kept");
}

// Thông tin máy dài, đúng hoặc hỏng, so với cách đọc cả cây JSON rồi mới kiểm. Hai cách phải cùng nhận
// hoặc cùng bỏ một văn bản, và mọi trường boolean hay số nguyên ở lớp ngoài phải giống nhau.
void CheckLongMessages(unsigned seed) {
  std::mt19937 random(seed);
  const auto pick = [&](unsigned count) { return static_cast<unsigned>(random() % count); };
  const std::vector<nlohmann::json> types = {3, 3, 3, 3, 3, 3, 2, -3, "3", "host_info", nullptr, nlohmann::json::array({3})};
  const std::vector<nlohmann::json> scalars = {1, 0, -1, 2, true, false, 1.5, "1", nullptr, nlohmann::json::array({1}),
                                               {{"type", 4}, {"host_info", 1}, {"device_trust_version", 1}}};
  nlohmann::json message;
  if (pick(10)) message["type"] = types[pick(static_cast<unsigned>(types.size()))];
  for (const char* name : {"windows_unlock_probe", "linux_unlock_probe", "device_trust_version", "wake", "zone"})
    if (pick(2)) message[name] = scalars[pick(static_cast<unsigned>(scalars.size()))];
  auto details = LongestHostInformation()["host_info"];
  details["display_resolutions"].erase(details["display_resolutions"].begin() + 1 + pick(3),
                                       details["display_resolutions"].end());
  details["type"] = pick(5);
  details["nested"] = scalars.back();
  switch (pick(8)) {
    case 0: message["other"] = details; break;
    case 1: message["host_info"] = nlohmann::json::array({details}); break;
    case 2: message["host_info"] = details.dump(); break;
    default: message["host_info"] = details;
  }
  auto text = message.dump();
  if (pick(4) == 0) text.resize(text.size() - 1 - pick(200));
  if (pick(4) == 0) text[pick(static_cast<unsigned>(text.size()))] = "{}[]\",:0 x"[pick(10)];

  const auto whole = nlohmann::json::parse(text, nullptr, false);
  const bool expected = whole.is_object() && whole.contains("type") && whole["type"] == kHostInformationType &&
                        whole.contains("host_info") && whole["host_info"].is_object();
  const auto read = crossdesk::ReadDeviceTrustMessage(text);
  const auto label = "long message, seed " + std::to_string(seed) + ": ";
  Check(text.size() > 4096, label + "the sample must be long");
  Check(read.is_object() == expected, label + (expected ? "host information dropped" : "wrong message accepted"));
  if (!expected || !read.is_object()) return;
  Check(read.size() == whole.size(), label + "a field is missing");
  for (const auto& [name, value] : whole.items()) {
    const bool kept = value.is_boolean() || value.is_number_integer();
    const auto shown = kept ? value : value.is_object() ? nlohmann::json::object() : nlohmann::json();
    Check(read.contains(name) && read[name] == shown, label + "field " + name + " differs");
  }
}

}  // namespace

int main() {
  for (int language = 0; language < crossdesk::localization::kSystemLanguage; ++language) CheckLanguage(language);
  CheckEmptyOutcome();
  CheckClock();
  CheckStartMode();
  CheckOpenControlWindow();
  CheckSessionState();
  CheckMessageLimits();
  for (unsigned seed = 0; seed < 400; ++seed) CheckLongMessages(seed);
  if (failures) return std::fprintf(stderr, "%d wake desktop checks failed\n", failures), 1;
  std::puts("wake desktop: dialog texts, hidden sessions and message sizes passed");
  return 0;
}
