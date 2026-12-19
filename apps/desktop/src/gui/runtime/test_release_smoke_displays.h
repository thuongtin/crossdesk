#ifndef CROSSDESK_GUI_RUNTIME_TEST_RELEASE_SMOKE_DISPLAYS_H_
#define CROSSDESK_GUI_RUNTIME_TEST_RELEASE_SMOKE_DISPLAYS_H_

// Chế độ hiển thị của hai màn hình tổng hợp trong cổng smoke phát hành. Chúng đổi được như màn hình thật
// và khung hình đổi cỡ theo, nên smoke kiểm được "Match my screen" từ đầu tới cuối mà không chạm vào
// màn hình nào của máy build.

#include <algorithm>
#include <chrono>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include <display_resolution.h>

#include "runtime/test_release_smoke_core.h"

namespace crossdesk::release_smoke {

static_assert(kExactArea.width == kMinDesktopLongSide && kExactArea.height == kMinDesktopShortSide);

// Màn hình đầu chỉ dựng được kích thước bất kỳ từ lúc một viewer đã đổi nó rồi trả lại, như màn hình headless của
// CrossDesk trên macOS. Nhờ vậy một lượt chạy thử cả màn hình chỉ có danh sách lẫn màn hình dựng được mọi cỡ.
class SyntheticDisplays {
 public:
  // left_over: màn hình đầu đang kẹt ở chế độ mà một lần chạy bị kill giữa phiên để lại. Script đặt sẵn
  // bản ghi khôi phục của lần chạy đó vào hồ sơ, và host phải tự trả màn hình về chế độ gốc.
  SyntheticDisplays(int width, int height, bool left_over)
      : original_{{width, height}, Size(SecondDisplay(width, height))},
        matched_(Size(MatchedMode(width, height))),
        current_{left_over ? matched_ : original_[0], original_[1]} {}

  using Clock = std::chrono::steady_clock;
  static constexpr std::chrono::milliseconds kDriverDelay{250};

  std::vector<DisplayResolutionInfo> Query() const {
    std::lock_guard lock(mutex_);
    std::vector<DisplayResolutionInfo> result;
    for (int index = 0; index < 2; ++index) {
      DisplayResolutionInfo info;
      info.display_id = index;
      info.display_key = Key(index);
      info.current = Shown(index);
      info.modes = Modes(index);
      if (index == 0 && exact_) {
        info.pixel_size = info.current;
        info.custom_limit = original_[0];
      }
      result.push_back(std::move(info));
    }
    return result;
  }

  // late: như driver Windows, nhận lệnh ngay nhưng một lúc sau mới đổi xong, nên host phải chờ rồi kiểm lại.
  bool Apply(const DisplayResolutionChange& change, bool late = false) {
    const auto displays = Query();
    if (std::none_of(displays.begin(), displays.end(),
                     [&](const auto& display) { return SupportsDisplayResolution(display, change); }))
      return false;
    std::lock_guard lock(mutex_);
    FinishLateChange();
    if (late) late_ = LateChange{change.display_id, change.resolution, Clock::now() + kDriverDelay};
    else current_[change.display_id] = change.resolution;
    if (change.display_id != 0) return true;
    if (change.resolution == matched_) asked_ = true;
    else if (asked_) exact_ = true;
    return true;
  }

  std::function<bool()> Capture(const DisplayResolutionChange& change) {
    std::lock_guard lock(mutex_);
    if (change.display_id < 0 || change.display_id > 1 || change.display_key != Key(change.display_id)) return {};
    auto back = change;
    back.resolution = Shown(change.display_id);
    back.pixel_size.reset();  // số pixel của yêu cầu là của kích thước mới
    return [this, back] { return Apply(back); };
  }

  VideoArea Current(int index) const {
    std::lock_guard lock(mutex_);
    const auto shown = Shown(index);
    return {shown.width, shown.height};
  }
  // Màn hình đầu đang ở một chế độ mà viewer phải xin.
  bool Matched() const {
    std::lock_guard lock(mutex_);
    return Shown(0) == matched_ || Shown(0) == Size(kExactArea);
  }
  bool AtOriginal() const {
    std::lock_guard lock(mutex_);
    return Shown(0) == original_[0] && Shown(1) == original_[1];
  }

  // Script ghi bản ghi khôi phục của "lần chạy trước" bằng đúng khoá này.
  static std::string Key(int index) { return "synthetic-" + std::to_string(index + 1); }

 private:
  struct LateChange {
    int display_id;
    DisplayResolution resolution;
    Clock::time_point shown_at;
  };
  DisplayResolution Shown(int index) const {
    const bool arrived = late_ && late_->display_id == index && Clock::now() >= late_->shown_at;
    return arrived ? late_->resolution : current_[index];
  }
  void FinishLateChange() {
    if (late_) current_[late_->display_id] = late_->resolution;
    late_.reset();
  }

  static DisplayResolution Size(VideoArea area) { return {area.width, area.height}; }
  std::vector<DisplayResolution> Modes(int index) const {
    if (index == 0) return {original_[0], matched_};
    return {original_[1]};
  }

  mutable std::mutex mutex_;
  const DisplayResolution original_[2];
  const DisplayResolution matched_;
  DisplayResolution current_[2];
  std::optional<LateChange> late_;
  bool asked_ = false;  // đã có viewer xin chế độ vừa cửa sổ
  bool exact_ = false;
};

}  // namespace crossdesk::release_smoke

#endif  // CROSSDESK_GUI_RUNTIME_TEST_RELEASE_SMOKE_DISPLAYS_H_
