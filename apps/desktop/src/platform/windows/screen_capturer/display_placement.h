#ifndef CROSSDESK_PLATFORM_WINDOWS_DISPLAY_PLACEMENT_H_
#define CROSSDESK_PLATFORM_WINDOWS_DISPLAY_PLACEMENT_H_

#include <functional>
#include <map>
#include <optional>
#include <string>

namespace crossdesk {

struct DisplayPosition {
  long x = 0;
  long y = 0;
  bool operator==(const DisplayPosition& other) const { return x == other.x && y == other.y; }
};

// Windows tự dời màn hình khi cỡ của một màn hình đổi, nên trả chế độ gốc thì phải trả cả vị trí gốc. Nhưng
// người ngồi ở host có thể đã tự xếp lại màn hình trong lúc đó, và chỗ họ chọn phải được giữ. Lớp này phân
// biệt hai việc: vị trí khác với chỗ ứng dụng để lại sau lần đổi gần nhất là do họ xếp.
class DisplayPlacements {
 public:
  using Locate = std::function<std::optional<DisplayPosition>(const std::wstring& device)>;

  // Bắt đầu theo dõi một màn hình, ngay trước khi ứng dụng đổi chế độ của nó lần đầu.
  void Hold(const std::wstring& device, DisplayPosition position) { held_[device] = {position, false}; }
  void Release(const std::wstring& device) { held_.erase(device); }

  // Bọc quanh mọi lần ứng dụng đổi chế độ, vì đổi một màn hình có thể dời cả những màn hình khác.
  template <typename Change>
  bool Around(const Locate& locate, Change change) {
    for (auto& [device, held] : held_) {
      const auto position = locate(device);
      if (position && !(*position == held.left)) held.moved = true;
    }
    const bool changed = change();
    for (auto& [device, held] : held_)
      if (const auto position = locate(device)) held.left = *position;
    return changed;
  }

  // Người ngồi ở host đã tự dời màn hình này. Chỉ đúng khi gọi bên trong Around.
  bool MovedByOwner(const std::wstring& device) const {
    const auto found = held_.find(device);
    return found != held_.end() && found->second.moved;
  }

 private:
  struct Held {
    DisplayPosition left;  // chỗ của màn hình ngay sau lần ứng dụng đổi chế độ gần nhất
    bool moved = false;
  };
  std::map<std::wstring, Held> held_;
};

}  // namespace crossdesk

#endif  // CROSSDESK_PLATFORM_WINDOWS_DISPLAY_PLACEMENT_H_
