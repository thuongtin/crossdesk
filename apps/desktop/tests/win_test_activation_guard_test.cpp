// Kiểm guard kích hoạt của hồ sơ kiểm thử trên Windows (platform/windows/gui/runtime/
// win_test_activation_guard.h). Cổng win-activation-guard chỉ chạy test này trên Windows.
//
// Cách kiểm: trước khi cài guard, hiện một cửa sổ bằng SW_SHOW phải làm nó thành cửa sổ hoạt
// động của luồng (nếu không thì môi trường không quan sát được kích hoạt và test báo lỗi, chứ
// không đạt giả). Sau khi cài guard, mọi đường kích hoạt mà CrossDesk dùng (ShowWindow SW_SHOW,
// SetForegroundWindow, SetActiveWindow, BringWindowToTop) đều không được đổi cửa sổ hoạt động.
// Kích hoạt chỉ là trạng thái của hàng đợi luồng, nên test chạy được cả trong session 0 qua ssh.
// Ở đó IsWindowVisible luôn trả về 0 (desktop của window station không tương tác bị coi là ẩn),
// nên test đọc bit WS_VISIBLE của chính cửa sổ.

#include <cstdio>

#include "platform/windows/gui/runtime/win_test_activation_guard.h"

namespace {

int failures = 0;

void Expect(bool condition, const char* what) {
  if (!condition) {
    std::printf("FAIL: %s\n", what);
    ++failures;
  }
}

HWND MakeWindow(const wchar_t* title) {
  return CreateWindowExW(0, L"CrossDeskActivationGuardTest", title, WS_OVERLAPPEDWINDOW, 0, 0, 320,
                         240, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
}

bool Shown(HWND window) {
  return (GetWindowLongW(window, GWL_STYLE) & WS_VISIBLE) != 0;
}

void Pump() {
  MSG message;
  while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
    TranslateMessage(&message);
    DispatchMessageW(&message);
  }
}

}  // namespace

int main() {
  WNDCLASSW window_class{};
  window_class.lpfnWndProc = DefWindowProcW;
  window_class.hInstance = GetModuleHandleW(nullptr);
  window_class.lpszClassName = L"CrossDeskActivationGuardTest";
  if (!RegisterClassW(&window_class)) {
    std::printf("FAIL: RegisterClassW error %lu\n", GetLastError());
    return 1;
  }

  const HWND baseline = MakeWindow(L"baseline");
  if (!baseline) {
    std::printf("FAIL: CreateWindowExW error %lu\n", GetLastError());
    return 1;
  }
  ShowWindow(baseline, SW_SHOW);
  Pump();
  if (GetActiveWindow() != baseline) {
    std::printf("FAIL: without the guard SW_SHOW did not activate the window; "
                "this environment cannot observe activation\n");
    return 1;
  }

  Expect(crossdesk::SuppressWindowActivationForTestProfile(), "the guard installs its hook");
  Expect(crossdesk::SuppressWindowActivationForTestProfile(), "installing the guard twice is harmless");

  const HWND guarded = MakeWindow(L"guarded");
  ShowWindow(guarded, SW_SHOW);
  Pump();
  Expect(Shown(guarded), "a guarded window is still shown");
  Expect(GetActiveWindow() == baseline, "SW_SHOW does not activate a guarded window");

  SetForegroundWindow(guarded);
  Pump();
  Expect(GetActiveWindow() != guarded, "SetForegroundWindow does not activate a guarded window");
  Expect(GetForegroundWindow() != guarded, "SetForegroundWindow does not make it the foreground");

  SetActiveWindow(guarded);
  BringWindowToTop(guarded);
  Pump();
  Expect(GetActiveWindow() != guarded, "SetActiveWindow and BringWindowToTop do not activate it");

  ShowWindow(guarded, SW_HIDE);
  ShowWindow(guarded, SW_RESTORE);
  Pump();
  Expect(Shown(guarded), "SW_RESTORE shows a guarded window again");
  Expect(GetActiveWindow() != guarded, "SW_RESTORE does not activate a guarded window");

  const HWND later = MakeWindow(L"later");
  ShowWindow(later, SW_SHOWNORMAL);
  Pump();
  Expect(Shown(later), "a window created after the guard is shown");
  Expect(GetActiveWindow() != later, "a window created after the guard is not activated either");

  DestroyWindow(later);
  DestroyWindow(guarded);
  DestroyWindow(baseline);
  if (failures) return 1;
  std::printf("win_test_activation_guard_test passed\n");
  return 0;
}
