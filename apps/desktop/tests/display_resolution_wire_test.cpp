// Yêu cầu đổi độ phân giải trên đường truyền. "Match my screen" thêm lý do của yêu cầu; host và viewer bản cũ,
// bản upstream và app di động không biết trường đó, nên thông điệp của chúng không được đổi một byte nào.

#include <iostream>
#include <string>

#include <nlohmann/json.hpp>
#include <remote_action.h>

namespace {
using namespace crossdesk;
using nlohmann::json;
using Reason = DisplayResolutionReason;

int failures = 0;

void Check(bool ok, const std::string& what) {
  if (ok) return;
  ++failures;
  std::cerr << "FAIL: " << what << '\n';
}

// Thông điệp mà bản trước khi có lý do gửi đi, chép nguyên văn.
const std::string kOldRequest =
    R"({"display_resolution":{"accepted":false,"display_id":0,"display_key":"sample","height":1080,"request_id":7,"width":1920},"type":15})";
const std::string kOldStatus =
    R"({"display_resolution":{"accepted":true,"display_id":0,"display_key":"sample","height":1080,"request_id":7,"width":1920},)"
    R"("display_resolutions":[{"display_id":0,"display_key":"sample","height":1080,"modes":[{"height":1080,"width":1920},)"
    R"({"height":720,"width":1280}],"pixel_size":{"height":2160,"width":3840},"width":1920}],"type":16})";

RemoteAction Message(ControlType type, Reason reason) {
  RemoteAction action{};
  action.type = type;
  action.resolution_change = {0, "sample", {1920, 1080}, 7, type == ControlType::display_resolution_status, reason};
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
  const auto request = Message(ControlType::display_resolution, Reason::kPicked).to_json();
  const auto status = Message(ControlType::display_resolution_status, Reason::kPicked).to_json();
  Check(request == kOldRequest, "the request of the resolution menu changed: " + request);
  Check(status == kOldStatus, "the answer to a picked resolution changed: " + status);
  for (const auto& text : {kOldRequest, kOldStatus}) {
    RemoteAction read{};
    read.resolution_change.reason = Reason::kRelease;  // còn sót lại từ thông điệp trước
    Check(read.from_json(text) && read.resolution_change.reason == Reason::kPicked,
          "the message of an older peer is not read as a picked resolution");
  }
}

// Host cũ chỉ đọc các trường nó biết: bỏ lý do đi thì phần còn lại phải đúng là yêu cầu của bản cũ.
void AutomaticRequestsWorkOnOldHosts() {
  for (const auto reason : {Reason::kFitWindow, Reason::kRelease}) {
    for (const auto type : {ControlType::display_resolution, ControlType::display_resolution_status}) {
      const auto text = Message(type, reason).to_json();
      RemoteAction read{};
      Check(read.from_json(text) && read.resolution_change.reason == reason, "the reason is lost: " + text);
      auto seen = json::parse(text);
      Check(seen["display_resolution"].erase("reason") == 1, "the reason is not a field of its own: " + text);
      Check(seen.dump() == (type == ControlType::display_resolution ? kOldRequest : kOldStatus),
            "an older peer sees another message: " + seen.dump());
    }
  }
}

// Bản mới hơn nữa có thể có lý do khác: làm theo như một lựa chọn cố định, giống host cũ.
void UnknownReasonsCountAsPicked() {
  for (const std::string value : {"\"later\"", "\"\"", "null", "3", "[]", "{}"}) {
    auto request = json::parse(kOldRequest);
    request["display_resolution"]["reason"] = json::parse(value);
    RemoteAction read{};
    Check(read.from_json(request.dump()) && read.resolution_change.reason == Reason::kPicked,
          "a request with the reason " + value + " is refused or misread");
  }
}
}  // namespace

int main() {
  PickedResolutionsKeepTheOldMessages();
  AutomaticRequestsWorkOnOldHosts();
  UnknownReasonsCountAsPicked();
  if (failures) return 1;
  std::cout << "display_resolution_wire_test passed\n";
  return 0;
}
