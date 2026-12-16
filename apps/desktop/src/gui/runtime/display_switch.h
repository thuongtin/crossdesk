#ifndef CROSSDESK_GUI_RUNTIME_DISPLAY_SWITCH_H_
#define CROSSDESK_GUI_RUNTIME_DISPLAY_SWITCH_H_

#include <algorithm>
#include <vector>

namespace crossdesk::display_switch {

// Các màn hình viewer xin host gửi thành luồng riêng: mỗi cửa sổ màn hình riêng đang hiện một luồng, và cả
// màn hình của tab chính. Luồng chính của host có thể đang chiếu đúng màn hình của một cửa sổ riêng (viewer
// khác vừa chọn nó), khi đó khung của nó vào cửa sổ riêng, nên không xin thì tab chính đứng hình. Cửa sổ
// riêng đã thu nhỏ vẫn nhận khung của màn hình nó, nên phải tính theo việc còn cửa sổ riêng nào mở (detached)
// chứ không theo việc có cái nào đang hiện. Host tự bỏ qua màn hình mà luồng chính đang chiếu, nên bình
// thường không tốn thêm gì. visible phải được sắp xếp tăng dần.
inline std::vector<int> Subscriptions(std::vector<int> visible, bool detached, int selected, int count,
                                      bool main_visible) {
  if (detached && main_visible && selected >= 0 && selected < count) {
    const auto at = std::lower_bound(visible.begin(), visible.end(), selected);
    if (at == visible.end() || *at != selected) visible.insert(at, selected);
  }
  return visible;
}

}  // namespace crossdesk::display_switch

#endif
