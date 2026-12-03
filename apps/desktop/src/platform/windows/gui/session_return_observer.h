#ifndef CROSSDESK_SESSION_RETURN_OBSERVER_H_
#define CROSSDESK_SESSION_RETURN_OBSERVER_H_

#include <Windows.h>

#include <cstdint>

#include "platform/windows/gui/session_return_policy.h"

namespace crossdesk {

// Theo dõi lúc người dùng rời và quay lại phiên Windows. Rời: khoá phiên, ngắt
// console hoặc phiên từ xa. Quay lại: mở khoá, nối lại console hoặc phiên từ xa,
// màn hình bật lại, máy thức dậy và đổi chế độ hiển thị.
// Thuộc luồng UI và được bơm thông điệp bởi vòng lặp sự kiện của Slint.
class SessionReturnObserver {
 public:
  SessionReturnObserver() = default;
  ~SessionReturnObserver();
  SessionReturnObserver(const SessionReturnObserver&) = delete;
  SessionReturnObserver& operator=(const SessionReturnObserver&) = delete;

  // Tạo cửa sổ ẩn và đăng ký thông báo. Gọi lại an toàn: chỉ thử lại phần còn
  // thiếu, ví dụ đăng ký phiên thất bại lúc dịch vụ Terminal Services chưa sẵn,
  // và thử lại cách nhau ít nhất kRetryMs.
  void Start();

  // Trả về true đúng một lần sau mỗi sự kiện rời phiên.
  bool ConsumeAway();

  // Trả về true đúng một lần sau mỗi đợt sự kiện quay lại, khi đã yên đủ lâu.
  bool ConsumeReturn();

  // Còn một đợt quay lại đang chờ yên.
  bool ReturnPending() const { return settle_.Pending(); }

  // Ghi nhận quay lại khi chính CrossDesk thấy desktop người dùng đã hoạt động.
  void NoteUserDesktopActive() { RecordReturn("user-desktop-active"); }

 private:
  void RecordAway(const char* reason);
  void RecordReturn(const char* reason);
  void ReportError(const char* operation);
  static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wparam,
                                     LPARAM lparam);

  static constexpr uint64_t kSettleMs = 750;
  static constexpr uint64_t kRetryMs = 5000;

  HWND window_ = nullptr;
  bool session_registered_ = false;
  HPOWERNOTIFY display_registration_ = nullptr;
  // -1 khi chưa biết trạng thái màn hình; 0 tắt, 1 bật, 2 mờ.
  int display_state_ = -1;
  bool away_pending_ = false;
  SessionReturnSettle settle_{kSettleMs};
  ULONGLONG next_attempt_tick_ = 0;
  bool error_reported_ = false;
};

}  // namespace crossdesk

#endif
