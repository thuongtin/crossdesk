/*
 * @Author: DI JUNKUN
 * @Date: 2026-10-24
 * Copyright (c) 2026 by DI JUNKUN, All Rights Reserved.
 */

#ifndef _SCREEN_SHARING_POWER_H_
#define _SCREEN_SHARING_POWER_H_

#include <memory>

#include "config_center/keep_awake_mode.h"

namespace crossdesk {

// Only an admitted controller wakes the display. The system can stay awake
// independently between sessions. Call on the UI thread.
class ScreenSharingPower {
 public:
  ScreenSharingPower();
  ~ScreenSharingPower();
  ScreenSharingPower(const ScreenSharingPower&) = delete;
  ScreenSharingPower& operator=(const ScreenSharingPower&) = delete;

  void Update(bool sharing, KeepAwakeMode mode, bool defer_display = false);
  void Reset();
  // Turns a sleeping display back on while sharing, so capture can resume.
  // Only macOS can wake it this way; elsewhere this does nothing.
  void WakeDisplay();

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace crossdesk

#endif
