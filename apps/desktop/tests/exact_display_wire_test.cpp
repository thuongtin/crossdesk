// Kích thước bất kỳ của màn hình ảo trên đường truyền: hai trường mới (custom_limit của host, pixel_size của
// yêu cầu) chỉ xuất hiện khi host có khả năng đó, nên phiên với bản cũ không đổi một byte nào.

#include <iostream>
#include <optional>
#include <random>
#include <string>

#include <nlohmann/json.hpp>
#include <remote_action.h>

namespace {
using namespace crossdesk;
using nlohmann::json;

int failures = 0;

void Check(bool ok, const std::string& what) {
  if (ok) return;
  ++failures;
  std::cerr << "FAIL: " << what << '\n';
}

// Thông điệp như bản trước khi có kích thước bất kỳ gửi đi, chép nguyên văn.
const std::string kOldRequest =
    R"({"display_resolution":{"accepted":false,"display_id":0,"display_key":"sample","height":1080,"request_id":7,"width":1920},"type":15})";
const std::string kOldStatus =
    R"({"display_resolution":{"accepted":true,"display_id":0,"display_key":"sample","height":1080,"request_id":7,"width":1920},)"
    R"("display_resolutions":[{"display_id":0,"display_key":"sample","height":1080,"modes":[{"height":1080,"width":1920},)"
    R"({"height":720,"width":1280}],"pixel_size":{"height":2160,"width":3840},"width":1920}],"type":16})";

RemoteAction Request() {
  RemoteAction action{};
  action.type = ControlType::display_resolution;
  action.resolution_change = {0, "sample", {1920, 1080}, 7};
  return action;
}

RemoteAction Status() {
  auto action = Request();
  action.type = ControlType::display_resolution_status;
  action.resolution_change.accepted = true;
  DisplayResolutionInfo display;
  display.display_key = "sample";
  display.current = {1920, 1080};
  display.modes = {{1920, 1080}, {1280, 720}};
  display.pixel_size = DisplayResolution{3840, 2160};
  action.display_resolutions = {display};
  return action;
}

void OldPeersSeeTheSameBytes() {
  Check(Request().to_json() == kOldRequest, "a request without pixels changed: " + Request().to_json());
  Check(Status().to_json() == kOldStatus, "the answer of a host without custom modes changed: " + Status().to_json());
  RemoteAction read{};
  Check(read.from_json(kOldRequest) && !read.resolution_change.pixel_size &&
            read.resolution_change.resolution == DisplayResolution{1920, 1080},
        "the request of an older viewer is not read");
  Check(read.from_json(kOldStatus) && read.display_resolutions.size() == 1 &&
            !read.display_resolutions[0].custom_limit && !read.resolution_change.pixel_size,
        "the answer of an older host is not read");
  const auto& display = read.display_resolutions[0];
  Check(!SupportsCustomResolution(display, {1440, 900}, {1440, 900}), "an older host was credited with custom modes");
  // Trường lạ của một bản mới hơn nữa không làm hỏng thông điệp.
  auto later = json::parse(kOldStatus);
  later["display_resolutions"][0]["later"] = {{"width", 1}};
  Check(read.from_json(later.dump()), "an unknown field breaks the message");
}

void NewFieldsSurviveTheTrip(unsigned seed) {
  std::mt19937 random(seed);
  const auto pick = [&](int least, int most) { return least + int(random() % unsigned(most - least + 1)); };
  const auto size = [&] { return DisplayResolution{pick(1, 32768), pick(1, 32768)}; };
  auto action = Status();
  auto& display = action.display_resolutions[0];
  if (pick(0, 1)) display.custom_limit = size();
  if (pick(0, 1)) display.pixel_size.reset();
  if (pick(0, 1)) action.resolution_change.pixel_size = size();
  RemoteAction read{};
  const auto text = action.to_json();
  Check(read.from_json(text), "seed " + std::to_string(seed) + ": not read back: " + text);
  Check(read.display_resolutions == action.display_resolutions &&
            read.resolution_change.pixel_size == action.resolution_change.pixel_size,
        "seed " + std::to_string(seed) + ": changed on the way: " + text);
}

void DamagedFieldsAreRefused() {
  for (const std::string value : {"null", "3", "[]", "{}", R"({"width":0,"height":600})", R"({"width":1024})",
                                  R"({"width":40000,"height":600})", R"({"width":"1024","height":600})"}) {
    auto request = json::parse(kOldRequest);
    request["display_resolution"]["pixel_size"] = json::parse(value);
    auto status = json::parse(kOldStatus);
    status["display_resolutions"][0]["custom_limit"] = json::parse(value);
    RemoteAction read{};
    Check(!read.from_json(request.dump()), "read a request with the pixels " + value);
    Check(!read.from_json(status.dump()), "read a host with the limit " + value);
  }
  auto action = Request();
  action.resolution_change.pixel_size = DisplayResolution{0, 600};
  Check(action.to_json().empty(), "wrote a request with invalid pixels");
}

// Host kiểm yêu cầu bằng đúng hàm này, trước khi đụng tới màn hình.
void HostRefusesWhatItCannotBuild() {
  DisplayResolutionInfo display;
  display.display_key = "sample";
  display.current = {1920, 1080};
  display.modes = {{1920, 1080}, {1280, 720}};
  display.pixel_size = DisplayResolution{1920, 1080};
  const auto supports = [&](DisplayResolution size, std::optional<DisplayResolution> pixels) {
    return SupportsDisplayResolution(display, {0, "sample", size, 1, false, DisplayResolutionReason::kPicked, pixels});
  };
  Check(!supports({1440, 900}, DisplayResolution{1440, 900}), "a display without custom modes took one");
  display.custom_limit = DisplayResolution{3840, 2160};
  Check(supports({1280, 720}, std::nullopt) && !supports({1440, 900}, std::nullopt), "listed modes changed");
  Check(supports({1440, 900}, DisplayResolution{1440, 900}), "refused a custom size");
  Check(supports({1512, 982}, DisplayResolution{3024, 1964}), "refused a custom Retina size");
  Check(supports({1080, 1920}, DisplayResolution{1080, 1920}), "refused a portrait size");
  for (const auto& [size, pixels] : {std::pair<DisplayResolution, DisplayResolution>
           {{2560, 1440}, {5120, 2880}},   // quá giới hạn
           {{3848, 2160}, {3848, 2160}},
           {{1080, 2400}, {1080, 2400}},
           {{1440, 900}, {2160, 1350}},    // mật độ 1.5
           {{1440, 900}, {2880, 900}},     // pixel không vuông
           {{1000, 700}, {3000, 2100}},    // 3x
           {{1280, 800}, {640, 400}},      // ít pixel hơn điểm
           {{800, 600}, {1600, 1200}},     // desktop quá nhỏ
           {{1024, 590}, {1024, 590}}})
    Check(!supports(size, pixels), "took the custom size " + std::to_string(size.width) + "x" + std::to_string(size.height));
  // Kích thước có trong danh sách không làm cho số pixel kèm theo thành hợp lệ.
  Check(supports({1920, 1080}, DisplayResolution{1920, 1080}) && supports({1920, 1080}, DisplayResolution{3840, 2160}),
        "refused a listed size at 1x or 2x");
  for (const auto& pixels : {DisplayResolution{32768, 32768}, DisplayResolution{5760, 3240}, DisplayResolution{2880, 1620},
                             DisplayResolution{1920, 2160}, DisplayResolution{960, 540}})
    Check(!supports({1920, 1080}, pixels),
          "took a listed size with " + std::to_string(pixels.width) + "x" + std::to_string(pixels.height) + " pixels");
  auto other = display;
  other.display_key = "another";
  Check(!SupportsDisplayResolution(other, {0, "sample", {1440, 900}, 1, false, DisplayResolutionReason::kPicked,
                                                 DisplayResolution{1440, 900}}),
        "a custom size reached another display");
}
}  // namespace

int main() {
  OldPeersSeeTheSameBytes();
  for (unsigned seed = 1; seed <= 2000 && failures < 5; ++seed) NewFieldsSurviveTheTrip(seed);
  DamagedFieldsAreRefused();
  HostRefusesWhatItCannotBuild();
  if (failures) return 1;
  std::cout << "exact_display_wire_test passed\n";
  return 0;
}
