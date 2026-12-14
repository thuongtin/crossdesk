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
// xin host đổi bằng đúng thông điệp của menu Resolution, kèm lý do mà host bản cũ bỏ qua. Chỉ màn hình ảo
// mà host báo là dựng được kích thước bất kỳ (custom_limit) mới được xin đúng kích thước và mật độ của
// cửa sổ. Matcher thuộc về kết nối chứ không thuộc về cửa sổ phiên, nên đóng cửa sổ mà kết nối còn thì
// màn hình host vẫn được trả lại; RemoteSession::display_resolution_mutex_ bảo vệ nó.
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

// Một chế độ của host. pixels để trống khi host không cho biết, hoặc khi chọn trong danh sách: ở đó chỉ
// kích thước desktop mới phân biệt được các chế độ.
struct Mode {
  DisplayResolution size;
  std::optional<DisplayResolution> pixels;
  bool Is(const Mode& other) const {
    return size == other.size && (!pixels || !other.pixels || *pixels == *other.pixels);
  }
};

inline Mode CurrentMode(const DisplayResolutionInfo& display) { return {display.current, display.pixel_size}; }

// Cửa sổ phiên nhỏ được chiếu thu nhỏ từ một desktop dùng được, thay vì ép host xuống 640x480.
inline constexpr double kMinLongSide = kMinDesktopLongSide;
inline constexpr double kMinShortSide = kMinDesktopShortSide;
// Host 1x không cho biết tỉ lệ phóng của nó (Windows, Linux). Màn hình viewer HiDPI khi đó được thêm tối
// đa chừng này chỗ làm việc: nét hơn phóng đôi, mà chữ trên host chưa nhỏ tới mức không đọc được.
inline constexpr double kMaxExtraRoom = 4.0 / 3.0;
// Chế độ đang dùng thua chế độ tốt nhất không quá chừng này thì giữ nguyên: mỗi lần đổi chế độ làm màn
// hình thật của host chớp và xáo lại cửa sổ.
inline constexpr double kKeepCurrent = 0.03;
// Màn hình viewer từ hệ số phóng này trở lên thì màn hình ảo của host vẽ chữ ở mật độ 2x.
inline constexpr double kRetinaScale = 1.5;
// Chế độ 2x vượt giới hạn của màn hình ảo thì thu nhỏ desktop tới chừng này rồi mới bỏ mật độ 2x.
inline constexpr double kLeastRetinaRoom = 0.75;
// Bước làm tròn của kích thước tự dựng: bề rộng chia hết cho 8 như mọi chế độ chuẩn, bề cao chẵn cho encoder.
inline constexpr int kExactWidthStep = 8;
inline constexpr int kExactHeightStep = 2;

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

// Chế độ nên dùng trong danh sách host quảng bá; nullopt khi host không quảng bá gì.
inline std::optional<DisplayResolution> ChooseListed(const DisplayResolutionInfo& display, const Area& area) {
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

// Kích thước và mật độ đúng như cửa sổ phiên, cho màn hình ảo mà host dựng được chế độ bất kỳ. Không phụ
// thuộc chế độ đang dùng, nên xin một lần là yên. nullopt khi giới hạn của host không đủ một desktop.
inline std::optional<Mode> ChooseExact(const DisplayResolutionInfo& display, const Area& area) {
  if (!display.custom_limit || area.width <= 0 || area.height <= 0) return std::nullopt;
  const auto fitted = [&](int density) -> std::pair<Mode, double> {
    const double limit_width = display.custom_limit->width / density;
    const double limit_height = display.custom_limit->height / density;
    // Khít từng pixel của cửa sổ quan trọng hơn cỡ chữ: viewer 150% nhận desktop 2x đúng số pixel của nó, không
    // nhận một desktop lớn hơn rồi phải thu nhỏ lại.
    const auto ideal = Ideal({area.width, area.height, std::max(area.scale, double(density))}, density);
    const double shrink = std::min({1.0, limit_width / ideal.first, limit_height / ideal.second});
    // Cửa sổ dẹt hơn mọi desktop dùng được: giữ cạnh ngắn ở mức tối thiểu và chịu viền đen.
    const bool wide = ideal.first >= ideal.second;
    const auto side = [](double value, double least, double most, int step) {
      return int(std::min(std::max(value, least), most) + 1e-6) / step * step;
    };
    const DisplayResolution size{
        side(ideal.first * shrink, wide ? kMinLongSide : kMinShortSide, limit_width, kExactWidthStep),
        side(ideal.second * shrink, wide ? kMinShortSide : kMinLongSide, limit_height, kExactHeightStep)};
    return {Mode{size, DisplayResolution{size.width * density, size.height * density}}, shrink};
  };
  const double scale = std::isfinite(area.scale) ? area.scale : 1.0;
  auto [mode, shrink] = fitted(scale >= kRetinaScale ? 2 : 1);
  if (scale >= kRetinaScale &&
      (shrink < kLeastRetinaRoom || !SupportsCustomResolution(display, mode.size, *mode.pixels)))
    mode = fitted(1).first;
  if (!SupportsCustomResolution(display, mode.size, *mode.pixels)) return std::nullopt;
  return mode;
}

inline std::optional<Mode> Choose(const DisplayResolutionInfo& display, const Area& area) {
  if (const auto exact = ChooseExact(display, area)) return exact;
  const auto listed = ChooseListed(display, area);
  if (!listed) return std::nullopt;
  return Mode{*listed, std::nullopt};
}

// Điều UI biết trong một nhịp.
struct Session {
  bool enabled = false;  // công tắc của thiết bị này đang bật, và cửa sổ phiên đang mở
  bool ready = false;    // đang kết nối
  bool pending = false;  // một yêu cầu đổi độ phân giải đang chờ host trả lời
  int display = 0;       // tab đang chọn
  Area area;             // rỗng khi cửa sổ phiên đang bị thu nhỏ hoặc bị ẩn
  bool control = true;   // false: phiên chỉ xem, không được đổi gì, chỉ trả lại được thứ mình đã đổi
  bool tracked = false;  // host nhớ viewer nào đang giữ màn hình nào, và tự biết chế độ cần trả về
};

// Quyết định lúc nào xin host đổi chế độ. Chỉ xin khi đích của chính viewer này đổi (đổi cỡ cửa sổ, đổi
// tab, vừa bật, vừa kết nối lại), không bao giờ xin vì host đổi: hai viewer cùng bật không giành nhau,
// và người ngồi ở host vẫn tự đổi được màn hình của mình. Màn hình đã vừa sẵn thì vẫn xin một lần, để host
// biết viewer này cũng đang dùng chế độ đó và không trả lại khi viewer kia rời đi.
class Matcher {
 public:
  // Kéo mép cửa sổ tạo ra hàng chục cỡ trung gian, mỗi lần đổi chế độ thì màn hình host chớp.
  static constexpr int64_t kSettleMs = 1000;

  // Gọi mỗi nhịp UI. Trả về yêu cầu cần gửi, hoặc nullopt.
  std::optional<DisplayResolutionChange> Observe(const Session& session,
                                                 const std::vector<DisplayResolutionInfo>& displays, int64_t now) {
    // Mất kết nối thì host đã tự trả lại chế độ gốc: kết nối lại phải xin lại từ đầu, và chế độ của lần
    // kết nối trước không còn là của viewer này nữa.
    if (displays.empty()) *this = Matcher();
    if (!session.enabled) ForgetTarget();
    else for (auto& [_, changed] : changed_) changed.returned = false;
    if (!session.ready || session.pending || displays.empty()) {
      // Yêu cầu đang chờ không xoá đích mới: cửa sổ đổi cỡ trong lúc chờ vẫn được xử lý sau đó.
      if (session.enabled && session.ready && session.control) Aim(session, displays, now);
      return std::nullopt;
    }
    Confirm(displays);
    if (!session.enabled) return Undo(session, displays);
    if (!session.control) return std::nullopt;
    const auto* display = Aim(session, displays, now);
    if (!display || handled_ || now - since_ < kSettleMs) return std::nullopt;
    handled_ = true;
    passive_ = false;
    const auto mode = Choose(*display, session.area);
    if (!mode) return std::nullopt;
    const auto current = CurrentMode(*display);
    // Màn hình không ở chế độ nào viewer này đã đặt: host đã tự trả lại, hoặc người khác vừa đổi. Chế độ
    // cần trả về khi tắt là chế độ đang có, không phải chế độ trước chuỗi yêu cầu cũ.
    auto& changed = changed_[display->display_key];
    if (!changed.Owns(current)) changed.original = changed.applied = current;
    changed.asked = *mode;
    return Request(*display, *mode, DisplayResolutionReason::kFitWindow);
  }

  // Người dùng tự chọn một độ phân giải cố định: đó là chế độ họ muốn, đừng trả về chế độ trước đó.
  void Keep(const std::string& display_key) { changed_.erase(display_key); }

  // Tab vừa tự đi theo màn hình host đang chiếu, vì viewer khác chọn nó. Người dùng viewer này chưa muốn
  // gì mới, nên không đổi chế độ của màn hình người kia đang dùng, cho tới khi cửa sổ đổi cỡ hoặc người
  // dùng tự chọn tab. Điều họ vừa muốn mà chưa kịp xin thì vẫn được xin.
  void Follow(int display) { followed_ = display; }

  // Người dùng bấm chọn một tab. Bấm đúng tab mà cửa sổ vừa tự đi theo thì đích không đổi, nhưng giờ họ
  // đã muốn dùng màn hình đó.
  void Pick() {
    followed_.reset();
    if (passive_) handled_ = passive_ = false;
  }

 private:
  // Số pixel chỉ gửi cho màn hình có custom_limit: host bản cũ nhận đúng thông điệp như trước.
  static DisplayResolutionChange Request(const DisplayResolutionInfo& display, const Mode& mode,
                                         DisplayResolutionReason reason) {
    DisplayResolutionChange change{display.display_id, display.display_key, mode.size, 0, false, reason};
    if (display.custom_limit) change.pixel_size = mode.pixels;
    return change;
  }

  struct Changed {
    Mode original;          // chế độ trước chuỗi yêu cầu của viewer này
    Mode applied;           // chế độ gần nhất đã thấy trên màn hình
    Mode asked;             // chế độ xin gần nhất; host từ chối thì màn hình còn ở applied
    bool returned = false;  // đã xin trả lại từ lúc tắt
    bool Owns(const Mode& mode) const { return mode.Is(applied) || mode.Is(asked); }
  };
  struct Target {
    std::string display_key;
    Area area;
    bool exact = false;  // màn hình này dựng được kích thước bất kỳ
  };

  const DisplayResolutionInfo* Aim(const Session& session, const std::vector<DisplayResolutionInfo>& displays,
                                   int64_t now) {
    const auto found = std::find_if(displays.begin(), displays.end(),
                                    [&](const auto& display) { return display.display_id == session.display; });
    if (found == displays.end() || session.area.width <= 0 || session.area.height <= 0) return nullptr;
    const bool resized = !target_ || !(target_->area == session.area);
    if (resized || target_->display_key != found->display_key) {
      target_ = Target{found->display_key, session.area, found->custom_limit.has_value()};
      since_ = now;
      passive_ = !resized && followed_ == session.display;
      if (!passive_) handled_ = false;
    } else if (target_->exact && !found->custom_limit) {
      // Host thử dựng kích thước chính xác mà không được, nên thôi quảng bá: chọn lại trong danh sách, một lần.
      target_->exact = false;
      since_ = now;
      if (!passive_) handled_ = false;
    }
    followed_.reset();
    return &*found;
  }

  void ForgetTarget() {
    target_.reset();
    followed_.reset();
    handled_ = passive_ = false;
  }

  // Host đã nhận yêu cầu gần nhất: chế độ trước đó không còn là của viewer này nữa.
  void Confirm(const std::vector<DisplayResolutionInfo>& displays) {
    for (const auto& display : displays) {
      const auto found = changed_.find(display.display_key);
      if (found == changed_.end()) continue;
      auto& changed = found->second;
      const auto current = CurrentMode(display);
      if (changed.returned && current.Is(changed.original)) changed_.erase(found);
      else if (current.Is(changed.asked)) changed.applied = current;
    }
  }

  // Vừa tắt giữa phiên, hoặc vừa đóng cửa sổ phiên: trả từng màn hình về chế độ cũ, mỗi màn hình xin
  // đúng một lần. Host từ chối thì vẫn nhớ chế độ cũ cho lần bật rồi tắt sau. Host cũ làm đúng điều được xin,
  // nên màn hình mà người khác đã đổi sang chế độ khác thì để yên; host mới thì luôn báo, nó tự biết phải làm gì.
  std::optional<DisplayResolutionChange> Undo(const Session& session,
                                              const std::vector<DisplayResolutionInfo>& displays) {
    for (const auto& display : displays) {
      const auto found = changed_.find(display.display_key);
      if (found == changed_.end() || found->second.returned) continue;
      auto& changed = found->second;
      changed.returned = true;
      const auto current = CurrentMode(display);
      if (!session.tracked && (!changed.Owns(current) || current.Is(changed.original))) continue;
      auto change = Request(display, changed.original, DisplayResolutionReason::kRelease);
      // Host mới không dùng tới chế độ này, nhưng yêu cầu nào cũng phải mang một chế độ có trong danh sách.
      if (session.tracked && !SupportsDisplayResolution(display, change)) {
        change.resolution = display.current;
        change.pixel_size.reset();
      }
      if (SupportsDisplayResolution(display, change)) return change;
    }
    return std::nullopt;
  }

  std::optional<Target> target_;
  int64_t since_ = 0;
  bool handled_ = false;
  bool passive_ = false;  // đích hiện tại là màn hình mà tab tự đi theo, người dùng chưa chọn
  std::optional<int> followed_;
  std::map<std::string, Changed> changed_;
};

}  // namespace crossdesk::match_screen

#endif
