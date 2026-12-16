#ifndef CROSSDESK_GUI_RUNTIME_CONTROLLER_DISPLAY_ROUTING_H_
#define CROSSDESK_GUI_RUNTIME_CONTROLLER_DISPLAY_ROUTING_H_

#include <cstddef>
#include <string>
#include <vector>

// Phía host: màn hình mà từng controller đang xem (GuiRuntime::ControllerDisplays, upstream 90eee20c).
// Luồng chính chụp màn hình selected_display_; người xem màn hình khác nhận khung từ bản chụp riêng
// (display_window_capture.cpp). Hai tình huống dưới đây làm bản chụp riêng dừng trong khi lựa chọn của
// controller vẫn trỏ vào nó, nên ảnh đứng ở khung cuối. Phần quyết định nằm ở đây để test được
// (controller_display_routing_test), Subscriptions là map từ ID controller tới ControllerDisplays.
namespace crossdesk::controller_display_routing {

// Một khung của luồng chính gửi cho remote_id trên luồng của màn hình slot.
struct Delivery {
  std::string remote_id;
  int slot = 0;
};

// Ai nhận khung của luồng chính đang chụp màn hình primary. Bình thường chỉ người đang xem chính màn hình
// đó. Khi Windows đang ở màn hình khóa (secure desktop), mọi bản chụp riêng đều dừng, nên mọi ảnh đang xem
// màn hình khác (ảnh chính và cửa sổ riêng) cũng nhận màn hình khóa trên đúng luồng của nó, thay vì đứng ở
// khung trước khi khóa. Lựa chọn của từng người giữ nguyên: mở khóa xong ai về đúng màn hình nấy.
// stream_count là số luồng đã đăng ký với kết nối, slot ngoài số đó không có luồng để gửi.
template <typename Subscriptions>
std::vector<Delivery> PrimaryDeliveries(const Subscriptions& subscriptions, int primary,
                                        bool secure_desktop, size_t stream_count) {
  std::vector<Delivery> deliveries;
  for (const auto& [id, sub] : subscriptions) {
    if (sub.Wants(primary)) deliveries.push_back({id, primary});
    if (!secure_desktop) continue;
    const auto add = [&](int slot) {
      if (slot == primary || slot < 0 || size_t(slot) >= stream_count) return;
      for (const auto& delivery : deliveries)
        if (delivery.remote_id == id && delivery.slot == slot) return;
      deliveries.push_back({id, slot});
    };
    add(sub.main_slot);
    for (int slot : sub.windows) add(slot);
  }
  return deliveries;
}

// Chuột rơi vào màn hình nào. Lúc đang gửi màn hình khóa thay cho màn hình người xem chọn, thứ họ thấy là
// màn hình chính (nơi có ô nhập mật khẩu), nên chuột cũng phải rơi vào đó.
inline int PointerDisplay(int display, int primary, bool secure_desktop) {
  return secure_desktop ? primary : display;
}

// Ảnh chính của controller đang xem một màn hình đã biến mất (rút cáp, tắt màn hình): host bỏ bản chụp
// riêng của nó, nên ảnh đứng ở khung cuối và chuột vẫn nhắm vào màn hình không còn nữa. Những người đó
// chuyển sang màn hình mà luồng chính đang chụp. Không chuyển ai khi chính màn hình đó cũng không dùng được
// (mọi màn hình cùng tắt): lúc đó không có chỗ nào tốt hơn, và màn hình quay lại thì ảnh tự chạy tiếp.
// available(slot) cho biết màn hình còn chụp được không, trùng điều kiện mà UpdateDisplayCaptures dùng để
// bỏ bản chụp riêng.
template <typename Subscriptions, typename Available>
std::vector<std::string> VanishedMainViews(const Subscriptions& subscriptions, int primary,
                                           const Available& available) {
  std::vector<std::string> ids;
  if (!available(primary)) return ids;
  for (const auto& [id, sub] : subscriptions)
    if (sub.main_slot != primary && !available(sub.main_slot)) ids.push_back(id);
  return ids;
}

// Chuyển ảnh chính của những người ở trên sang primary, trả về ai đã được chuyển (cần xin khung khóa mới
// của luồng chính). Màn hình họ đã chọn được nhớ trong vanished_slot để ReturnMainViews đưa họ về. Gọi dưới
// khóa ghi; VanishedMainViews dưới khóa đọc cho biết có cần khóa ghi không.
template <typename Subscriptions, typename Available>
std::vector<std::string> MoveVanishedMainViews(Subscriptions& subscriptions, int primary,
                                               const Available& available) {
  auto ids = VanishedMainViews(subscriptions, primary, available);
  for (const auto& id : ids) {
    auto& sub = subscriptions.at(id);
    if (sub.vanished_slot < 0) sub.vanished_slot = sub.main_slot;
    sub.main_slot = primary;
  }
  return ids;
}

// Ảnh chính đã bị chuyển đi ở trên quay về màn hình người xem đã chọn khi màn hình đó chụp được lại: cắm
// lại cáp, bật lại màn hình, hoặc Windows khôi phục danh sách màn hình sau chế độ riêng tư (có một lúc trạng
// thái riêng tư đã tắt mà danh sách chưa kịp khôi phục, màn hình trông như đã biến mất). Không có bước này
// thì một lần màn hình vắng tạm thời cũng xoá mất lựa chọn của người xem.
template <typename Subscriptions, typename Available>
std::vector<Delivery> ReturnedMainViews(const Subscriptions& subscriptions, const Available& available) {
  std::vector<Delivery> views;
  for (const auto& [id, sub] : subscriptions)
    if (sub.vanished_slot >= 0 && available(sub.vanished_slot)) views.push_back({id, sub.vanished_slot});
  return views;
}

// Đưa những ảnh chính ở trên về lại màn hình của họ, trả về ai về màn hình nào (cần xin khung khóa mới của
// luồng đó). Gọi dưới khóa ghi, trước MoveVanishedMainViews.
template <typename Subscriptions, typename Available>
std::vector<Delivery> ReturnMainViews(Subscriptions& subscriptions, const Available& available) {
  auto views = ReturnedMainViews(subscriptions, available);
  for (const auto& view : views) {
    auto& sub = subscriptions.at(view.remote_id);
    sub.main_slot = view.slot;
    sub.vanished_slot = -1;
  }
  return views;
}

}  // namespace crossdesk::controller_display_routing

#endif
