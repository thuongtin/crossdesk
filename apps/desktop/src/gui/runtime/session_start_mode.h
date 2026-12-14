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

}  // namespace crossdesk::gui_detail
