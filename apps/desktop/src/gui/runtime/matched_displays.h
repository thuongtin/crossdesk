#ifndef CROSSDESK_GUI_RUNTIME_MATCHED_DISPLAYS_H_
#define CROSSDESK_GUI_RUNTIME_MATCHED_DISPLAYS_H_

#include <display_resolution.h>

#include <algorithm>
#include <cstdint>
#include <functional>
#include <map>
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
    if (display.claims.empty() || !Same(display.Top(), from->CurrentPreference()))
      display = {from->CurrentPreference(), {}, 0};
    Remove(display, [&](const auto& claim) { return claim.viewer == viewer; });
    display.claims.push_back({viewer, std::move(present), to->CurrentPreference()});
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

  // Trả những màn hình đó. apply(change, pixel_size) đổi một màn hình và trả về kết quả; thất bại thì thử
  // lại vài lần rồi thôi, vì viewer cuối cùng rời đi thì host vẫn trả tất cả. Màn hình mà người khác đã đổi
  // sang chế độ khác thì để yên. Trả về số màn hình vừa đổi.
  template <typename Apply>
  int Return(int64_t now, const Displays& displays, Apply apply) {
    int changed = 0;
    next_return_ = 0;
    for (auto entry = displays_.begin(); entry != displays_.end();) {
      auto& display = entry->second;
      auto left = display;
      if (!Remove(left, [](const auto& claim) { return !claim.present(); })) {
        ++entry;
        continue;
      }
      const auto* info = Find(displays, entry->first);
      bool keep = info && Same(info->CurrentPreference(), display.Top());
      if (keep && !Same(left.Top(), display.Top())) {
        if (apply(DisplayResolutionChange{info->display_id, entry->first, left.Top().resolution},
                  left.Top().pixel_size)) {
          ++changed;
        } else if (++display.attempts < kMaxAttempts) {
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
  struct Holder {
    std::string viewer;
    std::function<bool()> present;
    DisplayResolutionPreference mode;
  };
  struct Display {
    DisplayResolutionPreference base;  // chế độ trước khi có viewer nào xin
    std::vector<Holder> claims;        // người xin sau cùng ở cuối, và màn hình đang ở chế độ của người đó
    int attempts = 0;
    const DisplayResolutionPreference& Top() const { return claims.empty() ? base : claims.back().mode; }
  };

  static const DisplayResolutionInfo* Find(const Displays& displays, const std::string& display_key) {
    const auto found = std::find_if(displays.begin(), displays.end(),
                                    [&](const auto& display) { return display.display_key == display_key; });
    return found == displays.end() ? nullptr : &*found;
  }

  static bool Same(const DisplayResolutionPreference& one, const DisplayResolutionPreference& other) {
    return one.resolution == other.resolution && one.pixel_size == other.pixel_size;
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
