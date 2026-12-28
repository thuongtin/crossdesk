#pragma once

#include <cstdint>

namespace crossdesk::gui_detail {

enum class SessionPurpose { Desktop, FileTransfer };

// Cách mở một phiên điều khiển máy khác.
struct SessionStartMode {
  // Không mở cửa sổ, không giành bàn phím và chuột.
  bool background = false;
  bool view_only = false;
  // Phiên nền do ứng dụng tự mở cho việc riêng, ví dụ nhờ máy đó đánh thức máy khác. Người dùng không
  // xin kết nối, nên phiên này không vào DeskHub, không vào danh sách gần đây và không nhận điều khiển nhóm.
  bool hidden = false;
  // Đọc mật khẩu đã lưu ngay trước lúc Join, sau khi peer cũ đã đóng hẳn (upstream bb830a2e).
  bool load_saved_password = false;
  // Join gốc ở foreground mà phiên này đang khôi phục, không bao giờ là thông tin đăng nhập (upstream).
  uint64_t recovery_from = 0;
  // Phiên chỉ truyền tệp có cửa sổ riêng, không có màn hình, chuột, bàn phím hay âm thanh (upstream).
  SessionPurpose purpose = SessionPurpose::Desktop;

  bool FilesOnly() const { return purpose == SessionPurpose::FileTransfer; }
  bool OnWall() const { return background && !hidden && !FilesOnly(); }

  // Yêu cầu tới sau dùng chung phiên đang chờ mở. Chỉ cần một yêu cầu là của người dùng thì phiên phải hiện.
  void Share(const SessionStartMode& request) { hidden = hidden && request.hidden; }
};

// Thiết bị chỉ có kết nối do ứng dụng tự mở, người dùng chưa xin kết nối nào. Yêu cầu đang chờ phiên cũ
// dọn xong, nếu có, quyết định phiên kế tiếp; phiên cũ lúc đó đang đóng nên không tính nữa.
inline bool OnlyHidden(const SessionStartMode* waiting, bool session_exists, bool session_shown) {
  return waiting ? waiting->hidden : session_exists && !session_shown;
}

// Mở cửa sổ điều khiển của một phiên. Phiên ẩn tới đây mới thành của người dùng, nên nó nhận chuột, bàn phím
// và âm thanh như một kết nối vừa mở. Phiên đã ở DeskHub giữ lựa chọn âm thanh của người dùng.
template <class Session>
void OpenControlWindow(Session& session) {
  if (!session.ShownToUser()) {
    session.control_mouse_ = session.enable_mouse_control_ = !session.view_only_;
    session.audio_capture_button_pressed_ = true;
  }
  session.stream_window_open_ = true;
}

}  // namespace crossdesk::gui_detail
