#include <algorithm>
#include <iostream>
#include <map>
#include <string>
#include <vector>

#include "gui/runtime/controller_display_routing.h"

// Phía host khi nhiều controller xem các màn hình khác nhau (upstream 90eee20c): màn hình khóa của Windows
// phải tới mọi ảnh đang xem, và ảnh đang xem một màn hình không chụp riêng được (rút cáp, tắt màn hình, chế
// độ riêng tư của Windows) phải nhận luồng chính trên đúng luồng của nó thay vì đứng hình, mà không đổi lựa
// chọn của ai. Controllers giống GuiRuntime::ControllerDisplays (runtime_state.h); cổng
// display-routing-wiring giữ việc host thật sự dùng các hàm này.

namespace {

namespace routing = crossdesk::controller_display_routing;

struct Controller {
  int main_slot = 0;
  std::vector<int> windows;  // Đã sắp xếp, như remote_action.cpp gửi lên.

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
  const auto everything = [](int) { return true; };
  const Controllers controllers{
      {"a", {0, {}}},       // Xem màn hình mà luồng chính đang chụp.
      {"b", {1, {}}},       // Xem màn hình khác qua bản chụp riêng.
      {"c", {1, {0}}},      // Ảnh chính ở màn hình 2, cửa sổ riêng ở màn hình 1.
      {"d", {2, {1, 3}}},   // Cửa sổ riêng ở màn hình 4, host chỉ đăng ký 3 luồng.
  };
  ok &= Expect(Describe(routing::PrimaryDeliveries(controllers, 0, false, 3, everything)) ==
                   std::vector<std::string>{"a:0", "c:0"},
               "the primary feed reaches someone who does not watch its display");
  ok &= Expect(Describe(routing::PrimaryDeliveries(controllers, 0, true, 3, everything)) ==
                   std::vector<std::string>{"a:0", "b:1", "c:0", "c:1", "d:1", "d:2"},
               "a view on another display stays on its last frame while the host is locked");
  ok &= Expect(routing::PrimaryDeliveries(Controllers{{"e", {1, {1}}}}, 0, true, 3, everything).size() == 1,
               "the lock screen is sent twice on one stream");
  ok &= Expect(routing::PrimaryDeliveries(Controllers{{"f", {5, {}}}}, 0, true, 3, everything).empty(),
               "the lock screen is sent on a stream the connection never registered");
  ok &= Expect(routing::PointerDisplay(2, 0, true, everything) == 0,
               "the pointer misses the password box that the viewer sees on the lock screen");
  ok &= Expect(routing::PointerDisplay(2, 0, false, everything) == 2,
               "the pointer leaves the display the viewer chose outside the lock screen");
  return ok;
}

bool UncapturableExamples() {
  bool ok = true;
  // Màn hình 2 không chụp riêng được (rút cáp, hoặc Windows đang ở chế độ riêng tư), luồng chính chụp màn
  // hình 1. Mặt nạ giống SessionDeviceManager::RefreshCapturableDisplays: bit 1 tắt.
  const uint64_t mask = ~(uint64_t{1} << 1);
  const auto capturable = [&](int slot) { return routing::Capturable(mask, slot); };
  ok &= Expect(routing::Capturable(mask, 0) && !routing::Capturable(mask, 1) && routing::Capturable(mask, 2),
               "a display slot reads the wrong bit of the capturable mask");
  ok &= Expect(routing::Capturable(0, -1) && routing::Capturable(0, 64),
               "a slot outside the mask is treated as gone");
  const Controllers controllers{
      {"a", {0, {}}},      // Xem màn hình chính.
      {"b", {1, {2}}},     // Ảnh chính ở màn hình đã mất, cửa sổ riêng ở màn hình 3 vẫn chụp được.
      {"c", {2, {1}}},     // Cửa sổ riêng ở màn hình đã mất.
      {"d", {2, {}}},      // Màn hình 3 vẫn chụp được: không nhận gì từ luồng chính.
  };
  ok &= Expect(Describe(routing::PrimaryDeliveries(controllers, 0, false, 3, capturable)) ==
                   std::vector<std::string>{"a:0", "b:1", "c:1"},
               "a view of a display that cannot be captured stays frozen on its last frame");
  // Luồng chính gửi trên đúng luồng của ảnh: phía người xem chỉ nhận khung của màn hình đang hiện hoặc của
  // cửa sổ riêng, nên gửi trên luồng của màn hình chính sẽ bị bỏ khi họ đang mở cửa sổ riêng.
  for (const auto& delivery : routing::PrimaryDeliveries(controllers, 0, false, 3, capturable))
    ok &= Expect(delivery.remote_id == "a" || delivery.slot == 1,
                 "the primary feed reaches a frozen view on a stream that view does not show");
  ok &= Expect(routing::PointerDisplay(1, 0, false, capturable) == 0,
               "the pointer aims at a display that cannot be captured instead of the one the viewer sees");
  ok &= Expect(routing::PointerDisplay(2, 0, false, capturable) == 2,
               "the pointer leaves a display that can still be captured");
  // Màn hình chính chụp được lại: không ai bị đổi lựa chọn, nên ảnh tự về màn hình người xem đã chọn.
  ok &= Expect(Describe(routing::PrimaryDeliveries(controllers, 0, false, 3, [](int) { return true; })) ==
                   std::vector<std::string>{"a:0"},
               "a view keeps the primary feed after its display can be captured again");
  // Mọi bản chụp riêng dừng (chế độ riêng tư): mọi ảnh của màn hình khác nhận màn hình ảo của luồng chính.
  ok &= Expect(Describe(routing::PrimaryDeliveries(controllers, 0, false, 3, [](int slot) { return slot == 0; })) ==
                   std::vector<std::string>{"a:0", "b:1", "b:2", "c:1", "c:2", "d:2"},
               "a view stays frozen while privacy mode stops every separate capture");
  return ok;
}

}  // namespace

int main() {
  bool ok = DeliveryExamples();
  ok &= UncapturableExamples();
  if (!ok) return 1;
  std::cout << "controller_display_routing_test passed\n";
  return 0;
}
