#include "autostart.h"

#include <atomic>

#include "common/test_profile.h"
#include "platform/autostart_backend.h"

namespace crossdesk {

namespace {
// A test profile (common/test_profile.h) keeps the login entry in memory, so it
// never adds, removes or migrates the installed app's real login item.
std::atomic<bool> test_profile_autostart{false};
}  // namespace

bool EnableAutostart(const std::string& app_name) {
  if (platform::TestProfileActive()) {
    test_profile_autostart = true;
    return true;
  }
  const std::string executable_path = platform::GetAutostartExecutablePath();
  return !executable_path.empty() &&
         platform::EnableAutostart(app_name, executable_path);
}

bool DisableAutostart(const std::string& app_name) {
  if (platform::TestProfileActive()) {
    test_profile_autostart = false;
    return true;
  }
  return platform::DisableAutostart(app_name);
}

bool IsAutostartEnabled(const std::string& app_name) {
  if (platform::TestProfileActive()) return test_profile_autostart;
  return platform::IsAutostartEnabled(app_name);
}

#if defined(__APPLE__) || (defined(__linux__) && !defined(__OHOS__))
bool MigrateLegacyAutostart(const std::string& app_name) {
  return platform::TestProfileActive() || platform::MigrateLegacyAutostart(app_name);
}
#endif

}  // namespace crossdesk
