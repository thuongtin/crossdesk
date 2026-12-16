/*
 * @Author: DI JUNKUN
 * @Date: 2026-10-12
 * Copyright (c) 2026 by DI JUNKUN, All Rights Reserved.
 */

#ifndef _GALLERY_WINDOW_STATE_H_
#define _GALLERY_WINDOW_STATE_H_

#include <slint.h>

#include <algorithm>
#include <cmath>
#include <optional>

#include "application/window_geometry.h"

namespace crossdesk::gallery {

struct WindowState {
  bool wall_fullscreen = false;
  bool wall_maximized = false;
  // Store client dimensions in logical pixels, independent of the display DPI.
  std::optional<slint::LogicalSize> wall_size;
  std::optional<slint::LogicalPosition> wall_position, connection_position;
  // Do fork sở hữu: scale của cửa sổ (pixel vật lý trên một đơn vị logic) lúc
  // ghi wall_position và connection_position; 0 khi chưa biết, ví dụ tệp do bản
  // cũ ghi. Trên Windows và X11, vị trí nhân scale này ra đúng toạ độ desktop đã
  // lưu, nên lần mở sau chọn đúng màn hình kể cả khi các màn hình khác scale.
  float wall_position_scale = 0;
  float connection_position_scale = 0;

  // AppKit's global desktop coordinates are in points. Other backends keep
  // the physical desktop anchor once the native window's scale is known.
  // Before show the saved logical position is returned unchanged: pair it with
  // PositionScale() to rebuild the desktop anchor.
  std::optional<slint::LogicalPosition> RestorePosition(bool wall, float scale,
                                                         bool before_show) {
    auto position = wall ? wall_position : connection_position;
#if !defined(__APPLE__)
    float& position_scale = PositionScaleRef(wall);
    if (position && !before_show) {
      if (position_scale == 0) position_scale = std::max(scale, 1.0f);
      position->x *= position_scale / std::max(scale, 1.0f);
      position->y *= position_scale / std::max(scale, 1.0f);
    }
#endif
    return position;
  }

  float PositionScale(bool wall) const {
    return wall ? wall_position_scale : connection_position_scale;
  }

  // Do fork sở hữu: khi màn hình hiện tại nhỏ hơn wall_size, host thu DeskHub
  // lại cho vừa vùng làm việc và ghi kích thước đã thu ở đây (logic). Quan sát
  // đúng kích thước đó không ghi đè wall_size, nên kích thước người dùng đã chọn
  // vẫn được lưu và mở lại đủ trên màn hình đủ lớn. Người dùng tự kéo sang kích
  // thước khác thì kích thước đó thành wall_size mới. nullopt: không bị thu.
  // Logic nằm ở window_geometry::PreferredSizeKeeper.
  void NoteFittedSize(std::optional<slint::LogicalSize> size) {
    size_keeper_.NoteFitted(size ? std::optional(ToSize(*size)) : std::nullopt);
  }

  // Host vừa gọi set_size(to) khi DeskHub đang ở from (logic). Backend có thể
  // còn báo from vài nhịp trước khi đổi xong; những lần quan sát đó không phải
  // kích thước người dùng chọn nên không được ghi vào wall_size.
  void NoteHostResize(slint::LogicalSize from, slint::LogicalSize to) {
    size_keeper_.NoteHostResize(ToSize(from), ToSize(to));
  }

  // wall_size khi DeskHub đang ở kích thước đã thu tạm (current, logic), nếu
  // không thì nullopt.
  std::optional<slint::LogicalSize> PreferredSize(slint::LogicalSize current) const {
    const auto preferred = size_keeper_.Preferred(SavedSize(), ToSize(current));
    if (!preferred) return std::nullopt;
    return slint::LogicalSize({preferred->width, preferred->height});
  }

  void Observe(bool wall, slint::PhysicalPosition position,
               slint::PhysicalSize size, float scale, bool fullscreen,
               bool maximized, float compact_height = 486,
               float compact_width = 640) {
    if (Restoring())
      return;
    if (!wall) {
      connection_position = ObservePosition(false, position, scale);
      return;
    }
    if (!fullscreen && !maximized &&
        IsUndersized(size, scale, compact_height, compact_width))
      return;
    scale = std::max(scale, 1.0f);
    wall_fullscreen = fullscreen;
    wall_maximized = !fullscreen && maximized;
    if (!fullscreen && !maximized) {
      const auto kept = size_keeper_.Observe(
          SavedSize(), {size.width / scale, size.height / scale});
      wall_size = slint::LogicalSize({kept.width, kept.height});
      wall_position = ObservePosition(true, position, scale);
    }
  }

  bool RecoverSizeMismatch(bool wall, slint::PhysicalPosition position,
                         slint::PhysicalSize size, float scale, bool visible,
                         bool minimized, bool fullscreen, bool maximized,
                         float compact_height = 486,
                         float compact_width = 640) {
    // Hidden/minimized/uninitialized windows can report temporary tiny bounds.
    // Leave those alone, and let an in-flight restoration retain its target.
    if (Restoring() || !visible || minimized || fullscreen || maximized ||
        size.width == 0 || size.height == 0)
      return false;
    // Display mode/DPI changes can enlarge the fixed connection window as
    // well as shrink it. Restore both directions at the current scale; the
    // resizable gallery only needs recovery below its minimum dimensions.
    const bool mismatch =
        wall ? IsUndersized(size, scale, compact_height, compact_width)
             : !SameSize(size, RestoreSize(false, scale, compact_height,
                                          compact_width));
    if (!mismatch)
      return false;
    if (wall) {
      wall_position = ObservePosition(true, position, scale);
      wall_fullscreen = false;
      wall_maximized = false;
    } else {
      connection_position = ObservePosition(false, position, scale);
    }
    // Keep the last valid logical size; only the current anchor is captured.
    BeginRestore();
    return true;
  }

  slint::PhysicalSize RestoreSize(bool wall, float scale,
                                  float compact_height = 486,
                                  float compact_width = 640) const {
    const float width =
        wall && wall_size ? std::max(compact_width, wall_size->width)
                          : compact_width;
    const float height = wall && wall_size
                             ? std::max(compact_height, wall_size->height)
                             : compact_height;
    scale = std::max(scale, 1.0f);
    return slint::PhysicalSize(
        slint::Size<uint32_t>{uint32_t(std::lround(width * scale)),
                              uint32_t(std::lround(height * scale))});
  }

  void BeginRestore() {
    size_keeper_.CancelHostResize();
    phase_ = Phase::Normal;
    target_.reset();
    last_size_.reset();
    matches_ = 0;
  }

  // position_scale: window scale the logical position is expressed in
  // (0: unknown), see wall_position_scale.
  void PrepareForShow(slint::Window &window, bool wall,
                      slint::PhysicalSize size,
                      std::optional<slint::LogicalPosition> position,
                      float initial_y_offset = 0, float position_scale = 0) {
    const float scale = std::max(window.scale_factor(), 1.0f);
    // The actual display scale is resolved when the native window is created.
    // Give the backend logical geometry so its first visible frame is correct.
    window.set_size(slint::LogicalSize(
        slint::Size<float>{size.width / scale, size.height / scale}));
    if (position) {
      (wall ? wall_position : connection_position) = position;
      PositionScaleRef(wall) = position_scale;
      window.set_position(slint::LogicalPosition(slint::Point<float>{
          position->x, position->y + initial_y_offset}));
    }
  }
  bool Restoring() const { return phase_ != Phase::Idle; }
  bool RestoringNormal() const { return phase_ == Phase::Normal; }

  // A set_size request can complete asynchronously, after layout constraints
  // and the backing scale have changed. Acknowledge observations on later
  // ticks.
  bool NormalSizeRestored(slint::PhysicalSize actual,
                          slint::PhysicalSize target) {
    if (!RestoringNormal())
      return false;
    if (target_ && SameSize(*target_, target) && SameSize(actual, target))
      ++matches_;
    else
      matches_ = 0;
    target_ = target;
    if (matches_ < 2)
      return false;
    phase_ = Phase::Presentation;
    matches_ = 0;
    last_size_.reset();
    return true;
  }

  bool FinishRestore(bool wall, slint::PhysicalSize actual, bool fullscreen,
                     bool maximized) {
    if (phase_ != Phase::Presentation)
      return false;
    const bool want_fullscreen = wall && wall_fullscreen;
    const bool want_maximized = wall && !want_fullscreen && wall_maximized;
    const bool normal = !want_fullscreen && !want_maximized;
    if (normal && !fullscreen && !maximized && target_ &&
        !SameSize(actual, *target_)) {
      // A late constraint/DPI update can invalidate an earlier acknowledgement.
      // Reissue the normal size instead of getting stuck or saving that size.
      BeginRestore();
      return false;
    }
    const bool ready = fullscreen == want_fullscreen &&
                       (want_fullscreen || maximized == want_maximized) &&
                       (!normal || (target_ && SameSize(actual, *target_)));
    if (ready && last_size_ && SameSize(actual, *last_size_))
      ++matches_;
    else
      matches_ = 0;
    last_size_ = actual;
    if (matches_ < 2)
      return false;
    phase_ = Phase::Idle;
    return true;
  }

  static bool IsUndersized(slint::PhysicalSize size, float scale,
                           float compact_height, float compact_width) {
    scale = std::max(scale, 1.0f);
    return double(size.width) + 1 < compact_width * scale ||
           double(size.height) + 1 < compact_height * scale;
  }

private:
  window_geometry::PreferredSizeKeeper size_keeper_;
  static window_geometry::Size ToSize(slint::LogicalSize size) {
    return {size.width, size.height};
  }
  std::optional<window_geometry::Size> SavedSize() const {
    if (!wall_size) return std::nullopt;
    return ToSize(*wall_size);
  }
  float& PositionScaleRef(bool wall) {
    return wall ? wall_position_scale : connection_position_scale;
  }
  slint::LogicalPosition ObservePosition(bool wall, slint::PhysicalPosition position,
                                         float scale) {
    scale = std::max(scale, 1.0f);
    PositionScaleRef(wall) = scale;
    return slint::LogicalPosition({position.x / scale, position.y / scale});
  }

  enum class Phase { Idle, Normal, Presentation };
  Phase phase_ = Phase::Idle;
  std::optional<slint::PhysicalSize> target_, last_size_;
  int matches_ = 0;
  static bool SameSize(slint::PhysicalSize a, slint::PhysicalSize b) {
    return std::abs(double(a.width) - b.width) <= 1 &&
           std::abs(double(a.height) - b.height) <= 1;
  }
};

} // namespace crossdesk::gallery

#endif
