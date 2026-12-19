#ifndef CROSSDESK_GUI_RUNTIME_MATCHED_DISPLAYS_H_
#define CROSSDESK_GUI_RUNTIME_MATCHED_DISPLAYS_H_

#include <display_resolution.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace crossdesk {

// Phía host của "Match my screen": nhớ màn hình nào đang theo cửa sổ của viewer nào. Viewer cuối cùng rời đi
// thì host trả mọi màn hình về chế độ gốc, nhưng khi viewer khác còn xem thì chỉ riêng màn hình mà viewer vừa
// rời đi đã đổi phải trả lại: về chế độ của viewer còn lại, hoặc chế độ trước khi có viewer nào xin. Chỉ dùng
// trên luồng đổi chế độ màn hình của host.
class MatchedDisplays {
 public:
  using Displays = std::vector<DisplayResolutionInfo>;
  static constexpr int kMaxAttempts = 5;
  static constexpr int64_t kRetryMs = 2000;

  // Một viewer vừa được đổi màn hình theo cửa sổ của nó. before và after là các màn hình ngay trước và ngay
  // sau lần đổi; present cho biết viewer đó còn kết nối không.
  void Claim(const std::string& viewer, std::function<bool()> present, const std::string& display_key,
             const Displays& before, const Displays& after) {
    const auto* from = Find(before, display_key);
    const auto* to = Find(after, display_key);
    if (!from || !to) return;
    auto& display = displays_[display_key];
    // Màn hình không ở chế độ của viewer nào: người ngồi ở host đã tự chọn, và đó mới là chế độ phải trả về.
    if (display.claims.empty() || !display.Ours(*from)) display = {Mode(*from)};
    Remove(display, [&](const auto& claim) { return claim.viewer == viewer; });
    display.claims.push_back({viewer, std::move(present), Mode(*to)});
    display.shown = Mode(*to);
    // Lần trả còn dở đã bị thay bằng chế độ này. Nhớ tiếp đích của nó thì khi người ngồi ở host tự chọn đúng kích
    // thước đó, lựa chọn của họ bị coi là lần trả tới trễ và bị đè; nhớ số lần thử thì lần trả sau bỏ cuộc sớm.
    display.returning.reset();
    display.attempts = 0;
  }

  // Một người dùng vừa chọn độ phân giải cố định: màn hình này không còn theo cửa sổ nào nữa.
  void Fix(const std::string& display_key) { displays_.erase(display_key); }

  // Viewer vẫn kết nối nhưng thôi dùng màn hình này. Không giữ gì thì không có gì để trả.
  void Release(const std::string& viewer, const std::string& display_key) {
    const auto found = displays_.find(display_key);
    if (found == displays_.end()) return;
    for (auto& claim : found->second.claims)
      if (claim.viewer == viewer) claim.present = [] { return false; };
  }

  // Mọi viewer đã rời đi, host tự trả tất cả.
  void Clear() { displays_.clear(); }

  // Có màn hình nào đang giữ chế độ của một viewer không còn đó, và đã tới lúc trả chưa.
  bool Abandoned(int64_t now) const {
    return now >= next_return_ && std::any_of(displays_.begin(), displays_.end(), [](const auto& entry) {
             const auto& claims = entry.second.claims;
             return std::any_of(claims.begin(), claims.end(), [](const auto& claim) { return !claim.present(); });
           });
  }

  // Trả những màn hình đó. query() đọc các màn hình lúc này; apply(change, pixel_size) đổi một màn hình và trả
  // về kết quả. Thất bại thì thử lại vài lần rồi thôi, vì viewer cuối cùng rời đi thì host vẫn trả tất cả. Màn
  // hình mà người khác đã đổi sang chế độ khác thì để yên. Trả về số màn hình vừa đổi.
  template <typename Query, typename Apply>
  int Return(int64_t now, Query query, Apply apply) {
    int changed = 0;
    const Displays displays = query();
    next_return_ = 0;
    for (auto entry = displays_.begin(); entry != displays_.end();) {
      auto& display = entry->second;
      auto left = display;
      if (!Remove(left, [](const auto& claim) { return !claim.present(); })) {
        ++entry;
        continue;
      }
      const auto* info = Find(displays, entry->first);
      bool keep = info && display.Ours(*info);
      left.returning.reset();
      if (keep && !display.returning && left.Top().SameSize(Mode(*info))) {
        // Không phải đổi gì, hoặc lần trả trước giờ mới có hiệu lực.
        left.shown = Mode(*info);
      } else if (keep) {
        if (apply(DisplayResolutionChange{info->display_id, entry->first, left.Top().resolution},
                  left.Top().pixel_size)) {
          ++changed;
          left.shown = left.Top();
          // Hệ điều hành có thể chọn một tần số quét khác với lần trước ở cùng kích thước.
          const Displays after = query();
          if (const auto* shown = Find(after, entry->first)) left.shown.refresh_rate = shown->refresh_rate;
        } else if (++display.attempts < kMaxAttempts) {
          display.returning = left.Top();
          next_return_ = now + kRetryMs;
          ++entry;
          continue;
        } else {
          keep = false;
        }
      }
      if (keep && !left.claims.empty()) {
        left.attempts = 0;
        display = std::move(left);
        ++entry;
      } else {
        entry = displays_.erase(entry);
      }
    }
    return changed;
  }

 private:
  struct Mode {
    DisplayResolution resolution;
    std::optional<DisplayResolution> pixel_size;
    double refresh_rate = 0;
    Mode() = default;
    explicit Mode(const DisplayResolutionInfo& info)
        : resolution(info.current), pixel_size(info.pixel_size), refresh_rate(info.refresh_rate) {}
    bool SameSize(const Mode& other) const {
      return resolution == other.resolution && pixel_size == other.pixel_size;
    }
    // Màn hình vẫn đúng như lúc được đặt. Người ngồi ở host có thể chỉ đổi mỗi tần số quét, và đó cũng là ý của họ.
    bool Still(const DisplayResolutionInfo& info) const {
      return SameSize(Mode(info)) && std::abs(refresh_rate - info.refresh_rate) < 0.5;
    }
  };
  struct Holder {
    std::string viewer;
    std::function<bool()> present;
    Mode mode;
  };
  struct Display {
    Mode base;                      // chế độ trước khi có viewer nào xin
    std::vector<Holder> claims;     // người xin sau cùng ở cuối
    Mode shown;                     // chế độ mà ứng dụng để lại màn hình này
    std::optional<Mode> returning;  // lần trả đã gửi mà chưa thấy có hiệu lực: driver Windows có thể đổi xong trễ
    int attempts = 0;
    Mode& Top() { return claims.empty() ? base : claims.back().mode; }
    // Màn hình vẫn ở chế độ do ứng dụng đặt, kể cả khi đó là lần trả trước giờ mới tới.
    bool Ours(const DisplayResolutionInfo& info) {
      if (returning && returning->SameSize(Mode(info))) {
        shown = Mode(info);
        returning.reset();
      }
      return shown.Still(info);
    }
  };

  static const DisplayResolutionInfo* Find(const Displays& displays, const std::string& display_key) {
    const auto found = std::find_if(displays.begin(), displays.end(),
                                    [&](const auto& display) { return display.display_key == display_key; });
    return found == displays.end() ? nullptr : &*found;
  }

  template <typename Predicate>
  static bool Remove(Display& display, Predicate predicate) {
    const auto end = std::remove_if(display.claims.begin(), display.claims.end(), predicate);
    const bool removed = end != display.claims.end();
    display.claims.erase(end, display.claims.end());
    return removed;
  }

  std::map<std::string, Display> displays_;  // theo khoá định danh của màn hình
  int64_t next_return_ = 0;
};

}  // namespace crossdesk

#endif
