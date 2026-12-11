// Do fork sở hữu: đăng ký font icon (Font Awesome) trước khi tạo cửa sổ Slint
// đầu tiên. GuiApplication và các test bố cục Slint dùng chung hàm này để test
// dựng cửa sổ theo đúng thứ tự của ứng dụng.

#ifndef _ICON_FONT_REGISTRATION_H_
#define _ICON_FONT_REGISTRATION_H_

#include <cstddef>
#include <cstdint>
#include <optional>

#include <slint.h>

namespace crossdesk::icon_font {

// Slint đo chữ của component ngay trong create() (để tính ràng buộc kích thước
// cửa sổ) và không đo lại khi một font được đăng ký sau đó. Từ v1.7.10,
// WorkbenchButton lấy bề rộng icon từ glyph.preferred-width, nên một cửa sổ tạo
// trước khi đăng ký Font Awesome giữ bề rộng icon đo bằng font dự phòng và cắt mất
// icon: nút More, con mắt của ô mật khẩu, cây bút. Kho font của Slint dùng chung
// cho cả tiến trình, nên đăng ký một lần qua một component tạm rồi bỏ nó là đủ cho
// mọi cửa sổ tạo sau. Component tạm là component đầu tiên của tiến trình, nên nó
// chốt backend Slint: chỉ gọi hàm này sau khi đã chọn backend.
template <typename Carrier>
std::optional<slint::SharedString> RegisterBeforeFirstWindow(const std::uint8_t* data,
                                                             std::size_t size) {
  const auto carrier = Carrier::create();
  return carrier->window().window_handle().register_font_from_data(data, size);
}

}  // namespace crossdesk::icon_font

#endif
