// Kiểm phần nhớ của "Match my screen" ở máy viewer: công tắc lưu theo từng thiết bị, và độ phân giải mà nó tự
// xin không bao giờ ghi đè lựa chọn cố định của người dùng.

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>

// Biên dịch thẳng phần lưu trữ, thay tầng tệp riêng tư bằng tệp thường: test này không kiểm quyền tệp.
#include "gui/features/settings/remote_display_settings_store.cpp"
#include "gui/runtime/display_resolution_state.h"

namespace crossdesk::private_file {
bool fail_writes = false;
void EnsureDirectory(const std::filesystem::path& directory, bool) { std::filesystem::create_directories(directory); }
void Write(const std::filesystem::path& path, const std::string& text) {
  if (fail_writes) throw std::runtime_error("disk full");
  std::ofstream(path, std::ios::binary | std::ios::trunc) << text;
}
}  // namespace crossdesk::private_file

using namespace crossdesk;

namespace {
int failures = 0;

void Check(bool ok, const std::string& what) {
  if (ok) return;
  ++failures;
  std::fprintf(stderr, "FAIL: %s\n", what.c_str());
}

const std::string kDevice = "[\"signal\",\"fake-device\"]";
const std::string kOther = "[\"lan\",\"another-fake\"]";
const DisplayResolutionPreference kFixed{"display-a", {1920, 1080}, std::nullopt};

DisplayResolutionInfo Display(DisplayResolution current) {
  DisplayResolutionInfo display;
  display.display_id = 0;
  display.display_key = "display-a";
  display.current = current;
  display.modes = {{1280, 720}, {1600, 900}, {1920, 1080}};
  return display;
}

struct TemporaryDirectory {
  TemporaryDirectory()
      : path(std::filesystem::temp_directory_path() /
             ("crossdesk-match-screen-" + std::to_string(std::random_device{}()))) {
    std::filesystem::create_directories(path);
  }
  ~TemporaryDirectory() {
    std::error_code ignored;
    std::filesystem::remove_all(path, ignored);
  }
  std::filesystem::path path;
};

void SwitchIsRememberedPerDevice(const std::filesystem::path& file) {
  {
    RemoteDisplaySettingsStore store;
    Check(store.Load(file), "a missing file loads as empty");
    Check(!store.MatchesScreen(kDevice), "the switch is off until the user turns it on");
    Check(store.RememberResolution(kDevice, kFixed), "a fixed resolution is saved");
    Check(store.StartupResolutions(kDevice).size() == 1, "a fixed resolution is sent when the session starts");
    Check(store.RememberMatchScreen(kDevice, true), "the switch is saved");
    Check(!store.MatchesScreen(kOther), "the switch of one device does not change another");
    Check(store.StartupResolutions(kDevice).empty(),
          "a matching session does not ask for the remembered resolution first");
    Check(store.GetResolutions(kDevice).size() == 1, "the remembered resolution survives the switch");
    // Ghi phần khác của tệp không được làm rơi công tắc.
    Check(store.RememberVideoSettings(kDevice, {1, 60, 1}) && store.RememberResolution(kOther, kFixed),
          "the other settings are saved");
  }
  RemoteDisplaySettingsStore store;
  Check(store.Load(file), "the file loads again");
  Check(store.MatchesScreen(kDevice) && !store.MatchesScreen(kOther), "the switch survives a restart");
  Check(store.GetVideoSettings(kDevice).has_value() && store.GetResolutions(kOther).size() == 1,
        "the other settings survive a restart");
  private_file::fail_writes = true;
  Check(!store.RememberMatchScreen(kDevice, false) && store.MatchesScreen(kDevice),
        "a switch that could not be saved keeps its old position");
  private_file::fail_writes = false;
  Check(store.RememberMatchScreen(kDevice, false) && !store.MatchesScreen(kDevice), "the switch turns off");
  Check(store.StartupResolutions(kDevice).size() == 1, "the fixed resolution is used again after that");
}

void DamagedSectionKeepsTheRest(const std::filesystem::path& file) {
  std::ofstream(file, std::ios::binary | std::ios::trunc)
      << R"({"version":1,"devices":{},"video_settings":{"d":[1,60,1]},"match_screen":["d",3,"",null]})";
  RemoteDisplaySettingsStore store;
  Check(store.Load(file) && store.MatchesScreen("d") && !store.MatchesScreen(""),
        "only device names count as devices");
  std::ofstream(file, std::ios::binary | std::ios::trunc)
      << R"({"version":1,"devices":{},"video_settings":{"d":[1,60,1]},"match_screen":7})";
  Check(store.Load(file) && !store.MatchesScreen("d") && store.GetVideoSettings("d").has_value(),
        "a damaged section does not hide the other settings");
}

using Reason = DisplayResolutionReason;

DisplayResolutionChange Wish(DisplayResolution mode, Reason reason = Reason::kPicked) {
  return {0, "display-a", mode, 0, false, reason};
}

void OnlyFixedChoicesAreRemembered() {
  for (const auto reason : {Reason::kPicked, Reason::kFitWindow}) {
    const bool automatic = reason != Reason::kPicked;
    DisplayResolutionState state;
    state.displays = {Display({1920, 1080})};
    Check(state.Begin(Wish({1280, 720}, reason), 100), "the request starts");
    auto reply = state.requested;
    reply.accepted = true;
    const auto remembered = state.Complete(reply, {Display({1280, 720})});
    Check(!state.pending && !state.failed, "an accepted request succeeds");
    Check(remembered.has_value() == !automatic, "only a resolution the user picked is remembered");
    // Lần sau người dùng tự chọn: dấu "tự động" của lần trước không được dính lại.
    Check(state.Begin(Wish({1600, 900}), 200), "the next request starts");
    reply = state.requested;
    reply.accepted = true;
    Check(state.Complete(reply, {Display({1600, 900})}).has_value(), "a later choice of the user is remembered");
    Check(state.Begin(Wish({1280, 720}, reason), 300), "a third request starts");
    reply = state.requested;
    reply.accepted = true;
    Check(!state.Complete(reply, {Display({1600, 900})}) && state.pending && !state.failed,
          "a host that says yes while its display still changes is not a failure yet");
    Check(!state.Expire(300 + 9999) && state.Expire(300 + 10000) && !state.pending && state.failed,
          "a host that says yes but never shows the mode counts as failed");
  }
}

// Host đời cũ nhận lời trước khi driver đổi xong: chỉ bản tin màn hình sau đó mới cho biết kết quả. Thử mọi thứ
// tự của lời nhận, chế độ đúng, chế độ khác và màn hình khác; yêu cầu chỉ xong khi đã được nhận VÀ đúng chế độ.
void LateModeIsConfirmedByTheDisplayAlone() {
  enum Event { kAccept, kRefuse, kShown, kOther, kElsewhere };
  const auto apply = [](DisplayResolutionState& state, Event event) {
    auto reply = state.requested;
    auto elsewhere = Display({1280, 720});
    elsewhere.display_key = "display-b";
    switch (event) {
      case kAccept: reply.accepted = true; return state.Complete(reply, {Display({1920, 1080})});
      case kRefuse: reply.accepted = false; return state.Complete(reply, {Display({1920, 1080})});
      case kShown: return state.UpdateDisplays({Display({1280, 720})});
      case kOther: return state.UpdateDisplays({Display({1600, 900})});
      default: return state.UpdateDisplays({elsewhere});
    }
  };
  constexpr int kEvents = 5, kSteps = 4;
  for (const auto reason : {Reason::kPicked, Reason::kFitWindow}) {
    for (int order = 0; order < kEvents * kEvents * kEvents * kEvents; ++order) {
      DisplayResolutionState state;
      state.displays = {Display({1920, 1080})};
      state.Begin(Wish({1280, 720}, reason), 100);
      bool accepted = false, done = false, failed = false;
      int remembered = 0;
      for (int step = 0, rest = order; step < kSteps; ++step, rest /= kEvents) {
        const auto event = Event(rest % kEvents);
        const bool open = !done && !failed;
        if (open && event == kAccept) accepted = true;
        if (open && event == kRefuse) failed = true;
        if (open && accepted && event == kShown) done = true;
        remembered += apply(state, event).has_value();
        Check(state.pending == (!done && !failed) && state.failed == failed,
              "order " + std::to_string(order) + " step " + std::to_string(step) + ": wrong state of the request");
      }
      Check(remembered == (done && reason == Reason::kPicked),
            "order " + std::to_string(order) + ": the mode is remembered once, and only when the user picked it");
      state.Expire(100 + 10000);
      Check(!state.pending && state.failed == !done, "order " + std::to_string(order) + ": a request never ends");
    }
  }
}

// Người dùng chọn cố định đúng chế độ đang có, có khi do một viewer khác vừa đặt: host phải được báo, nếu không
// thì viewer kia rời đi là host trả màn hình về chế độ cũ. Lựa chọn đó vẫn được nhớ cho lần kết nối sau.
void PickingTheModeInUseReachesTheHost() {
  DisplayResolutionState state;
  state.displays = {Display({1280, 720})};
  Check(state.Begin(Wish({1280, 720}), 100) && state.requested.reason == Reason::kPicked,
        "the host is not told that the mode in use was picked");
  auto reply = state.requested;
  reply.accepted = true;
  const auto remembered = state.Complete(reply, {Display({1280, 720})});
  Check(remembered && remembered->resolution == DisplayResolution{1280, 720} && !state.failed,
        "the picked mode in use is not remembered");
}

// Host mới nhắc lại lý do, và tự chọn chế độ khi một viewer thôi dùng màn hình. Host cũ làm đúng điều được xin.
void HostThatTracksItsViewersIsRecognized() {
  for (const bool tracks : {false, true}) {
    DisplayResolutionState state;
    state.displays = {Display({1280, 720})};
    Check(state.Begin(Wish({1280, 720}, Reason::kFitWindow), 100), "a window that fits already is still announced");
    const auto answer = [&](DisplayResolution shown) {
      auto reply = state.requested;
      reply.accepted = true;
      if (!tracks) reply.reason = Reason::kPicked;
      Check(!state.Complete(reply, {Display(shown)}), "an automatic request is not remembered");
    };
    answer({1280, 720});
    Check(state.host_tracks_viewers == tracks && !state.failed, "the host is recognized by its answer");
    Check(state.Begin(Wish({1920, 1080}, Reason::kRelease), 200), "the display is given back");
    answer({1600, 900});  // chế độ của một viewer khác còn đang dùng màn hình
    Check(state.pending == !tracks && !state.failed, "another viewer that still uses the display is not a failure");
    Check(state.Expire(200 + 10000) == !tracks && state.failed == !tracks,
          "an older host that never gives the display back counts as failed");
    // Yêu cầu do người dùng chọn không nói gì về khả năng này.
    Check(state.Begin(Wish({1280, 720}), 300), "the user picks a mode");
    auto reply = state.requested;
    reply.accepted = true;
    state.Complete(reply, {Display({1280, 720})});
    Check(state.host_tracks_viewers == tracks, "a picked mode changes what is known about the host");
  }
}

// Màn hình ảo giữ nguyên kích thước desktop mà đổi mật độ điểm ảnh: vẫn là một yêu cầu, và host phải làm
// đúng cả số pixel thì mới coi là xong.
void PixelDensityIsPartOfTheRequest() {
  auto display = Display({1920, 1080});
  display.pixel_size = DisplayResolution{1920, 1080};
  display.custom_limit = DisplayResolution{3840, 2160};
  DisplayResolutionChange retina{0, "display-a", {1920, 1080}};
  retina.pixel_size = DisplayResolution{3840, 2160};
  retina.reason = Reason::kFitWindow;
  for (const bool obeyed : {false, true}) {
    DisplayResolutionState state;
    state.displays = {display};
    Check(state.Begin(retina, 100) && state.requested.pixel_size == retina.pixel_size,
          "another pixel density of the same size is a request");
    auto reply = state.requested;
    reply.accepted = true;
    auto after = display;
    if (obeyed) after.pixel_size = retina.pixel_size;
    state.Complete(reply, {after});
    Check(state.pending == !obeyed && !state.failed, "the pixels of the display decide whether the request worked");
    Check(state.Expire(100 + 10000) == !obeyed && state.failed == !obeyed, "another pixel density counts as failed");
  }
}
}  // namespace

int main() {
  const TemporaryDirectory directory;
  SwitchIsRememberedPerDevice(directory.path / "settings.json");
  DamagedSectionKeepsTheRest(directory.path / "damaged.json");
  OnlyFixedChoicesAreRemembered();
  LateModeIsConfirmedByTheDisplayAlone();
  PickingTheModeInUseReachesTheHost();
  HostThatTracksItsViewersIsRecognized();
  PixelDensityIsPartOfTheRequest();
  if (failures) return 1;
  std::puts("match_screen_settings_test passed");
}
