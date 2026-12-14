#ifndef CROSSDESK_GUI_RUNTIME_TEST_RELEASE_SMOKE_DISPLAYS_H_
#define CROSSDESK_GUI_RUNTIME_TEST_RELEASE_SMOKE_DISPLAYS_H_

// Chế độ hiển thị của hai màn hình tổng hợp trong cổng smoke phát hành. Chúng đổi được như màn hình thật
// và khung hình đổi cỡ theo, nên smoke kiểm được "Match my screen" từ đầu tới cuối mà không chạm vào
// màn hình nào của máy build.

#include <algorithm>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

#include <display_resolution.h>

#include "runtime/test_release_smoke_core.h"

namespace crossdesk::release_smoke {

class SyntheticDisplays {
 public:
  // left_over: màn hình đầu đang kẹt ở chế độ mà một lần chạy bị kill giữa phiên để lại. Script đặt sẵn
  // bản ghi khôi phục của lần chạy đó vào hồ sơ, và host phải tự trả màn hình về chế độ gốc.
  SyntheticDisplays(int width, int height, bool left_over)
      : original_{{width, height}, Size(SecondDisplay(width, height))},
        matched_(Size(MatchedMode(width, height))),
        current_{left_over ? matched_ : original_[0], original_[1]} {}

  std::vector<DisplayResolutionInfo> Query() const {
    std::lock_guard lock(mutex_);
    std::vector<DisplayResolutionInfo> result;
    for (int index = 0; index < 2; ++index) {
      DisplayResolutionInfo info;
      info.display_id = index;
      info.display_key = Key(index);
      info.current = current_[index];
      info.modes = Modes(index);
      result.push_back(std::move(info));
    }
    return result;
  }

  bool Apply(const DisplayResolutionChange& change) {
    std::lock_guard lock(mutex_);
    if (change.display_id < 0 || change.display_id > 1 || change.display_key != Key(change.display_id)) return false;
    const auto modes = Modes(change.display_id);
    if (std::find(modes.begin(), modes.end(), change.resolution) == modes.end()) return false;
    current_[change.display_id] = change.resolution;
    return true;
  }

  std::function<bool()> Capture(const DisplayResolutionChange& change) {
    std::lock_guard lock(mutex_);
    if (change.display_id < 0 || change.display_id > 1 || change.display_key != Key(change.display_id)) return {};
    auto back = change;
    back.resolution = current_[change.display_id];
    return [this, back] { return Apply(back); };
  }

  VideoArea Current(int index) const {
    std::lock_guard lock(mutex_);
    return {current_[index].width, current_[index].height};
  }
  // Màn hình đầu đang ở chế độ mà viewer phải xin.
  bool Matched() const {
    std::lock_guard lock(mutex_);
    return current_[0] == matched_;
  }
  bool AtOriginal() const {
    std::lock_guard lock(mutex_);
    return current_[0] == original_[0] && current_[1] == original_[1];
  }

  // Script ghi bản ghi khôi phục của "lần chạy trước" bằng đúng khoá này.
  static std::string Key(int index) { return "synthetic-" + std::to_string(index + 1); }

 private:
  static DisplayResolution Size(VideoArea area) { return {area.width, area.height}; }
  std::vector<DisplayResolution> Modes(int index) const {
    if (index == 0) return {original_[0], matched_};
    return {original_[1]};
  }

  mutable std::mutex mutex_;
  const DisplayResolution original_[2];
  const DisplayResolution matched_;
  DisplayResolution current_[2];
};

}  // namespace crossdesk::release_smoke

#endif  // CROSSDESK_GUI_RUNTIME_TEST_RELEASE_SMOKE_DISPLAYS_H_
