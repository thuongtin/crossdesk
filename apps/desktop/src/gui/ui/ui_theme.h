/*
 * @Author: DI JUNKUN
 * @Date: 2026-12-10
 * Copyright (c) 2026 by DI JUNKUN, All Rights Reserved.
 */

#ifndef _UI_THEME_H_
#define _UI_THEME_H_

#include "../../config_center/theme_preference.h"
#include "crossdesk_ui.h"

namespace crossdesk::ui_theme {

using ColorScheme = slint::language::ColorScheme;

// Postcard is light-only: the requested preference is ignored so a dark system
// appearance or a "theme=dark" left by an upstream build never reaches the UI.
template <typename Window>
void Apply(const slint::ComponentHandle<Window>& window, ThemePreference /*preference*/) {
  static_assert(kAppliedThemePreference == ThemePreference::light);
  window->template global<ui::UiTheme>().set_color_scheme(ColorScheme::Light);
}

}  // namespace crossdesk::ui_theme

#endif
