#include "session_return_observer.h"

#include <WtsApi32.h>

#include "rd_log.h"

namespace crossdesk {
namespace {
constexpr wchar_t kSessionReturnWindowClass[] = L"CrossDesk.SessionReturnObserver";

const char* SessionAwayReason(WPARAM change) {
  switch (change) {
    case WTS_SESSION_LOCK:
      return "session-lock";
    case WTS_CONSOLE_DISCONNECT:
      return "console-disconnect";
    case WTS_REMOTE_DISCONNECT:
      return "remote-disconnect";
    default:
      return nullptr;
  }
}

const char* SessionReturnReason(WPARAM change) {
  switch (change) {
    case WTS_SESSION_UNLOCK:
      return "session-unlock";
    case WTS_CONSOLE_CONNECT:
      return "console-connect";
    case WTS_REMOTE_CONNECT:
      return "remote-connect";
    default:
      return nullptr;
  }
}
}  // namespace

SessionReturnObserver::~SessionReturnObserver() {
  if (display_registration_) UnregisterPowerSettingNotification(display_registration_);
  if (window_ && session_registered_) WTSUnRegisterSessionNotification(window_);
  if (window_) DestroyWindow(window_);
}

void SessionReturnObserver::ReportError(const char* operation) {
  // Chỉ ghi lần lỗi đầu tiên để lỗi kéo dài không làm đầy log.
  if (error_reported_) return;
  LOG_WARN("Windows session return observer {} failed, error={}", operation, GetLastError());
  error_reported_ = true;
}

void SessionReturnObserver::Start() {
  if (window_ && session_registered_ && display_registration_) return;
  const ULONGLONG now = GetTickCount64();
  if (now < next_attempt_tick_) return;
  next_attempt_tick_ = now + kRetryMs;
  if (!window_) {
    WNDCLASSW klass{};
    klass.lpfnWndProc = WindowProc;
    klass.hInstance = GetModuleHandleW(nullptr);
    klass.lpszClassName = kSessionReturnWindowClass;
    if (!RegisterClassW(&klass) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
      ReportError("register window");
      return;
    }
    // Cửa sổ cấp cao nhất ẩn mới nhận được WM_DISPLAYCHANGE; cửa sổ HWND_MESSAGE
    // thì không. WS_EX_TOOLWINDOW giữ nó khỏi thanh tác vụ và Alt+Tab.
    window_ = CreateWindowExW(WS_EX_TOOLWINDOW, kSessionReturnWindowClass, L"CrossDesk",
                              WS_OVERLAPPED, 0, 0, 0, 0, nullptr, nullptr,
                              klass.hInstance, this);
    if (!window_) {
      ReportError("create window");
      return;
    }
  }
  if (!session_registered_) {
    // Lúc mới đăng nhập dịch vụ phiên có thể chưa sẵn sàng; Tick sẽ gọi lại.
    session_registered_ =
        WTSRegisterSessionNotification(window_, NOTIFY_FOR_THIS_SESSION) != FALSE;
    if (!session_registered_) ReportError("register session notification");
  }
  if (!display_registration_) {
    display_registration_ = RegisterPowerSettingNotification(
        window_, &GUID_CONSOLE_DISPLAY_STATE, DEVICE_NOTIFY_WINDOW_HANDLE);
    if (!display_registration_) ReportError("register display notification");
  }
  if (error_reported_ && session_registered_ && display_registration_) {
    LOG_INFO("Windows session return observer started after an earlier failure");
    error_reported_ = false;
  }
}

bool SessionReturnObserver::ConsumeAway() {
  if (!away_pending_) return false;
  away_pending_ = false;
  return true;
}

bool SessionReturnObserver::ConsumeReturn() {
  return settle_.Consume(GetTickCount64());
}

void SessionReturnObserver::RecordAway(const char* reason) {
  LOG_INFO("Windows session away event: {}", reason);
  away_pending_ = true;
}

void SessionReturnObserver::RecordReturn(const char* reason) {
  LOG_INFO("Windows session return event: {}", reason);
  settle_.Note(GetTickCount64());
}

LRESULT CALLBACK SessionReturnObserver::WindowProc(HWND window, UINT message,
                                                   WPARAM wparam, LPARAM lparam) {
  if (message == WM_NCCREATE) {
    const auto* create = reinterpret_cast<CREATESTRUCTW*>(lparam);
    auto* observer = static_cast<SessionReturnObserver*>(create->lpCreateParams);
    observer->window_ = window;
    SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(observer));
  }
  auto* observer =
      reinterpret_cast<SessionReturnObserver*>(GetWindowLongPtrW(window, GWLP_USERDATA));
  if (observer && message == WM_WTSSESSION_CHANGE) {
    if (const char* reason = SessionAwayReason(wparam)) observer->RecordAway(reason);
    if (const char* reason = SessionReturnReason(wparam)) observer->RecordReturn(reason);
    return 0;
  }
  if (observer && message == WM_POWERBROADCAST) {
    if (wparam == PBT_APMRESUMEAUTOMATIC || wparam == PBT_APMRESUMESUSPEND) {
      observer->RecordReturn("system-resume");
    } else if (wparam == PBT_POWERSETTINGCHANGE && lparam) {
      const auto* setting = reinterpret_cast<const POWERBROADCAST_SETTING*>(lparam);
      if (IsEqualGUID(setting->PowerSetting, GUID_CONSOLE_DISPLAY_STATE) &&
          setting->DataLength >= sizeof(DWORD)) {
        const int state = static_cast<int>(*reinterpret_cast<const DWORD*>(setting->Data));
        // Đăng ký xong Windows gửi ngay trạng thái hiện tại; chỉ coi là quay lại
        // khi màn hình đi từ tắt sang bật hoặc mờ.
        if (observer->display_state_ == 0 && state != 0) observer->RecordReturn("display-on");
        observer->display_state_ = state;
      }
    }
    return TRUE;
  }
  if (observer && message == WM_DISPLAYCHANGE) {
    observer->RecordReturn("display-change");
    return 0;
  }
  if (observer && message == WM_NCDESTROY) {
    observer->window_ = nullptr;
    SetWindowLongPtrW(window, GWLP_USERDATA, 0);
  }
  return DefWindowProcW(window, message, wparam, lparam);
}

}  // namespace crossdesk
