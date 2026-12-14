#ifndef CROSSDESK_GUI_RUNTIME_MATCH_SCREEN_H_
#define CROSSDESK_GUI_RUNTIME_MATCH_SCREEN_H_

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <display_resolution.h>

// "Match my screen": viewer chọn trong các chế độ host quảng bá chế độ hợp với cửa sổ phiên nhất, rồi
// xin host đổi bằng đúng thông điệp của menu Resolution. Không có gì mới trên đường truyền, nên host
// bản cũ cũng dùng được. Chỉ chạy trên luồng UI.
namespace crossdesk::match_screen {

// Vùng hình của cửa sổ phiên, tính bằng pixel vật lý, và hệ số phóng của màn hình viewer.
struct Area {
  int width = 0;
  int height = 0;
  double scale = 1.0;
  bool operator==(const Area& other) const {
    return width == other.width && height == other.height && scale == other.scale;
  }
};

// Desktop nhỏ hơn mức này thì hộp thoại của hệ điều hành không đủ chỗ: cửa sổ phiên nhỏ được chiếu thu
// nhỏ từ một desktop dùng được, thay vì ép host xuống 640x480.
inline constexpr double kMinLongSide = 1024;
inline constexpr double kMinShortSide = 600;
// Host 1x không cho biết tỉ lệ phóng của nó (Windows, Linux). Màn hình viewer HiDPI khi đó được thêm tối
// đa chừng này chỗ làm việc: nét hơn phóng đôi, mà chữ trên host chưa nhỏ tới mức không đọc được.
inline constexpr double kMaxExtraRoom = 4.0 / 3.0;
// Chế độ đang dùng thua chế độ tốt nhất không quá chừng này thì giữ nguyên: mỗi lần đổi chế độ làm màn
// hình thật của host chớp và xáo lại cửa sổ.
inline constexpr double kKeepCurrent = 0.03;

inline bool Usable(double width, double height) {
  return std::max(width, height) >= kMinLongSide && std::min(width, height) >= kMinShortSide;
}

// Số pixel trên một điểm của desktop host: 2 với Retina. Không rõ thì coi là 1.
inline double HostDensity(const DisplayResolutionInfo& display) {
  if (!display.pixel_size || !ValidDisplayResolution(*display.pixel_size) || !ValidDisplayResolution(display.current))
    return 1.0;
  return std::clamp(double(display.pixel_size->width) / display.current.width, 1.0, 4.0);
}

// Kích thước desktop lý tưởng cho vùng hình, theo đơn vị của danh sách chế độ.
inline std::pair<double, double> Ideal(const Area& area, double host_density) {
  const double scale = std::clamp(std::isfinite(area.scale) ? area.scale : 1.0, 0.5, 8.0);
  const double room = std::clamp(scale / host_density, 1.0, kMaxExtraRoom);
  double width = std::max(area.width, 1) / scale * room;
  double height = std::max(area.height, 1) / scale * room;
  const double grow = std::max({1.0, kMinLongSide / std::max(width, height), kMinShortSide / std::min(width, height)});
  return {width * grow, height * grow};
}

// Độ lệch của một chế độ so với lý tưởng. Sai hình dạng (viền đen) nặng hơn sai kích thước (co giãn).
inline double Misfit(const DisplayResolution& mode, const std::pair<double, double>& ideal) {
  const double width = std::log(mode.width / ideal.first);
  const double height = std::log(mode.height / ideal.second);
  return 2.0 * std::abs(width - height) + 0.5 * std::abs(width + height);
}

// Chế độ nên dùng, luôn nằm trong danh sách host quảng bá; nullopt khi host không quảng bá gì.
inline std::optional<DisplayResolution> Choose(const DisplayResolutionInfo& display, const Area& area) {
  if (area.width <= 0 || area.height <= 0) return std::nullopt;
  const auto ideal = Ideal(area, HostDensity(display));
  const bool any_usable = std::any_of(display.modes.begin(), display.modes.end(),
                                      [](const auto& mode) { return Usable(mode.width, mode.height); });
  std::optional<DisplayResolution> best;
  double best_misfit = 0;
  std::optional<double> current_misfit;
  for (const auto& mode : display.modes) {
    if (!ValidDisplayResolution(mode) || (any_usable && !Usable(mode.width, mode.height))) continue;
    const double misfit = Misfit(mode, ideal);
    if (mode == display.current) current_misfit = misfit;
    if (best && misfit >= best_misfit) continue;
    best = mode;
    best_misfit = misfit;
  }
  if (current_misfit && *current_misfit <= best_misfit + kKeepCurrent) return display.current;
  return best;
}

// Điều UI biết trong một nhịp.
struct Session {
  bool enabled = false;  // công tắc của thiết bị này
  bool ready = false;    // đang kết nối, được quyền điều khiển và cửa sổ phiên đang chiếu hình
  bool pending = false;  // một yêu cầu đổi độ phân giải đang chờ host trả lời
  int display = 0;       // tab đang chọn
  Area area;
};

// Quyết định lúc nào xin host đổi chế độ. Chỉ xin khi đích của chính viewer này đổi (đổi cỡ cửa sổ, đổi
// tab, vừa bật, vừa kết nối lại), không bao giờ xin vì host đổi: hai viewer cùng bật không giành nhau,
// và người ngồi ở host vẫn tự đổi được màn hình của mình.
class Matcher {
 public:
  // Kéo mép cửa sổ tạo ra hàng chục cỡ trung gian, mỗi lần đổi chế độ thì màn hình host chớp.
  static constexpr int64_t kSettleMs = 1000;

  // Gọi mỗi nhịp UI. Trả về yêu cầu cần gửi, hoặc nullopt.
  std::optional<DisplayResolutionChange> Observe(const Session& session,
                                                 const std::vector<DisplayResolutionInfo>& displays, int64_t now) {
    // Mất kết nối thì host đã tự trả lại chế độ gốc, nên kết nối lại phải xin lại từ đầu.
    if (!session.enabled || displays.empty()) target_.reset();
    if (!session.ready || session.pending || displays.empty()) {
      // Yêu cầu đang chờ không xoá đích mới: cửa sổ đổi cỡ trong lúc chờ vẫn được xử lý sau đó.
      if (session.enabled && session.ready) Aim(session, displays, now);
      return std::nullopt;
    }
    if (!session.enabled) return Undo(displays);
    const auto* display = Aim(session, displays, now);
    if (!display || handled_ || now - since_ < kSettleMs) return std::nullopt;
    handled_ = true;
    const auto mode = Choose(*display, session.area);
    if (!mode || *mode == display->current) return std::nullopt;
    // Màn hình không còn ở chế độ viewer này đã xin: host từ chối, đã tự trả lại, hoặc người khác vừa đổi.
    // Chế độ cần trả về khi tắt là chế độ đang có, không phải chế độ của lần xin cũ.
    auto& changed = changed_[display->display_key];
    if (!(changed.applied == display->current)) changed.original = display->current;
    changed.applied = *mode;
    return DisplayResolutionChange{display->display_id, display->display_key, *mode};
  }

  // Người dùng tự chọn một độ phân giải cố định: đó là chế độ họ muốn, đừng trả về chế độ trước đó.
  void Keep(const std::string& display_key) { changed_.erase(display_key); }

 private:
  struct Changed {
    DisplayResolution original;  // chế độ trước chuỗi yêu cầu của viewer này
    DisplayResolution applied;   // chế độ viewer này xin gần nhất
  };
  struct Target {
    std::string display_key;
    Area area;
  };

  const DisplayResolutionInfo* Aim(const Session& session, const std::vector<DisplayResolutionInfo>& displays,
                                   int64_t now) {
    const auto found = std::find_if(displays.begin(), displays.end(),
                                    [&](const auto& display) { return display.display_id == session.display; });
    if (found == displays.end() || session.area.width <= 0 || session.area.height <= 0) return nullptr;
    if (!target_ || target_->display_key != found->display_key || !(target_->area == session.area)) {
      target_ = Target{found->display_key, session.area};
      since_ = now;
      handled_ = false;
    }
    return &*found;
  }

  // Vừa tắt giữa phiên: trả từng màn hình về chế độ cũ, mỗi màn hình xin đúng một lần. Màn hình mà người
  // khác đã đổi sang chế độ khác thì để yên.
  std::optional<DisplayResolutionChange> Undo(const std::vector<DisplayResolutionInfo>& displays) {
    while (!changed_.empty()) {
      const auto [key, changed] = *changed_.begin();
      changed_.erase(changed_.begin());
      const auto found = std::find_if(displays.begin(), displays.end(),
                                      [&, &key = key](const auto& display) { return display.display_key == key; });
      if (found == displays.end() || !(found->current == changed.applied) || found->current == changed.original)
        continue;
      const DisplayResolutionChange change{found->display_id, key, changed.original};
      if (SupportsDisplayResolution(*found, change)) return change;
    }
    return std::nullopt;
  }

  std::optional<Target> target_;
  int64_t since_ = 0;
  bool handled_ = false;
  std::map<std::string, Changed> changed_;
};

}  // namespace crossdesk::match_screen

#endif
