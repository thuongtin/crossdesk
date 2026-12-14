/*
 * @Author: DI JUNKUN
 * @Date: 2025-11-18
 * Copyright (c) 2025 by DI JUNKUN, All Rights Reserved.
 */

#ifndef _AUTOSTART_H_
#define _AUTOSTART_H_

#include <string>

namespace crossdesk {

bool EnableAutostart(const std::string& appName);

bool DisableAutostart(const std::string& appName);

bool IsAutostartEnabled(const std::string& appName);

#if defined(__APPLE__) || (defined(__linux__) && !defined(__OHOS__))
// Moves a login entry from an older format; a no-op for a test profile.
bool MigrateLegacyAutostart(const std::string& appName);
#endif

}  // namespace crossdesk
#endif