#pragma once

namespace crossdesk::gui_detail {

// Cách mở một phiên điều khiển máy khác.
struct SessionStartMode {
  // Không mở cửa sổ, không giành bàn phím và chuột.
  bool background = false;
  bool view_only = false;
  // Phiên nền do ứng dụng tự mở cho việc riêng, ví dụ nhờ máy đó đánh thức máy khác. Người dùng không
  // xin kết nối, nên phiên này không vào DeskHub, không vào danh sách gần đây và không nhận điều khiển nhóm.
  bool hidden = false;

  bool OnWall() const { return background && !hidden; }

  // Yêu cầu tới sau dùng chung phiên đang chờ mở. Chỉ cần một yêu cầu là của người dùng thì phiên phải hiện.
  void Share(const SessionStartMode& request) { hidden = hidden && request.hidden; }
};

// Thiết bị chỉ có kết nối do ứng dụng tự mở, người dùng chưa xin kết nối nào. Yêu cầu đang chờ phiên cũ
// dọn xong, nếu có, quyết định phiên kế tiếp; phiên cũ lúc đó đang đóng nên không tính nữa.
inline bool OnlyHidden(const SessionStartMode* waiting, bool session_exists, bool session_shown) {
  return waiting ? waiting->hidden : session_exists && !session_shown;
}

}  // namespace crossdesk::gui_detail
