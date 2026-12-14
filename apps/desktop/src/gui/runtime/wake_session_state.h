#pragma once

#include <wake_manager.h>

namespace crossdesk::gui_detail {

struct WakeSessionFacts {
  // Đang chờ phiên cũ đóng xong để mở phiên mới.
  bool waiting = false;
  bool exists = false;
  bool needs_password = false;
  bool validating = false;
  // Trạng thái của tầng truyền tải: đã nối, hoặc còn đang tìm đường nối.
  bool connected = false;
  bool connecting = false;
};

// Phiên tới máy được nhờ đang ở đâu. Hỏng dưới mọi hình thức đều là kFailed để lượt đánh thức chuyển
// sang máy khác thay vì chờ một phiên sẽ không bao giờ mở, ví dụ khi mật khẩu đã lưu không còn đúng.
inline wake::SessionState WakeSessionState(const WakeSessionFacts& facts) {
  if (facts.waiting) return wake::SessionState::kConnecting;
  if (!facts.exists) return wake::SessionState::kNone;
  if (facts.connected) return wake::SessionState::kReady;
  if (facts.needs_password) return wake::SessionState::kFailed;
  if (facts.validating || facts.connecting) return wake::SessionState::kConnecting;
  return wake::SessionState::kFailed;
}

}  // namespace crossdesk::gui_detail
