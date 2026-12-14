#ifndef CROSSDESK_PLATFORM_WINDOWS_GUI_RUNTIME_WIN_TEST_ACTIVATION_GUARD_H_
#define CROSSDESK_PLATFORM_WINDOWS_GUI_RUNTIME_WIN_TEST_ACTIVATION_GUARD_H_

#include <Windows.h>

namespace crossdesk {
namespace test_activation_detail {

// Hook CBT chạy trước mỗi lần một cửa sổ của luồng sắp được kích hoạt. Trả về khác 0 là huỷ
// lần kích hoạt đó: cửa sổ vẫn hiện và vẫn vẽ, nhưng không thành cửa sổ hoạt động, nên cũng
// không lấy foreground hay focus bàn phím của app chủ máy đang dùng. Chỉ chặn kích hoạt do
// chương trình yêu cầu (ShowWindow với SW_SHOW, SetForegroundWindow, SetActiveWindow, winit
// hay SDL tự gọi); người ngồi trước máy bấm chuột vào cửa sổ test thì vẫn kích hoạt được.
inline LRESULT CALLBACK BlockProgrammaticActivation(int code, WPARAM wparam, LPARAM lparam) {
  if (code == HCBT_ACTIVATE) {
    const auto* activation = reinterpret_cast<const CBTACTIVATESTRUCT*>(lparam);
    if (activation == nullptr || !activation->fMouse) return 1;
  }
  return CallNextHookEx(nullptr, code, wparam, lparam);
}

}  // namespace test_activation_detail

// Bản Windows của SuppressAppActivationForTestProfile (macOS). Chỉ gọi khi hồ sơ kiểm thử đang
// bật, trên luồng giao diện, trước khi Slint hay SDL tạo cửa sổ: hook chỉ phủ cửa sổ của luồng
// gọi nó. Trả về false nếu Windows không cài được hook; khi đó người gọi phải dừng thay vì chạy
// tiếp mà có thể giành focus.
inline bool SuppressWindowActivationForTestProfile() {
  static thread_local HHOOK hook = nullptr;
  if (hook == nullptr) {
    hook = SetWindowsHookExW(WH_CBT, test_activation_detail::BlockProgrammaticActivation, nullptr,
                             GetCurrentThreadId());
  }
  return hook != nullptr;
}

}  // namespace crossdesk

#endif
