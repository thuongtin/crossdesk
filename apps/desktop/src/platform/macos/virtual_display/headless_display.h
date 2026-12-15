/*
 * @Author: DI JUNKUN
 * @Date: 2026-11-27
 * Copyright (c) 2026 by DI JUNKUN, All Rights Reserved.
 */

#ifndef _HEADLESS_DISPLAY_H_
#define _HEADLESS_DISPLAY_H_

#include <CoreGraphics/CGDirectDisplay.h>

#include <chrono>
#include <optional>

#include "virtual_display_modes.h"

namespace crossdesk {

// Owned by the desktop device manager. All operations run on its UI thread.
class MacHeadlessDisplay {
 public:
  MacHeadlessDisplay() = default;
  ~MacHeadlessDisplay();
  MacHeadlessDisplay(const MacHeadlessDisplay&) = delete;
  MacHeadlessDisplay& operator=(const MacHeadlessDisplay&) = delete;

  static const char* NameFor(CGDirectDisplayID id);
<<<<<<< db5712e7

  // Số pixel lớn nhất mà màn hình này dựng được cho một kích thước bất kỳ; để trống khi id không phải màn hình
  // headless đang sống của tiến trình này, hoặc khi một lần dựng đã hỏng. Gọi được từ mọi luồng.
  static std::optional<DisplayResolution> CustomLimit(CGDirectDisplayID id);
  // Ba hàm dưới chỉ gọi trên luồng UI. Owns: id là màn hình headless đang sống của tiến trình này.
  static bool Owns(CGDirectDisplayID id);
  // Đưa màn hình sang đúng mode, kể cả khi danh sách chế độ chưa có. Không được thì màn hình về chế độ cũ và
  // CustomLimit để trống cho tới khi màn hình được tạo lại.
  static bool Show(CGDirectDisplayID id, const virtual_display::Mode& mode);
  // Trả về chế độ gốc, cả khi CustomLimit đã để trống. false thì phải giữ chế độ gốc lại và thử lần nữa, kể cả khi
  // màn hình đang ở chế độ đó: một danh sách tới muộn còn có thể kéo nó đi.
  static bool Restore(CGDirectDisplayID id, const virtual_display::Mode& original);

=======
  static bool IsPrivacyDisplay(CGDirectDisplayID id);
>>>>>>> upstream-v1.7.11-2-20261215
  void Update(bool enabled, bool capturing, int frame_rate = 60);
  void Release();

 private:
  CFTypeRef display_ = nullptr;
  CGDirectDisplayID display_id_ = kCGNullDirectDisplay;
  std::chrono::steady_clock::time_point next_check_{};
  std::chrono::steady_clock::time_point release_after_{};
};

// Caller owns the returned display until CFRelease.
CFTypeRef CreateMacPrivacyVirtualDisplay(CGDirectDisplayID& id);

}  // namespace crossdesk

#endif
