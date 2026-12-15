#include "remote_display_settings_store.h"

#include <algorithm>
#include <fstream>

#include <display_resolution_preferences.h>

#include "common/private_file.h"

namespace crossdesk {
namespace {
constexpr std::uintmax_t kMaxStoreBytes = 8 * 1024 * 1024;
}

bool RemoteDisplaySettingsStore::Load(const std::filesystem::path &path) {
  std::lock_guard lock(mutex_);
  path_ = path;
  resolutions_.clear();
  video_.clear();
<<<<<<< db5712e7
  match_screen_.clear();
=======
  toolbars_.clear();
>>>>>>> upstream-v1.7.11-2-20261215
  try {
    if (!std::filesystem::exists(path_)) return true;
    if (std::filesystem::file_size(path_) > kMaxStoreBytes) return false;
    std::ifstream input(path_, std::ios::binary);
    const auto json = nlohmann::json::parse(input);
    if (json.at("version") != 1 || !json.at("devices").is_object())
      return false;
    for (const auto &[device, values] : json.at("devices").items()) {
      std::vector<DisplayResolutionPreference> preferences;
      if (!device.empty() && ReadDisplayResolutionPreferences(values, preferences))
        resolutions_.emplace(device, std::move(preferences));
    }
    const auto video = json.find("video_settings");
    if (video != json.end() && video->is_object()) {
      for (const auto &[device, value] : video->items()) {
        if (device.empty() || !value.is_array() || value.size() != 3 ||
            !std::all_of(value.begin(), value.end(), [](const auto &v) {
              return v.is_number_integer() && v >= 0 && v <= kVideoFrameRates.back();
            })) continue;
        const VideoSettings settings{value[0].get<int>(), value[1].get<int>(),
                                     value[2].get<int>()};
        if (ValidVideoSettings(settings)) video_.emplace(device, settings);
      }
    }
<<<<<<< db5712e7
    const auto match_screen = json.find("match_screen");
    if (match_screen != json.end() && match_screen->is_array()) {
      for (const auto &device : *match_screen)
        if (device.is_string() && !device.get_ref<const std::string &>().empty())
          match_screen_.insert(device.get<std::string>());
=======
    const auto toolbars = json.find("toolbar");
    if (toolbars != json.end() && toolbars->is_object()) {
      for (const auto &[device, value] : toolbars->items()) {
        if (device.empty() || !value.is_object()) continue;
        auto &saved = toolbars_[device];
        const auto read = [&toolbar = value](const char *name, bool &setting) {
          const auto it = toolbar.find(name);
          if (it != toolbar.end() && it->is_boolean()) setting = it->get<bool>();
        };
        read("privacy_screen", saved.privacy_screen);
        read("audio", saved.audio);
        read("fullscreen", saved.fullscreen);
      }
>>>>>>> upstream-v1.7.11-2-20261215
    }
    return true;
  } catch (const std::exception &) {
    return false;
  }
}

std::vector<DisplayResolutionPreference>
RemoteDisplaySettingsStore::GetResolutions(const std::string &device) const {
  std::lock_guard lock(mutex_);
  const auto found = resolutions_.find(device);
  if (found == resolutions_.end()) return {};
  return found->second;
}

bool RemoteDisplaySettingsStore::RememberResolution(
    const std::string &device, const DisplayResolutionPreference &preference) {
  if (device.empty() || !ValidDisplayResolutionPreference(preference))
    return false;
  std::lock_guard lock(mutex_);
  auto updated = resolutions_;
  auto &preferences = updated[device];
  const auto found = std::find_if(preferences.begin(), preferences.end(),
      [&](const auto &saved) { return saved.display_key == preference.display_key; });
  if (found != preferences.end()) {
    if (found->resolution == preference.resolution &&
        found->pixel_size == preference.pixel_size) return true;
    *found = preference;
  } else {
    if (preferences.size() >= kMaxResolutionDisplays)
      preferences.erase(preferences.begin());
    preferences.push_back(preference);
  }
<<<<<<< db5712e7
  if (!Save(updated, video_, match_screen_)) return false;
=======
  if (!Save(updated, video_, toolbars_)) return false;
>>>>>>> upstream-v1.7.11-2-20261215
  resolutions_ = std::move(updated);
  return true;
}

bool RemoteDisplaySettingsStore::MatchesScreen(const std::string &device) const {
  std::lock_guard lock(mutex_);
  return match_screen_.count(device) != 0;
}

bool RemoteDisplaySettingsStore::RememberMatchScreen(const std::string &device, bool enabled) {
  if (device.empty()) return false;
  std::lock_guard lock(mutex_);
  if ((match_screen_.count(device) != 0) == enabled) return true;
  auto updated = match_screen_;
  if (enabled) updated.insert(device);
  else updated.erase(device);
  if (!Save(resolutions_, video_, updated)) return false;
  match_screen_ = std::move(updated);
  return true;
}

std::vector<DisplayResolutionPreference>
RemoteDisplaySettingsStore::StartupResolutions(const std::string &device) const {
  if (MatchesScreen(device)) return {};
  return GetResolutions(device);
}

std::optional<VideoSettings> RemoteDisplaySettingsStore::GetVideoSettings(
    const std::string &device) const {
  std::lock_guard lock(mutex_);
  const auto it = video_.find(device);
  if (it == video_.end()) return {};
  return it->second;
}

bool RemoteDisplaySettingsStore::RememberVideoSettings(
    const std::string &device, const VideoSettings &settings) {
  if (device.empty() || !ValidVideoSettings(settings)) return false;
  std::lock_guard lock(mutex_);
  const auto it = video_.find(device);
  if (it != video_.end() && it->second.quality == settings.quality &&
      it->second.frame_rate == settings.frame_rate &&
      it->second.preference == settings.preference) return true;
  auto updated = video_;
  updated[device] = {settings.quality, settings.frame_rate, settings.preference};
<<<<<<< db5712e7
  if (!Save(resolutions_, updated, match_screen_)) return false;
=======
  if (!Save(resolutions_, updated, toolbars_)) return false;
>>>>>>> upstream-v1.7.11-2-20261215
  video_ = std::move(updated);
  return true;
}

ToolbarPreferences RemoteDisplaySettingsStore::GetToolbarPreferences(
    const std::string &device) const {
  std::lock_guard lock(mutex_);
  const auto it = toolbars_.find(device);
  return it == toolbars_.end() ? ToolbarPreferences{} : it->second;
}

bool RemoteDisplaySettingsStore::RememberToolbarSetting(
    const std::string &device, bool ToolbarPreferences::*setting, bool enabled) {
  if (device.empty() || !setting) return false;
  // Privacy confirmations can arrive while the UI changes audio or fullscreen.
  std::lock_guard lock(mutex_);
  const auto it = toolbars_.find(device);
  if (it != toolbars_.end() && it->second.*setting == enabled) return true;
  auto updated = toolbars_;
  updated[device].*setting = enabled;
  if (!Save(resolutions_, video_, updated)) return false;
  toolbars_ = std::move(updated);
  return true;
}

bool RemoteDisplaySettingsStore::Save(const Resolutions &resolutions,
                                      const VideoPreferences &video,
<<<<<<< db5712e7
                                      const Devices &match_screen) const {
=======
                                      const Toolbars &toolbars) const {
>>>>>>> upstream-v1.7.11-2-20261215
  if (path_.empty()) return false;
  try {
    nlohmann::json json{{"version", 1}, {"devices", nlohmann::json::object()}};
    for (const auto &[id, saved] : resolutions)
      json["devices"][id] = DisplayResolutionPreferencesJson(saved);
    for (const auto &[id, settings] : video)
      json["video_settings"][id] = {settings.quality, settings.frame_rate, settings.preference};
<<<<<<< db5712e7
    if (!match_screen.empty()) json["match_screen"] = match_screen;
=======
    for (const auto &[id, saved] : toolbars)
      json["toolbar"][id] = {{"privacy_screen", saved.privacy_screen},
                             {"audio", saved.audio}, {"fullscreen", saved.fullscreen}};
>>>>>>> upstream-v1.7.11-2-20261215
    const auto text = json.dump(2);
    if (text.size() > kMaxStoreBytes) return false;
    private_file::EnsureDirectory(path_.parent_path());
    private_file::Write(path_, text);
    return true;
  } catch (const std::exception &) {
    return false;
  }
}

} // namespace crossdesk
