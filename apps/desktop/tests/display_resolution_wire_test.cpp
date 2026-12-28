// Yêu cầu đổi độ phân giải trên đường truyền. "Match window" và chỉnh tỉ lệ thêm vài trường tuỳ chọn; một lựa chọn
// cố định không cần trường nào trong đó, nên thông điệp của nó không được đổi một byte nào với bản cũ.

#include <iostream>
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

// Thông điệp mà bản trước khi có "Match window" gửi đi, chép nguyên văn.
const std::string kOldRequest =
    R"({"display_resolution":{"accepted":false,"display_id":0,"display_key":"sample","height":1080,"request_id":7,"width":1920},"type":15})";
const std::string kOldStatus =
    R"({"display_resolution":{"accepted":true,"display_id":0,"display_key":"sample","height":1080,"request_id":7,"width":1920},)"
    R"("display_resolutions":[{"display_id":0,"display_key":"sample","height":1080,"modes":[{"height":1080,"width":1920},)"
    R"({"height":720,"width":1280}],"pixel_size":{"height":2160,"width":3840},"width":1920}],"type":16})";

RemoteAction Message(ControlType type) {
  RemoteAction action{};
  action.type = type;
  auto& change = action.resolution_change;
  change.display_key = "sample";
  change.resolution = {1920, 1080};
  change.request_id = 7;
  change.accepted = type == ControlType::display_resolution_status;
  if (type == ControlType::display_resolution) return action;
  DisplayResolutionInfo display;
  display.display_key = "sample";
  display.current = {1920, 1080};
  display.modes = {{1920, 1080}, {1280, 720}};
  display.pixel_size = DisplayResolution{3840, 2160};
  action.display_resolutions = {display};
  return action;
}

void PickedResolutionsKeepTheOldMessages() {
  const auto request = Message(ControlType::display_resolution).to_json();
  const auto status = Message(ControlType::display_resolution_status).to_json();
  Check(request == kOldRequest, "the request of the resolution menu changed: " + request);
  Check(status == kOldStatus, "the answer to a picked resolution changed: " + status);
  for (const auto& text : {kOldRequest, kOldStatus}) {
    RemoteAction read{};
    read.resolution_change.virtual_follow = true;  // còn sót lại từ thông điệp trước
    read.resolution_change.viewport_scale = 2;
    Check(read.from_json(text), "the message of an older peer is refused");
    const auto& change = read.resolution_change;
    Check(!change.virtual_follow && !change.viewport_scale && !change.scale_percent &&
              change.resolution == DisplayResolution{1920, 1080},
          "the message of an older peer is not read as a picked resolution");
  }
}

// Bản cũ chỉ đọc các trường nó biết: bỏ trường mới đi thì phần còn lại phải đúng là yêu cầu của bản cũ.
void WindowRequestsOnlyAddFields() {
  auto action = Message(ControlType::display_resolution);
  action.resolution_change.virtual_follow = true;
  action.resolution_change.viewport_scale = 2;
  const auto text = action.to_json();
  RemoteAction read{};
  Check(read.from_json(text) && read.resolution_change.virtual_follow && read.resolution_change.viewport_scale == 2,
        "a request that follows the window is lost: " + text);
  auto seen = json::parse(text);
  auto& fields = seen["display_resolution"];
  Check(fields.erase("virtual_follow") == 1 && fields.erase("viewport_scale") == 1,
        "following the window has no fields of its own: " + text);
  Check(seen.dump() == kOldRequest, "an older peer sees another message: " + seen.dump());
}
}  // namespace

int main() {
  PickedResolutionsKeepTheOldMessages();
  WindowRequestsOnlyAddFields();
  if (failures) return 1;
  std::cout << "display_resolution_wire_test passed\n";
  return 0;
}
