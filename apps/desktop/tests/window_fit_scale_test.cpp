#include <cmath>
#include <cstddef>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "application/window_geometry.h"

namespace {

using crossdesk::window_geometry::FitScale;
using crossdesk::window_geometry::kMinFitScale;
using crossdesk::window_geometry::Placement;
using crossdesk::window_geometry::PlacementRequest;
using crossdesk::window_geometry::PlaceWindow;
using crossdesk::window_geometry::Point;
using crossdesk::window_geometry::PreferredSizeKeeper;
using crossdesk::window_geometry::Rect;
using crossdesk::window_geometry::Size;
using crossdesk::window_geometry::WorkArea;

int failures = 0;

bool Expect(bool condition, const std::string& message) {
  if (condition) return true;
  // Chỉ in vài lỗi đầu để log ngắn gọn nhưng vẫn đếm hết.
  if (++failures <= 20) std::cerr << message << '\n';
  return false;
}

bool Near(float actual, float expected) {
  return std::fabs(actual - expected) < 0.005f;
}

// Canvas thiết kế của MainWindow (khớp main_window.slint): cửa sổ kết nối
// 960x650, DeskHub tối thiểu 640x448; thanh tiêu đề tự vẽ của Linux cao 32.
constexpr float kConnectionWidth = 960.0f;
constexpr float kConnectionHeight = 650.0f;
constexpr float kDeskHubMinWidth = 640.0f;
constexpr float kDeskHubMinHeight = 448.0f;
constexpr float kLinuxTitlebar = 32.0f;

// Mô hình hóa một nền tảng: đơn vị desktop, chỗ khung gốc và phần màn hình bị
// menu bar, taskbar, dock chiếm (đơn vị logic).
struct Platform {
  const char* name;
  bool desktop_in_points;  // macOS: desktop SDL tính bằng point.
  Size frame;              // Khung gốc quanh client, logic.
  float titlebar_in_canvas;  // Thanh tiêu đề tự vẽ nằm trong canvas.
  float inset_top, inset_bottom, inset_left;
};

const std::vector<Platform>& Platforms() {
  static const std::vector<Platform> platforms = {
      // macOS: menu bar 25pt, dock 70pt, thanh tiêu đề gốc 28pt.
      {"macos", true, {0, 28}, 0, 25, 70, 0},
      // macOS với dock bên trái.
      {"macos-left-dock", true, {0, 28}, 0, 25, 0, 64},
      // Windows: taskbar 48, khung overlapped 16x39.
      {"windows", false, {16, 39}, 0, 0, 48, 0},
      // Windows với taskbar dọc bên trái.
      {"windows-left-taskbar", false, {16, 39}, 0, 0, 0, 62},
      // Linux X11 với thanh tiêu đề tự vẽ và panel trên 32.
      {"linux", false, {0, 0}, kLinuxTitlebar, 32, 0, 0},
      // Linux với khung gốc của window manager.
      {"linux-native-frame", false, {16, 40}, 0, 0, 0, 0},
  };
  return platforms;
}

struct Screen {
  int width, height;  // Pixel vật lý.
};

const std::vector<Screen>& Screens() {
  static const std::vector<Screen> screens = {
      {1280, 720},  {1280, 800},  {1366, 768},  {1440, 900},  {1536, 864},
      {1600, 900},  {1680, 1050}, {1920, 1080}, {1920, 1200}, {2560, 1440},
      {2560, 1600}, {2880, 1800}, {3840, 2160}};
  return screens;
}

constexpr float kScales[] = {1.0f, 1.25f, 1.5f, 2.0f};

// Vùng làm việc của một màn hình đặt tại origin_x (pixel) theo đơn vị desktop.
WorkArea MakeArea(const Platform& platform, const Screen& screen, float scale,
                  float origin_x, bool primary) {
  const float unit = platform.desktop_in_points ? 1.0f : scale;
  const float width = platform.desktop_in_points ? screen.width / scale
                                                 : static_cast<float>(screen.width);
  const float height = platform.desktop_in_points
                           ? screen.height / scale
                           : static_cast<float>(screen.height);
  const float x = platform.desktop_in_points ? origin_x / scale : origin_x;
  // SDL_Rect là số nguyên, như SDL_GetDisplayUsableBounds trả về.
  WorkArea area;
  area.bounds = {std::round(x + platform.inset_left * unit),
                 std::round(platform.inset_top * unit),
                 std::floor(width - platform.inset_left * unit),
                 std::floor(height -
                            (platform.inset_top + platform.inset_bottom) * unit)};
  area.scale = unit;
  area.primary = primary;
  return area;
}

std::string Describe(const Platform& platform, const Screen& screen,
                     float scale, const char* what) {
  std::ostringstream out;
  out << platform.name << ' ' << screen.width << 'x' << screen.height << '@'
      << scale << ": " << what;
  return out.str();
}

// Khung ngoài của một vị trí đặt, đơn vị desktop.
Rect Outer(const Placement& placement, Size frame) {
  return {placement.position.x, placement.position.y,
          (placement.client.width + frame.width) * placement.scale,
          (placement.client.height + frame.height) * placement.scale};
}

bool Inside(const Rect& inner, const Rect& outer) {
  constexpr float kTolerance = 0.01f;
  return inner.x >= outer.x - kTolerance && inner.y >= outer.y - kTolerance &&
         inner.x + inner.width <= outer.x + outer.width + kTolerance &&
         inner.y + inner.height <= outer.y + outer.height + kTolerance;
}

void CheckFitScaleExamples() {
  // Chỗ cho khung gốc: 16 x 40 đơn vị logic. Canvas thiết kế: 960 x 650.
  constexpr float kFrameWidth = 16.0f;
  constexpr float kFrameHeight = 40.0f;
  // 1920x1080 ở 100% với taskbar 40 px: vùng logic 1920x1040, vừa nguyên.
  Expect(FitScale(1920, 1040, kFrameWidth, kFrameHeight, kConnectionWidth,
                  kConnectionHeight) == 1.0f,
         "1080p at 100% must keep the design size");
  // 1366x768 ở 125% với taskbar 48 px: vùng logic 1092.8 x 576.
  Expect(Near(FitScale(1366 / 1.25f, (768 - 48) / 1.25f, kFrameWidth,
                       kFrameHeight, kConnectionWidth, kConnectionHeight),
              0.825f),
         "1366x768 at 125% must scale to about 0.825");
  // 1920x1080 ở 150% với taskbar 48 px: vùng logic 1280 x 688.
  Expect(Near(FitScale(1920 / 1.5f, (1080 - 48) / 1.5f, kFrameWidth,
                       kFrameHeight, kConnectionWidth, kConnectionHeight),
              0.997f),
         "1080p at 150% must be nearly unscaled");
  // 1280x720 ở 200% với taskbar 48 logic: vùng logic 640 x 312 cần khoảng 0.42.
  Expect(Near(FitScale(640, 312, kFrameWidth, kFrameHeight, kConnectionWidth,
                       kConnectionHeight),
              (312 - kFrameHeight) / kConnectionHeight),
         "1280x720 at 200% must shrink below half size to fit");
  // Đầu vào suy biến không bao giờ xuống dưới sàn.
  Expect(FitScale(100, 80, kFrameWidth, kFrameHeight, kConnectionWidth,
                  kConnectionHeight) == kMinFitScale,
         "scale must not drop below the floor");
  // Đầu vào sai thì giữ kích thước thiết kế.
  Expect(FitScale(0, 0, kFrameWidth, kFrameHeight, kConnectionWidth,
                  kConnectionHeight) == 1.0f,
         "invalid work area must keep the design size");

  // Vị trí đã lưu là đơn vị logic (từ v1.7.10), cửa sổ ở scale 2.
  using crossdesk::window_geometry::DesktopScale;
  // macOS: desktop SDL là point của AppKit, trùng đơn vị logic, không nhân scale.
  Expect(DesktopScale(true, 2.0f, 1.0f) == 1.0f &&
             DesktopScale(true, 2.0f, 2.0f) == 1.0f,
         "saved logical position must map 1:1 onto an AppKit point desktop");
  // Windows và X11: desktop SDL là pixel, phải nhân với scale.
  Expect(DesktopScale(false, 2.0f, 1.0f) == 2.0f &&
             DesktopScale(false, 1.25f, 1.0f) == 1.25f,
         "saved logical position must be scaled onto a pixel desktop");
  // Wayland: desktop SDL là point, pixel_density bằng scale.
  Expect(DesktopScale(false, 2.0f, 2.0f) == 1.0f,
         "a point desktop with pixel density must not be scaled twice");
  // Đầu vào hỏng giữ tỷ lệ 1 thay vì đẩy cửa sổ ra ngoài desktop.
  Expect(DesktopScale(false, 0.0f, 0.0f) == 1.0f &&
             DesktopScale(false, std::nanf(""), 1.0f) == 1.0f,
         "invalid scales must fall back to 1");
}

// Canvas (cửa sổ kết nối và mức tối thiểu của DeskHub) nhân fit-scale cộng khung
// gốc phải vừa vùng làm việc logic của mọi màn hình được hỗ trợ.
void CheckFitScaleProperty() {
  for (const auto& platform : Platforms()) {
    for (const auto& screen : Screens()) {
      for (const float scale : kScales) {
        const auto area = MakeArea(platform, screen, scale, 0, true);
        const float usable_width = area.bounds.width / area.scale;
        const float usable_height = area.bounds.height / area.scale;
        const struct {
          const char* name;
          float width, height;
        } canvases[] = {
            {"connection", kConnectionWidth,
             kConnectionHeight + platform.titlebar_in_canvas},
            {"deskhub", kDeskHubMinWidth,
             kDeskHubMinHeight + platform.titlebar_in_canvas},
        };
        for (const auto& canvas : canvases) {
          const float fit =
              FitScale(usable_width, usable_height, platform.frame.width,
                       platform.frame.height, canvas.width, canvas.height);
          const auto label = Describe(platform, screen, scale, canvas.name);
          Expect(fit > kMinFitScale, label + " fit-scale hit the floor");
          Expect(canvas.width * fit + platform.frame.width <=
                         usable_width + 0.01f &&
                     canvas.height * fit + platform.frame.height <=
                         usable_height + 0.01f,
                 label + " canvas does not fit the work area");
          // Không thu nhỏ khi không cần: hoặc giữ nguyên, hoặc chạm đúng một cạnh.
          const bool fills =
              std::fabs(canvas.width * fit + platform.frame.width -
                        usable_width) < 0.05f ||
              std::fabs(canvas.height * fit + platform.frame.height -
                        usable_height) < 0.05f;
          Expect(fit == 1.0f || fills, label + " canvas shrank more than needed");
        }
      }
    }
  }
}

struct SavedPosition {
  const char* name;
  // Tính vị trí đã lưu (logic) từ vùng làm việc và kích thước khung ngoài
  // (logic); trống là chưa có vị trí đã lưu.
  std::optional<Point> (*make)(const WorkArea&, Size outer);
};

const std::vector<SavedPosition>& SavedPositions() {
  static const std::vector<SavedPosition> positions = {
      {"none", [](const WorkArea&, Size) { return std::optional<Point>(); }},
      {"top-left",
       [](const WorkArea& area, Size) {
         return std::optional<Point>(
             Point{area.bounds.x / area.scale, area.bounds.y / area.scale});
       }},
      {"centered",
       [](const WorkArea& area, Size outer) {
         return std::optional<Point>(Point{
             (area.bounds.x + area.bounds.width / 2) / area.scale -
                 outer.width / 2,
             (area.bounds.y + area.bounds.height / 2) / area.scale -
                 outer.height / 2});
       }},
      {"past-right-edge",
       [](const WorkArea& area, Size) {
         return std::optional<Point>(
             Point{(area.bounds.x + area.bounds.width) / area.scale - 100,
                   (area.bounds.y + 40) / area.scale});
       }},
      {"past-bottom-edge",
       [](const WorkArea& area, Size) {
         return std::optional<Point>(
             Point{(area.bounds.x + 40) / area.scale,
                   (area.bounds.y + area.bounds.height) / area.scale - 80});
       }},
      {"negative",
       [](const WorkArea& area, Size outer) {
         return std::optional<Point>(
             Point{area.bounds.x / area.scale - outer.width / 2,
                   area.bounds.y / area.scale - 20});
       }},
      {"under-menu-bar",
       [](const WorkArea& area, Size) {
         return std::optional<Point>(
             Point{(area.bounds.x + 10) / area.scale, 0});
       }},
      {"removed-display",
       [](const WorkArea& area, Size) {
         return std::optional<Point>(
             Point{(area.bounds.x + area.bounds.width) / area.scale + 4000,
                   (area.bounds.y + 200) / area.scale});
       }},
  };
  return positions;
}

void CheckPlacement(const std::vector<WorkArea>& areas,
                    const PlacementRequest& request,
                    std::optional<std::size_t> expected_area,
                    const std::string& label) {
  const auto placement = PlaceWindow(areas, request);
  if (!Expect(placement.has_value(), label + " has no placement")) return;
  const auto& area = areas[placement->area];
  if (expected_area)
    Expect(placement->area == *expected_area, label + " chose the wrong display");
  const float scale = placement->scale;
  const Rect outer = Outer(*placement, request.frame);
  const float min_outer_width =
      (std::min(request.min_client.width, request.client.width) +
       request.frame.width) * scale;
  const float min_outer_height =
      (std::min(request.min_client.height, request.client.height) +
       request.frame.height) * scale;
  const bool min_fits = min_outer_width <= area.bounds.width &&
                        min_outer_height <= area.bounds.height;
  if (min_fits) {
    std::ostringstream geometry;
    geometry << " outer=" << outer.x << ',' << outer.y << ' ' << outer.width
             << 'x' << outer.height << " area=" << area.bounds.x << ','
             << area.bounds.y << ' ' << area.bounds.width << 'x'
             << area.bounds.height;
    Expect(Inside(outer, area.bounds),
           label + " window is outside the work area" + geometry.str());
  }
  // Client không bao giờ lớn hơn yêu cầu và không nhỏ hơn mức tối thiểu.
  Expect(placement->client.width <= request.client.width + 0.001f &&
             placement->client.height <= request.client.height + 0.001f,
         label + " client grew");
  Expect(placement->client.width + 0.001f >=
                 std::min(request.min_client.width, request.client.width) &&
             placement->client.height + 0.001f >=
                 std::min(request.min_client.height, request.client.height),
         label + " client shrank below its minimum");
  // Kích thước vừa thì giữ nguyên; không vừa thì lấp đầy đúng chiều bị kẹp.
  const float fits_width =
      (request.client.width + request.frame.width) * scale <= area.bounds.width;
  const float fits_height = (request.client.height + request.frame.height) *
                                scale <= area.bounds.height;
  if (fits_width)
    Expect(placement->client.width == request.client.width,
           label + " shrank a client width that fits");
  else if (min_fits)
    Expect(outer.width > area.bounds.width - 1.01f,
           label + " shrank the client width more than needed");
  if (fits_height)
    Expect(placement->client.height == request.client.height,
           label + " shrank a client height that fits");
  else if (min_fits)
    Expect(outer.height > area.bounds.height - 1.01f,
           label + " shrank the client height more than needed");
  // Cửa sổ đã vừa và nằm trọn trong vùng làm việc thì không bị di chuyển.
  if (request.position && fits_width && fits_height) {
    const float anchor_scale = request.position_scale.value_or(scale);
    const Rect saved{request.position->x * anchor_scale,
                     request.position->y * anchor_scale,
                     (request.client.width + request.frame.width) * scale,
                     (request.client.height + request.frame.height) * scale};
    if (Inside(saved, area.bounds) &&
        saved.x == std::round(saved.x) && saved.y == std::round(saved.y))
      Expect(placement->position.x == saved.x &&
                 placement->position.y == saved.y,
             label + " moved a window that already fits");
  }
}

// Mỗi màn hình × scale × nền tảng × kích thước đã lưu × vị trí đã lưu.
void CheckPlacementProperty() {
  for (const auto& platform : Platforms()) {
    for (const auto& screen : Screens()) {
      for (const float scale : kScales) {
        const std::vector<WorkArea> areas = {
            MakeArea(platform, screen, scale, 0, true)};
        const auto& area = areas.front();
        const float usable_width = area.bounds.width / area.scale;
        const float usable_height = area.bounds.height / area.scale;
        const float deskhub_fit = FitScale(
            usable_width, usable_height, platform.frame.width,
            platform.frame.height, kDeskHubMinWidth,
            kDeskHubMinHeight + platform.titlebar_in_canvas);
        const Size deskhub_min{
            kDeskHubMinWidth * deskhub_fit,
            (kDeskHubMinHeight + platform.titlebar_in_canvas) * deskhub_fit};
        const float connection_fit = FitScale(
            usable_width, usable_height, platform.frame.width,
            platform.frame.height, kConnectionWidth,
            kConnectionHeight + platform.titlebar_in_canvas);
        const Size connection{
            kConnectionWidth * connection_fit,
            (kConnectionHeight + platform.titlebar_in_canvas) * connection_fit};
        // Kích thước DeskHub đã lưu: mặc định 960x720 gồm khung, nhỏ, đúng bằng
        // vùng làm việc, lớn hơn màn hình và kích thước của một màn hình 4K.
        const struct {
          const char* name;
          Size client;
        } saved_sizes[] = {
            {"default", {960 - platform.frame.width, 720 - platform.frame.height}},
            {"minimum", deskhub_min},
            {"work-area",
             {usable_width - platform.frame.width,
              usable_height - platform.frame.height}},
            {"wider", {usable_width + 200, 500}},
            {"taller", {700, usable_height + 300}},
            {"huge", {3840, 2160}},
        };
        for (const auto& position : SavedPositions()) {
          for (const auto& saved : saved_sizes) {
            PlacementRequest request;
            request.client = {std::max(saved.client.width, deskhub_min.width),
                              std::max(saved.client.height, deskhub_min.height)};
            request.min_client = deskhub_min;
            request.frame = platform.frame;
            request.position = position.make(
                area, {request.client.width + platform.frame.width,
                       request.client.height + platform.frame.height});
            const auto label = Describe(platform, screen, scale, "deskhub ") +
                               saved.name + " at " + position.name;
            CheckPlacement(areas, request, 0, label);
            // Trước khi cửa sổ gốc tồn tại (scale chưa biết) và sau đó phải
            // cho cùng kết quả trên màn hình mà cửa sổ mở ra.
            auto known_scale = request;
            known_scale.scale = area.scale;
            const auto before = PlaceWindow(areas, request);
            const auto after = PlaceWindow(areas, known_scale);
            Expect(before && after && before->position.x == after->position.x &&
                       before->position.y == after->position.y &&
                       before->client.width == after->client.width &&
                       before->client.height == after->client.height,
                   label + " changes once the window scale is known");
          }
          PlacementRequest request;
          request.client = connection;
          request.min_client = connection;
          request.frame = platform.frame;
          request.position = position.make(
              area, {connection.width + platform.frame.width,
                     connection.height + platform.frame.height});
          CheckPlacement(areas, request, 0,
                         Describe(platform, screen, scale, "connection at ") +
                             position.name);
        }
      }
    }
  }
}

// Nhiều màn hình: cửa sổ ở màn hình phụ ở lại đó; màn hình phụ đã rút thì cửa
// sổ về màn hình chính; cửa sổ trải hai màn hình về màn hình chứa phần lớn.
void CheckMultipleDisplays() {
  for (const auto& platform : Platforms()) {
    for (const float secondary_scale : kScales) {
      const Screen primary_screen{1920, 1080};
      const Screen secondary_screen{1366, 768};
      const auto primary = MakeArea(platform, primary_screen, 1.0f, 0, true);
      // Màn hình phụ nằm bên phải màn hình chính, desktop tính theo pixel.
      auto secondary = MakeArea(platform, secondary_screen, secondary_scale,
                                platform.desktop_in_points
                                    ? 1920.0f * secondary_scale
                                    : 1920.0f,
                                false);
      const std::vector<WorkArea> areas = {secondary, primary};
      const auto label = Describe(platform, secondary_screen, secondary_scale,
                                  "secondary display ");
      PlacementRequest request;
      request.client = {900, 600};
      request.min_client = {640, 448};
      request.frame = platform.frame;
      request.position = Point{
          (secondary.bounds.x + 30) / secondary.scale,
          (secondary.bounds.y + 30) / secondary.scale};
      // Trước khi cửa sổ gốc tồn tại, scale chưa biết: vị trí logic được hiểu
      // theo scale của từng màn hình.
      CheckPlacement(areas, request, 0, label + "keeps its window before show");
      // Sau khi hiện, cửa sổ báo scale của màn hình nó đang ở.
      request.scale = secondary.scale;
      CheckPlacement(areas, request, 0, label + "keeps its window");

      const std::vector<WorkArea> primary_only = {primary};
      CheckPlacement(primary_only, request, 0,
                     label + "removed: window returns to the primary display");
      const auto returned = PlaceWindow(primary_only, request);
      if (returned) {
        const Rect outer = Outer(*returned, request.frame);
        Expect(std::fabs(outer.x + outer.width / 2 -
                         (primary.bounds.x + primary.bounds.width / 2)) <= 1 &&
                   std::fabs(outer.y + outer.height / 2 -
                             (primary.bounds.y + primary.bounds.height / 2)) <=
                       1,
               label + "removed: window is not centered on the primary display");
      }
      // Scale chưa biết: vị trí logic có thể rơi vào màn hình chính, nhưng cửa
      // sổ vẫn phải nằm trọn trong đó.
      request.scale.reset();
      CheckPlacement(primary_only, request, 0,
                     label + "removed before show: window stays reachable");

      // Phần lớn cửa sổ nằm trên màn hình chính, chỉ 100 đơn vị lấn sang phụ.
      request.scale = primary.scale;
      request.position = Point{
          (primary.bounds.x + primary.bounds.width) / primary.scale -
              (request.client.width + request.frame.width) + 100,
          (primary.bounds.y + 50) / primary.scale};
      CheckPlacement(areas, request, 1, label + "straddling window");
      request.scale.reset();

      // Không có vị trí: căn giữa trên vùng dự phòng (màn hình của cửa sổ kia).
      request.position.reset();
      request.fallback_area = 0;
      CheckPlacement(areas, request, 0, label + "fallback display");
      request.fallback_area.reset();
      CheckPlacement(areas, request, 1, label + "no position uses the primary");
    }
  }
  // Không có vùng làm việc hợp lệ thì không đổi gì.
  PlacementRequest request;
  request.client = {960, 650};
  Expect(!PlaceWindow({}, request).has_value(),
         "no display must not produce a placement");
  Expect(!PlaceWindow({WorkArea{{0, 0, 0, 0}, 1, true}}, request).has_value(),
         "an empty work area must not produce a placement");
}

// Vị trí đã lưu mở lại đúng màn hình và đúng chỗ khi các màn hình khác scale
// (PR 60, Devin): màn hình chính 1920x1080, màn hình phụ 3840x2160 bên phải.
// Trước khi cửa sổ gốc tồn tại, vị trí logic phải đổi ra desktop theo scale lúc
// lưu; đổi theo scale của từng màn hình thì khung phóng to theo màn hình scale
// cao đè lên màn hình đó nhiều hơn và cửa sổ nhảy sang.
void CheckMixedScalePositions() {
  for (const auto& platform : Platforms()) {
    for (const float primary_scale : kScales) {
      for (const float secondary_scale : kScales) {
        const auto primary = MakeArea(platform, {1920, 1080}, primary_scale, 0, true);
        const auto secondary = MakeArea(
            platform, {3840, 2160}, secondary_scale,
            platform.desktop_in_points ? 1920.0f / primary_scale * secondary_scale
                                       : 1920.0f,
            false);
        const std::vector<WorkArea> areas = {primary, secondary};
        for (std::size_t index = 0; index < areas.size(); ++index) {
          const auto& area = areas[index];
          for (const Size client : {Size{900, 650}, Size{1200, 800}}) {
            const float outer_width = (client.width + platform.frame.width) * area.scale;
            const float outer_height = (client.height + platform.frame.height) * area.scale;
            if (outer_width + 80 > area.bounds.width ||
                outer_height + 60 > area.bounds.height)
              continue;
            // Góc trái, giữa và sát mép phải của màn hình, đơn vị desktop.
            for (const float x : {area.bounds.x + 40,
                                  std::round(area.bounds.x + (area.bounds.width - outer_width) / 2),
                                  area.bounds.x + area.bounds.width - outer_width - 40}) {
              const Point desktop{x, area.bounds.y + 30};
              std::ostringstream label;
              label << platform.name << " primary@" << primary_scale << " secondary@"
                    << secondary_scale << ": " << client.width << 'x' << client.height
                    << " saved on " << (index ? "secondary" : "primary") << " at "
                    << desktop.x << ',' << desktop.y;
              PlacementRequest request;
              request.client = client;
              request.min_client = {kDeskHubMinWidth, kDeskHubMinHeight};
              request.frame = platform.frame;
              request.position = Point{desktop.x / area.scale, desktop.y / area.scale};
              request.position_scale = area.scale;
              CheckPlacement(areas, request, index, label.str() + " before show");
              const auto placed = PlaceWindow(areas, request);
              Expect(placed && placed->area == index &&
                         std::fabs(placed->position.x - desktop.x) <= 0.5f &&
                         std::fabs(placed->position.y - desktop.y) <= 0.5f,
                     label.str() + " did not reopen where it was saved");
              // Sau khi hiện, cửa sổ báo scale của màn hình nó đang ở.
              request.position_scale.reset();
              request.scale = area.scale;
              CheckPlacement(areas, request, index, label.str() + " after show");
            }
          }
        }
      }
    }
  }
  // Dữ liệu của bản cũ không ghi scale: ưu tiên màn hình chứa góc đã lưu. Đây
  // là ví dụ trong review: DeskHub 900x650 lưu ở (600,100) trên màn hình chính.
  const auto& windows = Platforms()[2];
  const std::vector<WorkArea> areas = {
      MakeArea(windows, {1920, 1080}, 1.0f, 0, true),
      MakeArea(windows, {3840, 2160}, 2.0f, 1920, false)};
  PlacementRequest legacy;
  legacy.client = {900, 650};
  legacy.min_client = {kDeskHubMinWidth, kDeskHubMinHeight};
  legacy.frame = windows.frame;
  legacy.position = Point{600, 100};
  CheckPlacement(areas, legacy, 0, "legacy position without its scale");
  legacy.position_scale = 1.0f;
  CheckPlacement(areas, legacy, 0, "position saved at scale 1");
}

// Kích thước thu tạm cho màn hình nhỏ không thay kích thước DeskHub đã lưu
// (PR 60, Devin và Codex): mở lại trên màn hình lớn thì DeskHub lấy lại đủ.
void CheckPreferredSize() {
  const auto same = [](std::optional<Size> a, Size b) {
    return a && a->width == b.width && a->height == b.height;
  };
  {
    const Size big{1600, 1000};
    const Size fitted{1366, 728};
    const Size chosen{1300, 700};
    PreferredSizeKeeper keeper;
    std::optional<Size> saved = big;
    // Khôi phục lúc mở đã thu cửa sổ.
    keeper.NoteFitted(fitted);
    saved = keeper.Observe(saved, fitted);
    Expect(same(saved, big), "fitted DeskHub size replaced the saved size");
    Expect(same(keeper.Preferred(saved, fitted), big),
           "fitted DeskHub does not know its saved size");
    // Kéo sang màn hình lớn: host đổi lại, backend còn báo kích thước cũ.
    keeper.NoteHostResize(fitted, big);
    keeper.NoteFitted(std::nullopt);
    saved = keeper.Observe(saved, fitted);
    Expect(same(saved, big), "size seen before the host resize finished was saved");
    saved = keeper.Observe(saved, big);
    Expect(same(saved, big), "restored DeskHub size was not kept");
    Expect(!keeper.Preferred(saved, big), "restored DeskHub still looks fitted");
    // Kéo về màn hình nhỏ sau khi hiện: host thu từ kích thước lớn.
    keeper.NoteHostResize(big, fitted);
    keeper.NoteFitted(fitted);
    saved = keeper.Observe(saved, big);
    saved = keeper.Observe(saved, fitted);
    Expect(same(saved, big), "clamp after show replaced the saved size");
    // Người dùng tự kéo kích thước: đó là lựa chọn mới.
    saved = keeper.Observe(saved, chosen);
    Expect(same(saved, chosen), "user resize was not saved");
    saved = keeper.Observe(saved, fitted);
    Expect(same(saved, fitted), "user resize to the old fitted size was not saved");
    Expect(!keeper.Preferred(saved, fitted), "user-chosen size still looks fitted");
  }
  // Mọi nền tảng × màn hình × scale × kích thước đã lưu: mở trên màn hình nhỏ
  // rồi mở lại trên màn hình 3840x2160 ở 100%.
  for (const auto& platform : Platforms()) {
    const auto large = MakeArea(platform, {3840, 2160}, 1.0f, 0, true);
    for (const auto& screen : Screens()) {
      for (const float scale : kScales) {
        const auto area = MakeArea(platform, screen, scale, 0, true);
        const float usable_width = area.bounds.width / area.scale;
        const float usable_height = area.bounds.height / area.scale;
        for (const Size saved_size :
             {Size{960 - platform.frame.width, 720 - platform.frame.height},
              Size{1600, 1000}, Size{usable_width + 200, 500},
              Size{700, usable_height + 300}, Size{2400, 1400}}) {
          const auto label = Describe(platform, screen, scale, "saved ") +
                             std::to_string(int(saved_size.width)) + 'x' +
                             std::to_string(int(saved_size.height));
          PlacementRequest request;
          request.client = saved_size;
          request.min_client = {kDeskHubMinWidth, kDeskHubMinHeight};
          request.frame = platform.frame;
          const auto placed = PlaceWindow({area}, request);
          if (!Expect(placed.has_value(), label + " has no placement")) continue;
          PreferredSizeKeeper keeper;
          keeper.NoteFitted(placed->clamped ? std::optional(placed->client)
                                            : std::nullopt);
          // Backend báo pixel vật lý đã làm tròn.
          const Size observed{std::round(placed->client.width * scale) / scale,
                              std::round(placed->client.height * scale) / scale};
          const auto kept = keeper.Observe(saved_size, observed);
          if (placed->clamped) {
            Expect(same(kept, saved_size), label + " fitted size replaced the saved size");
            Expect(same(keeper.Preferred(kept, observed), saved_size),
                   label + " fitted size does not lead back to the saved size");
          } else {
            Expect(PreferredSizeKeeper::Same(kept, saved_size),
                   label + " size that fits was not kept");
          }
          // Kích thước lớn hơn cả màn hình lớn thì vẫn bị thu, đã kiểm ở trên.
          if (saved_size.width + platform.frame.width > large.bounds.width ||
              saved_size.height + platform.frame.height > large.bounds.height)
            continue;
          request.client = kept;
          const auto reopened = PlaceWindow({large}, request);
          Expect(reopened && !reopened->clamped &&
                     PreferredSizeKeeper::Same(reopened->client, saved_size),
                 label + " does not reopen at its saved size on a large screen");
        }
      }
    }
  }
}

// DeskHub đã hiện giữ màn hình đang chứa nó khi kích thước đã lưu lớn hơn
// kích thước đang có (PR 60, Devin): xếp hạng màn hình theo client đã lưu thì
// khung lớn đè lên màn hình cũ nhiều hơn và kéo DeskHub về đó.
void CheckKnownDisplay() {
  {
    // Ví dụ trong review: vùng làm việc 1920x1040 bên trái, 1280x680 bên phải,
    // cùng DPI. DeskHub ưa thích khung 1816x939, đã thu vừa màn hình phải, rồi
    // được kéo sang trái và chồng 700px lên màn hình lớn.
    const auto& windows = Platforms()[2];
    const std::vector<WorkArea> areas = {
        MakeArea(windows, {1920, 1088}, 1.0f, 0, true),
        MakeArea(windows, {1280, 728}, 1.0f, 1920, false)};
    Expect(areas[0].bounds.width == 1920 && areas[0].bounds.height == 1040 &&
               areas[1].bounds.width == 1280 && areas[1].bounds.height == 680,
           "two-display example has the wrong work areas");
    const Size preferred{1816 - windows.frame.width, 939 - windows.frame.height};
    PlacementRequest request;
    request.client = preferred;
    request.min_client = {kDeskHubMinWidth, kDeskHubMinHeight};
    request.frame = windows.frame;
    request.scale = 1.0f;
    request.position = Point{1920 - 700, 0};
    // Tiền đề: chỉ xếp hạng theo khung ưa thích thì màn hình phải thắng.
    const auto ranked = PlaceWindow(areas, request);
    Expect(ranked && ranked->area == 1,
           "two-display example no longer ranks the old display first");
    request.area = 0;
    CheckPlacement(areas, request, 0, "DeskHub dragged onto the bigger display");
    const auto placed = PlaceWindow(areas, request);
    Expect(placed && placed->area == 0 && !placed->clamped &&
               PreferredSizeKeeper::Same(placed->client, preferred),
           "DeskHub dragged onto the bigger display did not get its size back");
  }
  // Mọi nền tảng × scale × kích thước: màn hình đích đã biết luôn được giữ,
  // cửa sổ nằm trọn trong nó, dù khung đè lên màn hình kia nhiều hơn.
  for (const auto& platform : Platforms()) {
    for (const float left_scale : kScales) {
      for (const float right_scale : kScales) {
        const auto left = MakeArea(platform, {2560, 1440}, left_scale, 0, true);
        const auto right = MakeArea(
            platform, {1280, 720}, right_scale,
            platform.desktop_in_points ? 2560.0f / left_scale * right_scale
                                       : 2560.0f,
            false);
        const std::vector<WorkArea> areas = {left, right};
        for (std::size_t index = 0; index < areas.size(); ++index) {
          const auto& area = areas[index];
          for (const Size client : {Size{960, 650}, Size{1800, 1100},
                                    Size{2400, 1400}}) {
            // Góc trái của cửa sổ: sát mép trong và vừa qua đường nối hai màn
            // hình, đơn vị desktop.
            for (const float x : {area.bounds.x + 10,
                                  area.bounds.x + area.bounds.width - 200,
                                  index ? area.bounds.x + 5 : area.bounds.x + 300}) {
              std::ostringstream label;
              label << platform.name << " left@" << left_scale << " right@"
                    << right_scale << ": " << client.width << 'x'
                    << client.height << " shown on "
                    << (index ? "right" : "left") << " at " << x;
              PlacementRequest request;
              request.client = client;
              request.min_client = {kDeskHubMinWidth, kDeskHubMinHeight};
              request.frame = platform.frame;
              request.scale = area.scale;
              request.position = Point{x / area.scale, area.bounds.y / area.scale};
              request.area = index;
              CheckPlacement(areas, request, index, label.str());
            }
          }
        }
      }
    }
  }
}

}  // namespace

int main() {
  CheckFitScaleExamples();
  CheckFitScaleProperty();
  CheckPlacementProperty();
  CheckMultipleDisplays();
  CheckMixedScalePositions();
  CheckPreferredSize();
  CheckKnownDisplay();
  if (failures) {
    std::cerr << "window_fit_scale_test failed: " << failures << " checks\n";
    return 1;
  }
  std::cout << "window_fit_scale_test passed\n";
  return 0;
}
