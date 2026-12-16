#ifndef CROSSDESK_GUI_RUNTIME_CONTROLLER_DISPLAY_ROUTING_H_
#define CROSSDESK_GUI_RUNTIME_CONTROLLER_DISPLAY_ROUTING_H_

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// Phía host: màn hình mà từng controller đang xem (GuiRuntime::ControllerDisplays, upstream 90eee20c).
// Luồng chính chụp màn hình selected_display_; người xem màn hình khác nhận khung từ bản chụp riêng
// (display_window_capture.cpp). Các tình huống ở PrimaryDeliveries làm bản chụp riêng dừng trong khi lựa
// chọn của controller vẫn trỏ vào nó, nên ảnh đứng ở khung cuối. Phần quyết định nằm ở đây để test được
// (controller_display_routing_test), Subscriptions là map từ ID controller tới ControllerDisplays.
namespace crossdesk::controller_display_routing {

// Một khung của luồng chính gửi cho remote_id trên luồng của màn hình slot.
struct Delivery {
  std::string remote_id;
  int slot = 0;
};

// Màn hình nào chụp riêng được, mỗi slot một bit (SessionDeviceManager::RefreshCapturableDisplays). Slot
// ngoài 64 bit đó không có luồng nào, coi như chụp được để không đổi gì.
inline bool Capturable(uint64_t capturable, int slot) {
  return slot < 0 || slot >= 64 || ((capturable >> slot) & 1) != 0;
}

// Ai nhận khung của luồng chính đang chụp màn hình primary. Bình thường chỉ người đang xem chính màn hình
// đó. Một ảnh (ảnh chính hoặc cửa sổ riêng) đang xem màn hình khác thì sống nhờ bản chụp riêng của màn hình
// đó, và bản chụp riêng dừng khi:
// - Windows đang ở màn hình khóa (secure desktop): mọi bản chụp riêng đều dừng;
// - màn hình đó không chụp được (available(slot) sai): rút cáp, tắt màn hình, hoặc Windows ở chế độ riêng
//   tư (màn hình ảo chiếm luồng chính, handle của các màn hình thật bị xoá tạm thời).
// Những ảnh đó nhận khung của luồng chính trên đúng luồng của nó, thay vì đứng ở khung cuối. Lựa chọn của
// từng người giữ nguyên, không ai bị chuyển sang luồng khác: phía người xem chỉ nhận khung của màn hình đang
// hiện hoặc của cửa sổ riêng (DisplayWindowFrames), và màn hình chụp được lại thì bản chụp riêng tự chạy tiếp.
// available(slot) trùng điều kiện mà UpdateDisplayCaptures dùng để bỏ bản chụp riêng. stream_count là số
// luồng đã đăng ký với kết nối, slot ngoài số đó không có luồng để gửi.
template <typename Subscriptions, typename Available>
std::vector<Delivery> PrimaryDeliveries(const Subscriptions& subscriptions, int primary, bool secure_desktop,
                                        size_t stream_count, const Available& available) {
  std::vector<Delivery> deliveries;
  for (const auto& [id, sub] : subscriptions) {
    if (sub.Wants(primary)) deliveries.push_back({id, primary});
    const auto add = [&](int slot) {
      if (slot == primary || slot < 0 || size_t(slot) >= stream_count) return;
      if (!secure_desktop && available(slot)) return;
      for (const auto& delivery : deliveries)
        if (delivery.remote_id == id && delivery.slot == slot) return;
      deliveries.push_back({id, slot});
    };
    add(sub.main_slot);
    for (int slot : sub.windows) add(slot);
  }
  return deliveries;
}

// Chuột rơi vào màn hình nào. Lúc đang gửi khung của luồng chính thay cho màn hình người xem chọn (màn hình
// khóa, hoặc màn hình đó không chụp được), thứ họ thấy là màn hình chính, nên chuột cũng phải rơi vào đó.
template <typename Available>
int PointerDisplay(int display, int primary, bool secure_desktop, const Available& available) {
  return secure_desktop || !available(display) ? primary : display;
}

}  // namespace crossdesk::controller_display_routing

#endif
