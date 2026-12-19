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
// biệt hai việc: vị trí khác với chỗ ứng dụng để lại sau lần đổi gần nhất là do họ xếp. Chỗ họ chọn được ghi
// lại, vì những lần đổi sau đó vẫn có thể làm Windows dời màn hình đi khỏi chỗ ấy.
class DisplayPlacements {
 public:
  using Locate = std::function<std::optional<DisplayPosition>(const std::wstring& device)>;

  // Bắt đầu theo dõi một màn hình, ngay trước khi ứng dụng đổi chế độ của nó lần đầu. Màn hình đang được theo
  // dõi rồi thì trả về false và giữ nguyên chỗ người ngồi ở host đã chọn.
  bool Hold(const std::wstring& device, DisplayPosition position) {
    return held_.try_emplace(device, Held{position, std::nullopt}).second;
  }
  void Release(const std::wstring& device) { held_.erase(device); }

  // Bọc quanh mọi lần ứng dụng đổi chế độ, vì đổi một màn hình có thể dời cả những màn hình khác.
  // settles_later, hỏi sau khi đổi: còn lệnh mà Windows đã nhận nhưng chưa đổi xong không. Còn thì chỗ lệch thấy
  // được từ lúc này tới lần Settle hoặc Around kế tiếp là do Windows dời, không phải do người ngồi ở host xếp.
  template <typename Change>
  bool Around(const Locate& locate, Change change, const std::function<bool()>& settles_later = {}) {
    if (settling_) {
      Settle(locate);
    } else {
      for (auto& [device, held] : held_) {
        const auto position = locate(device);
        if (position && !(*position == held.left)) held.chosen = position;
      }
    }
    const bool changed = change();
    Settle(locate);
    settling_ = settles_later && settles_later();
    return changed;
  }

  // Windows đã đổi xong: chỗ của các màn hình lúc này là chỗ ứng dụng để lại.
  void Settle(const Locate& locate) {
    settling_ = false;
    for (auto& [device, held] : held_)
      if (const auto position = locate(device)) held.left = *position;
  }

  // Chỗ mà người ngồi ở host đã tự dời màn hình này tới, nếu có. Chỉ đúng khi gọi bên trong Around.
  std::optional<DisplayPosition> ChosenByOwner(const std::wstring& device) const {
    const auto found = held_.find(device);
    return found == held_.end() ? std::nullopt : found->second.chosen;
  }

 private:
  struct Held {
    DisplayPosition left;  // chỗ của màn hình ngay sau lần ứng dụng đổi chế độ gần nhất
    std::optional<DisplayPosition> chosen;
  };
  std::map<std::wstring, Held> held_;
  bool settling_ = false;
};

}  // namespace crossdesk

#endif  // CROSSDESK_PLATFORM_WINDOWS_DISPLAY_PLACEMENT_H_
