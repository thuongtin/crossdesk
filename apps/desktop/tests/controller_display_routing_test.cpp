#include <algorithm>
#include <iostream>
#include <map>
#include <string>
#include <vector>

#include "gui/runtime/controller_display_routing.h"

// Phía host khi nhiều controller xem các màn hình khác nhau (upstream 90eee20c): màn hình khóa của Windows
// phải tới mọi ảnh đang xem, và người đang xem một màn hình vừa biến mất phải được chuyển sang màn hình mà
// luồng chính đang chụp thay vì đứng hình, rồi quay về khi màn hình đó chụp được lại. Controllers giống GuiRuntime::ControllerDisplays (runtime_state.h);
// cổng display-routing-wiring giữ việc host thật sự dùng các hàm này.

namespace {

namespace routing = crossdesk::controller_display_routing;

struct Controller {
  int main_slot = 0;
  std::vector<int> windows;  // Đã sắp xếp, như remote_action.cpp gửi lên.
  int vanished_slot = -1;

  bool Wants(int slot) const {
    return main_slot == slot || std::binary_search(windows.begin(), windows.end(), slot);
  }
};
using Controllers = std::map<std::string, Controller>;

bool Expect(bool condition, const char* what) {
  if (!condition) std::cerr << "FAILED: " << what << "\n";
  return condition;
}

std::vector<std::string> Describe(const std::vector<routing::Delivery>& deliveries) {
  std::vector<std::string> out;
  for (const auto& delivery : deliveries) out.push_back(delivery.remote_id + ":" + std::to_string(delivery.slot));
  std::sort(out.begin(), out.end());
  return out;
}

bool DeliveryExamples() {
  bool ok = true;
  const Controllers controllers{
      {"a", {0, {}}},       // Xem màn hình mà luồng chính đang chụp.
      {"b", {1, {}}},       // Xem màn hình khác qua bản chụp riêng.
      {"c", {1, {0}}},      // Ảnh chính ở màn hình 2, cửa sổ riêng ở màn hình 1.
      {"d", {2, {1, 3}}},   // Cửa sổ riêng ở màn hình 4, host chỉ đăng ký 3 luồng.
  };
  ok &= Expect(Describe(routing::PrimaryDeliveries(controllers, 0, false, 3)) ==
                   std::vector<std::string>{"a:0", "c:0"},
               "the primary feed reaches someone who does not watch its display");
  ok &= Expect(Describe(routing::PrimaryDeliveries(controllers, 0, true, 3)) ==
                   std::vector<std::string>{"a:0", "b:1", "c:0", "c:1", "d:1", "d:2"},
               "a view on another display stays on its last frame while the host is locked");
  ok &= Expect(routing::PrimaryDeliveries(Controllers{{"e", {1, {1}}}}, 0, true, 3).size() == 1,
               "the lock screen is sent twice on one stream");
  ok &= Expect(routing::PrimaryDeliveries(Controllers{{"f", {5, {}}}}, 0, true, 3).empty(),
               "the lock screen is sent on a stream the connection never registered");
  ok &= Expect(routing::PointerDisplay(2, 0, true) == 0,
               "the pointer misses the password box that the viewer sees on the lock screen");
  ok &= Expect(routing::PointerDisplay(2, 0, false) == 2,
               "the pointer leaves the display the viewer chose outside the lock screen");
  return ok;
}

bool VanishedExamples() {
  bool ok = true;
  // Màn hình 2 đã được rút: còn slot nhưng kích thước 0 (X11) hoặc ngoài danh sách.
  std::vector<bool> present{true, false, true};
  const auto available = [&](int slot) {
    return slot >= 0 && size_t(slot) < present.size() && present[size_t(slot)];
  };
  Controllers controllers{{"a", {0, {}}}, {"b", {1, {2}}}, {"c", {2, {}}}, {"d", {7, {}}}};
  ok &= Expect(routing::VanishedMainViews(controllers, 0, available) == std::vector<std::string>{"b", "d"},
               "a view of a removed display is not noticed");
  const auto moved = routing::MoveVanishedMainViews(controllers, 0, available);
  ok &= Expect(moved == std::vector<std::string>{"b", "d"}, "the moved views are not reported");
  ok &= Expect(controllers.at("b").main_slot == 0 && controllers.at("d").main_slot == 0,
               "a view of a removed display stays frozen on its last frame");
  ok &= Expect(controllers.at("b").windows == std::vector<int>{2},
               "moving the main view closes a detached window");
  ok &= Expect(controllers.at("a").main_slot == 0 && controllers.at("c").main_slot == 2,
               "a view of a display that is still there is moved");
  ok &= Expect(routing::VanishedMainViews(controllers, 0, available).empty(),
               "the same views are moved again on every tick");
  ok &= Expect(controllers.at("b").vanished_slot == 1 && controllers.at("d").vanished_slot == 7 &&
                   controllers.at("a").vanished_slot < 0 && controllers.at("c").vanished_slot < 0,
               "the display a moved view had chosen is forgotten");
  ok &= Expect(routing::ReturnedMainViews(controllers, available).empty(),
               "a view goes back to a display that is still gone");

  // Màn hình 2 chụp được lại (cắm lại cáp, hoặc Windows khôi phục danh sách sau chế độ riêng tư).
  present = {true, true, true};
  ok &= Expect(Describe(routing::ReturnMainViews(controllers, available)) == std::vector<std::string>{"b:1"},
               "a view does not go back to its display once it can be captured again");
  ok &= Expect(controllers.at("b").main_slot == 1 && controllers.at("b").vanished_slot < 0,
               "a view that went back keeps waiting for its display");
  ok &= Expect(controllers.at("d").main_slot == 0 && controllers.at("d").vanished_slot == 7,
               "a view gives up on a display that is still gone");
  ok &= Expect(routing::ReturnedMainViews(controllers, available).empty(),
               "the same view goes back again on every tick");

  // Màn hình biến mất hai lần liên tiếp: lần chuyển thứ hai không được ghi đè màn hình người xem đã chọn.
  present = {true, true, false};
  Controllers twice{{"e", {2, {}}}};
  routing::MoveVanishedMainViews(twice, 1, available);
  present = {true, false, false};
  routing::MoveVanishedMainViews(twice, 0, available);
  ok &= Expect(twice.at("e").main_slot == 0 && twice.at("e").vanished_slot == 2,
               "a second move replaces the display the viewer had chosen");

  // Mọi màn hình cùng tắt: không có chỗ nào tốt hơn, giữ nguyên lựa chọn để màn hình quay lại thì chạy tiếp.
  present = {false, false, false};
  Controllers dark{{"a", {0, {}}}, {"b", {1, {}}}};
  ok &= Expect(routing::MoveVanishedMainViews(dark, 0, available).empty() && dark.at("b").main_slot == 1,
               "a choice is thrown away while every display is off");
  return ok;
}

}  // namespace

int main() {
  bool ok = DeliveryExamples();
  ok &= VanishedExamples();
  if (!ok) return 1;
  std::cout << "controller_display_routing_test passed\n";
  return 0;
}
