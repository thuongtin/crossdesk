/*
 * @Author: DI JUNKUN
 * @Date: 2024-11-22
 * Copyright (c) 2026 by DI JUNKUN, All Rights Reserved.
 */

#ifndef _KEYBOARD_CAPTURER_H_
#define _KEYBOARD_CAPTURER_H_

#include <Windows.h>

#include <memory>
#include <thread>

#include "device_controller.h"
<<<<<<< db5712e7
#include "captured_key_press.h"
#include "packet_key_text.h"
#include "windows_fullscreen_shortcut.h"
#include "../windows_raw_keyboard_guard.h"
=======
>>>>>>> upstream-v1.7.11-2-20261215

namespace crossdesk {

class PlatformKeyboardCapturer final : public KeyboardCapturer {
 public:
  PlatformKeyboardCapturer() = default;
  ~PlatformKeyboardCapturer() override;

  int Hook(OnKeyAction on_key_action, void* user_ptr) override;
  int Unhook() override;
  bool IsHookActive() const override;
  bool ShouldRetryHook() const override;
  void SetLayoutMode(KeyboardLayoutMode mode) override;
  void DrainPendingInput();
  void ObserveWindowKeyRelease(const MSG& message);
  bool SupportsTextInput() const override { return true; }
  int SendTextCommand(const std::string& text) override;
  int SendKeyboardCommand(int key_code, bool is_down, uint32_t scan_code = 0,
                          bool extended = false) override;

 private:
  struct Capture;
  std::shared_ptr<Capture> capture_;
  std::weak_ptr<Capture> retiring_;
  std::thread capture_thread_;
  OnKeyAction on_key_action_ = nullptr;
  void* user_ptr_ = nullptr;
<<<<<<< db5712e7
  HWND capture_window_ = nullptr;
  DWORD capture_window_thread_ = 0;
  std::atomic<bool> hook_active_{false};
  std::atomic<bool> stop_requested_{false};
  std::atomic<ULONGLONG> last_hook_pump_tick_{0};
  HHOOK keyboard_hook_ = nullptr;
  bool alternate_hook_ = false;
  WindowsRawKeyboardGuard raw_keyboard_guard_;
  WindowsFullscreenShortcut fullscreen_shortcut_;
  HHOOK retired_hook_ = nullptr;
  std::array<bool, 256> local_keys_down_{};
  std::array<CapturedKeyPress<DWORD>, 256> captured_keys_{};
  std::bitset<256> text_keys_;
  HKL dead_key_layout_ = nullptr;
  PacketKeyText packet_text_;
  bool caps_lock_ = false;
  CapturedKeyPress<DWORD> fullscreen_press_{};
  std::thread capture_thread_;
  DWORD capture_thread_id_ = 0;
  bool capture_start_complete_ = false;
  bool capture_start_succeeded_ = false;
  std::mutex capture_state_mutex_;
  std::vector<std::pair<int, DWORD>> window_key_releases_;
  std::condition_variable capture_start_condition_;
=======
>>>>>>> upstream-v1.7.11-2-20261215
};
}  // namespace crossdesk

#endif
