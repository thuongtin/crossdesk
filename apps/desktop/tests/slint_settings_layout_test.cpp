// Do fork sở hữu: kiểm tra bố cục hộp thoại Settings ở nhiều mức scale DPI và
// vùng làm việc nhỏ, render MainWindow thật bằng software renderer. Khi đặt
// CROSSDESK_SETTINGS_EVIDENCE_DIR, test xuất thêm ảnh PPM của từng trang Settings
// và các hộp thoại mở từ đó để soát giao diện bằng mắt.
#include "slint_component_probe.h"
#include "slint_layout_test_support.h"
#include "slint_segmented_probe.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace crossdesk::layout_test;

constexpr const char* kDisplayEnv = "CROSSDESK_SETTINGS_DISPLAY";
constexpr const char* kEvidenceEnv = "CROSSDESK_SETTINGS_EVIDENCE_DIR";

// CROSSDESK_SETTINGS_DISPLAY giới hạn test vào một cấu hình khi cần soát nhanh.
const std::vector<DisplayCase>& DisplayCases() {
  static const std::vector<DisplayCase> cases = SelectDisplayCases(kDisplayEnv);
  return cases;
}

// Ngôn ngữ đại diện: chữ ngắn (en), chữ có dấu (vi), chữ dài (de, tr) và chữ
// viết từ phải sang trái (he).
const std::vector<LanguageCase>& LayoutLanguages() {
  static const std::vector<LanguageCase> languages = {
      {"en", LanguageIndex("en-US")}, {"vi", LanguageIndex("vi")},
      {"de", LanguageIndex("de")},    {"tr", LanguageIndex("tr")},
      {"he", LanguageIndex("he")}};
  return languages;
}

// Hình học hộp thoại Settings trên canvas thiết kế (khớp main_window.slint).
constexpr float kDialogWidth = 400.0f;
constexpr float kDialogHeight = 446.0f;
constexpr float kContentInset = 26.0f;
constexpr float kScrollTop = 108.0f;
constexpr float kScrollBottomReserve = 174.0f;
constexpr float kRowWidth = kDialogWidth - 2 * kContentInset;
constexpr float kRowHeight = 36.0f;
constexpr float kToggleWidth = 36.0f;
constexpr float kToggleHeight = 20.0f;
constexpr float kToggleInset = 12.0f;
// Tab Basic/Advanced là segmented control dùng chung, cao bằng control chuẩn (36px).
constexpr float kTabsTop = 63.0f;
constexpr float kTabsHeight = 36.0f;

class Fixture {
 public:
  Fixture(ScaledPlatform& platform, const DisplayCase& display, int language)
      : display_(display), language_(language),
        main_(crossdesk::ui::MainWindow::create()) {
    screen_ = platform.adapter;
    fit_scale_ = PrepareMainWindow(main_, *screen_, display, language);
    ConfigureData();
    main_->show();
    screen_->Settle();
    ui_scale_ = main_->get_ui_scale();
    titlebar_ = main_->get_design_height() - 650.0f;
  }
  ~Fixture() { main_->hide(); }

  crossdesk::ui::MainWindow& main() { return *main_; }
  ScaledWindow& screen() { return *screen_; }

  // Đổi tọa độ canvas thiết kế sang tọa độ logic của cửa sổ và pixel vật lý.
  float Logical(float canvas) const { return canvas * ui_scale_; }
  float Physical(float canvas) const {
    return canvas * ui_scale_ * display_.scale * fit_scale_;
  }
  float DialogX() const { return (main_->get_design_width() - kDialogWidth) / 2; }
  float DialogY() const {
    return titlebar_ + (main_->get_design_height() - titlebar_ - kDialogHeight) / 2;
  }
  float ViewportTop() const { return DialogY() + kScrollTop; }
  float ViewportBottom() const {
    return DialogY() + kDialogHeight - kScrollBottomReserve;
  }
  float RowLeft() const { return DialogX() + kContentInset; }
  float RowRight() const { return RowLeft() + kRowWidth; }

  void MovePointer(float canvas_x, float canvas_y) {
    main_->window().dispatch_pointer_move_event(
        slint::LogicalPosition({Logical(canvas_x), Logical(canvas_y)}));
  }
  void Click(float canvas_x, float canvas_y) {
    const slint::LogicalPosition point({Logical(canvas_x), Logical(canvas_y)});
    main_->window().dispatch_pointer_move_event(point);
    main_->window().dispatch_pointer_press_event(point, slint::PointerEventButton::Left);
    main_->window().dispatch_pointer_release_event(point, slint::PointerEventButton::Left);
    screen_->Settle();
  }
  void Key(const slint::SharedString& key) {
    main_->window().dispatch_key_press_event(key);
    main_->window().dispatch_key_release_event(key);
    screen_->Settle();
  }
  // Cuộn vùng Settings rồi đưa con trỏ ra ngoài hộp thoại để không dính hover
  // hay tooltip của hàng nằm dưới con trỏ.
  void Scroll(float delta, int frames = 16) {
    const slint::LogicalPosition point(
        {Logical(RowLeft() + 40.0f), Logical(ViewportTop() + 60.0f)});
    main_->window().dispatch_pointer_scroll_event(point, 0.0f, delta);
    MovePointer(8.0f, titlebar_ + 8.0f);
    screen_->Settle(frames);
  }
  void ScrollToTop() { Scroll(5000.0f); }

  void CloseAll() {
    main_->set_self_host_settings_open(false);
    main_->set_trusted_devices_open(false);
    main_->set_autostart_guide_open(false);
    main_->set_feedback_open(false);
    main_->set_about_open(false);
    main_->set_permission_dialog_open(false);
    main_->set_portable_service_dialog_open(false);
    main_->set_settings_open(false);
    main_->set_settings_tab(0);
    main_->set_settings_session_active(false);
    main_->set_autostart_handover(false);
    main_->set_settings_save_error("");
    main_->set_self_host_settings_error("");
    MovePointer(8.0f, titlebar_ + 8.0f);
    screen_->Settle();
  }

 private:
  void ConfigureData() {
    main_->set_local_id("123 456 789");
    main_->set_local_password("A1b2C3");
    main_->set_signal_connected(true);
    main_->set_current_version("1.7.7");
    main_->set_server_host("crossdesk.example.test");
    main_->set_server_port("9099");
    main_->set_file_save_path("/Users/fixture/Documents/CrossDesk received files");
    main_->set_device_fingerprint("AB12 CD34 EF56 7890 1A2B 3C4D 5E6F 7A8B");
    std::vector<crossdesk::ui::TrustedDeviceEntry> devices;
    for (const auto* name : {"Studio fixture", "Office fixture workstation"}) {
      crossdesk::ui::TrustedDeviceEntry entry{};
      entry.remote_id = "987654321"; entry.display_name = name;
      entry.device_id = "987654321";
      entry.fingerprint = "12AB 34CD 56EF 7890 AB12 CD34 EF56 7890";
      devices.push_back(entry);
    }
    main_->set_trusted_devices(
        std::make_shared<slint::VectorModel<crossdesk::ui::TrustedDeviceEntry>>(devices));
    main_->set_feedback_status("Diagnostic logs exported.");
    main_->set_feedback_succeeded(true);
    main_->set_feedback_saved_path(
        "/Users/fixture/Desktop/CrossDesk-diagnostics-20261128-101500.zip");
    // Dòng giải thích dưới nhóm Startup của bản cài Windows, đúng chữ app hiển thị.
    main_->set_service_autostart_hint(slint::SharedString(crossdesk::localization::Literal(
        "开机后无需登录即可连接；登录后继续使用同一 ID、密码和完整功能。", language_)));
  }

  DisplayCase display_;
  int language_ = 0;
  slint::ComponentHandle<crossdesk::ui::MainWindow> main_;
  ScaledWindow* screen_ = nullptr;
  float fit_scale_ = 1.0f;
  float ui_scale_ = 1.0f;
  float titlebar_ = 0.0f;
};

bool ToggleOn(const slint::Rgb8Pixel& pixel) {
  // PostcardSwitch đang bật tô Palette.accent (#bd4118), lúc hover là accent-hover (#ad3814);
  // viền chống răng cưa pha với nền thì nhạt hơn nên không tính.
  return pixel.r > 150 && pixel.g < 90 && pixel.b < 60;
}

bool Ink(const slint::Rgb8Pixel& pixel) {
  // Nền hàng là Palette.surface (#faf6ec); viền nút (Palette.border #8f9088) và chữ lệch
  // khỏi nền xa hơn ngưỡng này, còn nền hover của nút (#eee5d7) thì không.
  return std::abs(pixel.r - 0xfa) + std::abs(pixel.g - 0xf6) + std::abs(pixel.b - 0xec) > 60;
}

// Đo hình công tắc dùng chung có tâm ở hàng center_y (pixel vật lý) trong cột công tắc của hàng
// Settings: cùng cỡ track, thumb lùi đều bốn phía (slint_component_probe.h).
bool VerifySwitchShape(Fixture& fixture, const std::string& where, float center_y, bool checked,
                       component_probe::Predicate track) {
  const float switch_right = fixture.RowRight() - kToggleInset;
  return component_probe::VerifySwitch(
      fixture.screen(), fixture.Physical(1.0f), where,
      int(std::floor(fixture.Physical(switch_right - kToggleWidth - 6.0f))),
      int(std::ceil(fixture.Physical(switch_right + 6.0f))), int(std::lround(center_y)), checked,
      track);
}

struct RowProbe {
  const char* name;
  // Hàng chứa nút cách hàng có toggle mốc bao nhiêu hàng.
  int row_offset;
  // Mép phải của nút cách mép phải hàng bao nhiêu (đơn vị canvas).
  float button_right_inset;
  std::function<void(crossdesk::ui::MainWindow&)> arrange;
  // Gắn handler vào callback của nút. Có thì kiểm thêm: bấm nút rồi nhấn Escape vẫn phải đóng
  // Settings, vì phím Escape do focus-sink (không phải tổ tiên của nút) xử lý; nút mà lấy focus
  // khi bấm thì Escape không tới focus-sink nữa (lỗi Devin bắt ở PR 35).
  std::function<void(crossdesk::ui::MainWindow&, std::function<void()>)> on_click;
};

// Tìm toggle mốc (toggle duy nhất đang bật trong vùng cuộn), rồi đo nút trên
// hàng cần kiểm tra: nút phải nằm gọn trong hàng và cách đều mép trên, mép dưới.
bool VerifyRowButton(Fixture& fixture, const RowProbe& probe, const std::string& label) {
  auto& main = fixture.main();
  auto& screen = fixture.screen();
  main.set_lan_listen_all_draft(false);
  main.set_force_relay_enabled(false);
  main.set_self_hosted_enabled(false);
  main.set_trusted_devices_only(false);
  main.set_save_remote_previews(false);
  main.set_desktop_realtime_rate_control(false);
  main.set_pause_video_when_minimized(false);
  main.set_autostart_enabled(false);
  main.set_daemon_enabled(false);
  // Đồng bộ clipboard mặc định bật; còn bật thì toggle mốc không còn là toggle bật duy nhất
  // và hàng đo bị lệch.
  main.set_clipboard_sync_enabled(false);
  probe.arrange(main);
  main.set_settings_open(true);
  screen.Settle();
  fixture.ScrollToTop();

  const float unit = fixture.Physical(1.0f);
  const int toggle_column =
      int(std::lround(fixture.Physical(fixture.RowRight() - kToggleInset - kToggleWidth / 2)));
  const int button_column = int(std::lround(
      fixture.Physical(fixture.RowRight() - probe.button_right_inset - 4.0f)));
  const int top_limit = int(std::ceil(fixture.Physical(fixture.ViewportTop()))) + 2;
  const int bottom_limit =
      std::min(int(std::floor(fixture.Physical(fixture.ViewportBottom()))) - 2,
               int(screen.extent.height) - 1);
  for (int step = 0; step < 60; ++step) {
    // Tìm đoạn pixel liên tiếp có màu toggle bật dài nhất trên cột toggle.
    int best_start = -1, best_length = 0;
    for (int y = top_limit; y <= bottom_limit;) {
      if (!ToggleOn(screen.At(toggle_column, y))) { ++y; continue; }
      const int start = y;
      while (y <= bottom_limit && ToggleOn(screen.At(toggle_column, y))) ++y;
      if (y - start > best_length) { best_length = y - start; best_start = start; }
    }
    const bool toggle_whole = best_length >= int(kToggleHeight * unit) - 3 &&
                              best_start > top_limit &&
                              best_start + best_length < bottom_limit;
    if (toggle_whole) {
      const float toggle_center = best_start + best_length / 2.0f;
      if (!VerifySwitchShape(fixture, label + " " + probe.name + " anchor switch", toggle_center,
                             true, ToggleOn)) {
        WriteFailureFrame(screen, kEvidenceEnv, label + " " + probe.name + " anchor switch");
        return false;
      }
      const float row_center = toggle_center + probe.row_offset * kRowHeight * unit;
      const float row_top = row_center - kRowHeight * unit / 2;
      const float row_bottom = row_center + kRowHeight * unit / 2;
      if (row_top > top_limit && row_bottom < bottom_limit) {
        // Quét trong lòng hàng, chừa mép trên (vạch chia của hàng trước) và mép dưới.
        const int scan_top = int(std::ceil(row_top + unit));
        const int scan_bottom = int(std::floor(row_bottom - 2 * unit));
        int ink_top = -1, ink_bottom = -1;
        for (int y = scan_top; y <= scan_bottom; ++y)
          if (Ink(screen.At(button_column, y))) { ink_top = y; break; }
        for (int y = scan_bottom; y >= scan_top; --y)
          if (Ink(screen.At(button_column, y))) { ink_bottom = y; break; }
        const float button_height = float(ink_bottom - ink_top + 1);
        const float gap_top = ink_top - row_top;
        const float gap_bottom = row_bottom - (ink_bottom + 1);
        const std::string where = label + " " + probe.name;
        if (!Check(ink_top >= 0 && button_height >= 20.0f * unit,
                   where + ": the row button must sit entirely inside its row (height " +
                       std::to_string(button_height / unit) + " of a 36px row)")) return false;
        if (!Check(std::fabs(gap_top - gap_bottom) <= 1.5f * unit + 1.0f,
                   where + ": the row button must be vertically centered (top gap " +
                       std::to_string(gap_top / unit) + ", bottom gap " +
                       std::to_string(gap_bottom / unit) + ")")) return false;
        if (!Check(std::fabs(button_height / unit - 28.0f) <= 2.5f,
                   where + ": the row button must match the 28px settings controls (got " +
                       std::to_string(button_height / unit) + ")")) return false;
        if (probe.on_click) {
          bool clicked = false;
          probe.on_click(main, [&clicked] { clicked = true; });
          fixture.Click(fixture.RowRight() - probe.button_right_inset - 4.0f, row_center / unit);
          fixture.Key(slint::platform::key_codes::Escape);
          probe.on_click(main, [] {});
          if (!Check(clicked, where + ": the click must land on the row button")) return false;
          if (!Check(!main.get_settings_open(),
                     where + ": Escape must still close Settings after a click on the row "
                             "button")) return false;
        }
        return true;
      }
    }
    fixture.Scroll(-24.0f, 4);
  }
  WriteFailureFrame(screen, kEvidenceEnv, label + " " + probe.name);
  return Check(false, label + " " + probe.name + ": the probed row never became visible");
}

// Màu rãnh PostcardSwitch lúc tắt (Palette.border #8f9088) và lúc bị khoá mà đang tắt
// (Palette.divider #d8d0c1), xem postcard_toggles.slint.
bool NearColor(const slint::Rgb8Pixel& pixel, int r, int g, int b) {
  return std::abs(pixel.r - r) <= 12 && std::abs(pixel.g - g) <= 12 &&
         std::abs(pixel.b - b) <= 12;
}
bool ToggleOffTrack(const slint::Rgb8Pixel& pixel) { return NearColor(pixel, 0x8f, 0x90, 0x88); }
bool ToggleLockedTrack(const slint::Rgb8Pixel& pixel) {
  return NearColor(pixel, 0xd8, 0xd0, 0xc1);
}

// Một công tắc tìm thấy trên cột dò: tâm theo pixel vật lý và có bị khoá không.
struct TrackRun {
  float center;
  bool locked;
};

// Dò các công tắc đang tắt trên một cột pixel, từ trên xuống. Cột nằm ở phần phải
// của rãnh nên núm trắng (bên trái khi tắt) không cắt đoạn màu. Chữ khử răng cưa có
// thể trùng màu rãnh, nhưng không tạo được đoạn dọc dài gần bằng chiều cao công tắc.
std::vector<TrackRun> FindOffToggles(Fixture& fixture, int column, int top, int bottom) {
  auto& screen = fixture.screen();
  const int min_length = int(kToggleHeight * 0.7f * fixture.Physical(1.0f));
  std::vector<TrackRun> runs;
  for (int y = top; y <= bottom;) {
    const auto pixel = screen.At(column, y);
    const bool locked = ToggleLockedTrack(pixel);
    if (!locked && !ToggleOffTrack(pixel)) { ++y; continue; }
    const int start = y;
    while (y <= bottom && (locked ? ToggleLockedTrack(screen.At(column, y))
                                  : ToggleOffTrack(screen.At(column, y)))) ++y;
    if (y - start >= min_length) runs.push_back({(start + y - 1) / 2.0f, locked});
  }
  return runs;
}

// Đọc một dải ảnh theo chiều ngang toàn cửa sổ, để so cùng vùng ở hai trạng thái.
std::vector<slint::Rgb8Pixel> CaptureBand(ScaledWindow& screen, int top, int bottom) {
  std::vector<slint::Rgb8Pixel> band;
  for (int y = top; y <= bottom; ++y)
    for (int x = 0; x < int(screen.extent.width); ++x) band.push_back(screen.At(x, y));
  return band;
}

// Auto Start và Daemon khóa trong phiên CrossDesk là chủ ý: trên Windows, bật Auto Start
// khi GUI chưa gắn vào service sẽ chuyển ID sang service và ngắt chính phiên chủ máy đang
// dùng. Remote bằng công cụ khác thì không có phiên nên bật được. Test kiểm cả hai phía:
// không có phiên thì bấm là bật; có phiên thì khóa, và Settings nêu lý do cùng cách đổi
// (dòng ở đầu trang, thêm lý do riêng màu hổ phách dưới nhóm Startup trên Windows).
// Tab của Settings: cùng hình với mọi segmented control khác ở cả ba tab, và bấm vào đoạn nào
// thì mở đúng tab đó (bấm lại đoạn đang chọn không đổi tab). Số trang khác thứ tự hiển thị: 0 là
// cài đặt chung, 2 là phím tắt ở giữa, 1 là DeskHub ở cuối.
bool VerifySettingsTabs(Fixture& fixture, const std::string& label) {
  auto& main = fixture.main();
  auto& screen = fixture.screen();
  main.set_settings_open(true);
  screen.Settle();
  constexpr std::array<int, 3> kPages = {0, 2, 1};
  constexpr int kSegments = int(kPages.size());
  const float unit = fixture.Physical(1.0f);
  const float top = fixture.DialogY() + kTabsTop;
  const int scan_left = int(std::floor(fixture.Physical(fixture.RowLeft() - 4.0f)));
  const int scan_right = int(std::ceil(fixture.Physical(fixture.RowRight() + 4.0f)));
  const int top_px = int(std::lround(fixture.Physical(top)));
  const int bottom_px = int(std::lround(fixture.Physical(top + kTabsHeight))) - 1;
  bool ok = true;
  const float middle_y = top + kTabsHeight / 2;
  const auto segment_x = [&](int segment) {
    return fixture.RowLeft() + kRowWidth * (segment + 0.5f) / kSegments;
  };
  for (int segment = 0; segment < kSegments; ++segment) {
    main.set_settings_tab(kPages[segment]);
    fixture.MovePointer(8.0f, fixture.DialogY() - 4.0f);
    screen.Settle();
    const std::string where = label + " settings tab " + std::to_string(segment);
    ok &= segmented_probe::Verify(screen, unit, where, scan_left, scan_right, top_px, bottom_px,
                                  segment, kSegments);
    const int next = (segment + 1) % kSegments;
    fixture.Click(segment_x(next), middle_y);
    ok &= Check(main.get_settings_tab() == kPages[next],
                where + ": clicking another segment must open that tab");
    fixture.Click(segment_x(next), middle_y);
    ok &= Check(main.get_settings_tab() == kPages[next],
                where + ": clicking the selected segment must keep that tab");
  }
  if (!ok) WriteFailureFrame(screen, kEvidenceEnv, label + " settings tabs");
  fixture.CloseAll();
  return ok;
}

bool VerifyStartupToggles(Fixture& fixture, const std::string& label) {
  auto& main = fixture.main();
  auto& screen = fixture.screen();
  main.set_autostart_available(true);
  main.set_autostart_enabled(false);
  main.set_daemon_enabled(false);
  main.set_settings_open(true);
  screen.Settle();

  const float unit = fixture.Physical(1.0f);
  const float track_x = fixture.RowRight() - kToggleInset - 6.0f;
  const int column = int(std::lround(fixture.Physical(track_x)));
  const int top = int(std::ceil(fixture.Physical(fixture.ViewportTop()))) + 2;
  // Chỉ dò trong vùng cuộn (y 108px, cao 446px - 174px): nút Save/Cancel bên dưới có thể
  // trùng màu rãnh khóa.
  const float scroll_bottom =
      fixture.DialogY() + kScrollTop + kDialogHeight - kScrollBottomReserve;
  const int bottom = std::min(int(std::floor(fixture.Physical(scroll_bottom))) - 1,
                              int(screen.extent.height) - 1);
  const float toggle_x = fixture.RowRight() - kToggleInset - kToggleWidth / 2;
  // Hai công tắc cuối của vùng cuộn là Auto Start rồi Daemon.
  auto startup_toggles = [&]() -> std::optional<std::pair<TrackRun, TrackRun>> {
    fixture.Scroll(-5000.0f);
    const auto runs = FindOffToggles(fixture, column, top, bottom);
    if (runs.size() < 2) return std::nullopt;
    return std::make_pair(runs[runs.size() - 2], runs.back());
  };

  // Không có phiên CrossDesk (máy ở trạng thái chờ, hoặc chủ máy vào bằng công cụ khác).
  auto idle = startup_toggles();
  if (!Check(idle.has_value(), label + " startup toggles: expected the Auto Start and "
                                       "Daemon switches at the bottom of Settings")) {
    WriteFailureFrame(screen, kEvidenceEnv, label + " startup toggles");
    return false;
  }
  bool ok = Check(!idle->first.locked && !idle->second.locked,
                  label + ": Auto Start and Daemon must be switchable with no session");
  ok &= VerifySwitchShape(fixture, label + " Auto Start switch off", idle->first.center, false,
                          ToggleOffTrack);
  // Bấm Daemon trước để vị trí Auto Start không bị ảnh hưởng nếu bố cục đổi.
  fixture.Click(toggle_x, idle->second.center / unit);
  fixture.Click(toggle_x, idle->first.center / unit);
  ok &= Check(main.get_autostart_enabled(),
              label + ": clicking Auto Start with no session must turn it on");
  ok &= Check(main.get_daemon_enabled(),
              label + ": clicking Daemon with no session must turn it on");

  // Có phiên CrossDesk, GUI Windows chưa gắn vào service.
  main.set_autostart_enabled(false);
  main.set_daemon_enabled(false);
  main.set_autostart_handover(true);
  main.set_settings_session_active(true);
  screen.Settle();
  auto session = startup_toggles();
  if (!Check(session.has_value(), label + " startup toggles: switches missing during a session")) {
    WriteFailureFrame(screen, kEvidenceEnv, label + " startup toggles");
    return false;
  }
  ok &= Check(session->first.locked, label + ": Auto Start must be locked during a session");
  ok &= VerifySwitchShape(fixture, label + " Auto Start switch locked", session->first.center,
                          false, ToggleLockedTrack);
  ok &= Check(session->second.locked, label + ": Daemon must be locked during a session");
  fixture.Click(toggle_x, session->second.center / unit);
  fixture.Click(toggle_x, session->first.center / unit);
  ok &= Check(!main.get_autostart_enabled() && !main.get_daemon_enabled(),
              label + ": locked switches must ignore clicks during a session");

  // Lý do riêng của Auto Start nằm dưới nhóm, chữ Palette.warning-text (#75490c): đỏ trội rõ
  // so với xanh dương, còn chữ mô tả thường (text-muted) là xám trung tính.
  int amber = 0;
  const int left = int(std::lround(fixture.Physical(fixture.RowLeft())));
  const int right = int(std::lround(fixture.Physical(fixture.RowRight())));
  const int reason_top = int(std::lround(session->second.center + kRowHeight * unit / 2));
  for (int y = reason_top; y <= bottom; ++y)
    for (int x = left; x < right; ++x) {
      const auto pixel = screen.At(x, y);
      if (pixel.r > pixel.b + 60 && pixel.r > pixel.g + 25) ++amber;
    }
  ok &= Check(amber > 20, label + ": the Auto Start lock reason must replace the service hint");
  if (!ok) WriteFailureFrame(screen, kEvidenceEnv, label + " startup toggles");

  // Dòng giải thích chung ở đầu trang: dải đầu vùng cuộn phải khác hẳn khi không có phiên.
  const int band_bottom = std::min(bottom, top + int(std::lround(18.0f * unit)));
  fixture.ScrollToTop();
  const auto with_session = CaptureBand(screen, top, band_bottom);
  main.set_settings_session_active(false);
  screen.Settle();
  fixture.ScrollToTop();
  const auto without_session = CaptureBand(screen, top, band_bottom);
  int changed = 0;
  for (size_t i = 0; i < with_session.size(); ++i) {
    const auto& a = with_session[i];
    const auto& b = without_session[i];
    if (std::abs(a.r - b.r) + std::abs(a.g - b.g) + std::abs(a.b - b.b) > 60) ++changed;
  }
  if (!Check(changed > 50, label + ": Settings must explain the locked settings at the top "
                                   "during a session")) {
    main.set_settings_session_active(true);
    screen.Settle();
    fixture.ScrollToTop();
    WriteFailureFrame(screen, kEvidenceEnv, label + " session explanation");
    ok = false;
  }
  return ok;
}

// Chỉ hạ chữ hoa ASCII. Chữ hoa ngoài ASCII lệch nhau thì test báo lỗi chứ không
// đạt nhầm, nên cách so này an toàn cho kiểm tra bên dưới.
std::string FoldAsciiCase(std::string text) {
  for (auto& c : text)
    if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
  return text;
}

// Chữ hiện trên hai nút Manage phải nằm trong tên đọc của nút ở mọi ngôn ngữ
// (WCAG 2.5.3), để điều khiển bằng giọng nói tìm được nút theo chữ người dùng thấy.
// Gói Slint đang dùng không bật SLINT_FEATURE_TESTING nên test không đọc được
// accessible-label từ cây phần tử. Vì vậy test kiểm chuỗi mà hai binding trong
// main_window.slint đọc: UiStrings.manage là chữ trên nút, còn TrustStrings.manage
// và UiStrings.manage-system-permissions là tên đọc.
bool VerifyManageNames() {
  bool ok = true;
  for (const auto& language : AllLanguages()) {
    auto main = crossdesk::ui::MainWindow::create();
    crossdesk::ui_localization::ApplyMainWindowStrings(main, language.index);
    const auto& strings = main->global<crossdesk::ui::UiStrings>();
    const std::string visible(std::string_view(strings.get_manage()));
    const std::pair<const char*, std::string> names[] = {
        {"trusted devices",
         std::string(std::string_view(main->global<crossdesk::ui::TrustStrings>().get_manage()))},
        {"system permissions",
         std::string(std::string_view(strings.get_manage_system_permissions()))}};
    for (const auto& [row, name] : names)
      ok &= Check(!visible.empty() &&
                      FoldAsciiCase(name).find(FoldAsciiCase(visible)) != std::string::npos,
                  std::string(language.name) + " " + row + " Manage: the accessible name \"" +
                      name + "\" must contain the visible text \"" + visible + "\"");
  }
  return ok;
}

const std::vector<RowProbe>& RowProbes() {
  static const std::vector<RowProbe> probes = {
      // Hai nút đầu mở hộp thoại riêng nên không kiểm Escape trên Settings.
      // The server row has no switch of its own: Force relay right above it is the anchor.
      {"signal server Manage", 1, kToggleInset,
       [](crossdesk::ui::MainWindow& main) { main.set_force_relay_enabled(true); }, nullptr},
      {"trusted devices Manage", 1, kToggleInset,
       [](crossdesk::ui::MainWindow& main) { main.set_trusted_devices_only(true); }, nullptr},
      // Hai hàng chỉ có trên một nền tảng, nằm ngay dưới hàng thiết bị tin cậy: quyền
      // hệ thống (macOS) và dịch vụ portable (Windows, không có hàng quyền hệ thống).
      {"system permissions Manage", 2, kToggleInset,
       [](crossdesk::ui::MainWindow& main) {
         main.set_trusted_devices_only(true);
         main.set_mac_permission_settings_visible(true);
       },
       [](crossdesk::ui::MainWindow& main, std::function<void()> mark) {
         main.on_open_permissions(std::move(mark));
       }},
      {"portable service", 2, kToggleInset,
       [](crossdesk::ui::MainWindow& main) {
         main.set_trusted_devices_only(true);
         main.set_portable_service_settings_visible(true);
       },
       [](crossdesk::ui::MainWindow& main, std::function<void()> mark) {
         main.on_open_portable_service(std::move(mark));
       }},
      {"file save path", 2, kToggleInset,
       [](crossdesk::ui::MainWindow& main) { main.set_save_remote_previews(true); },
       [](crossdesk::ui::MainWindow& main, std::function<void()> mark) {
         main.on_browse_save_path(std::move(mark));
       }},
  };
  return probes;
}

struct EvidencePage {
  const char* name;
  std::function<void(Fixture&)> open;
};

// Các trang Settings và hộp thoại mở được từ Settings hoặc menu ứng dụng.
const std::vector<EvidencePage>& EvidencePages() {
  using Status = crossdesk::ui::AutostartStatus;
  static const std::vector<EvidencePage> pages = {
      {"settings-top", [](Fixture& f) { f.main().set_settings_open(true); }},
      {"settings-network", [](Fixture& f) {
         f.main().set_self_hosted_enabled(true);
         f.main().set_settings_open(true); f.screen().Settle();
         f.ScrollToTop(); f.Scroll(-200.0f);
       }},
      {"settings-security", [](Fixture& f) {
         f.main().set_settings_open(true); f.screen().Settle();
         f.ScrollToTop(); f.Scroll(-400.0f);
       }},
      {"settings-bottom", [](Fixture& f) {
         f.main().set_settings_open(true); f.screen().Settle();
         f.Scroll(-5000.0f);
       }},
      {"settings-all-rows-security", [](Fixture& f) {
         f.main().set_privacy_setting_available(true);
         f.main().set_lock_on_disconnect_available(true);
         f.main().set_mac_permission_settings_visible(true);
         f.main().set_portable_service_settings_visible(true);
         f.main().set_settings_open(true); f.screen().Settle();
         f.ScrollToTop(); f.Scroll(-420.0f);
       }},
      {"settings-all-rows-bottom", [](Fixture& f) {
         f.main().set_mac_permission_settings_visible(true);
         f.main().set_portable_service_settings_visible(true);
         f.main().set_portable_service_needs_repair(true);
         f.main().set_autostart_system_managed(true);
         f.main().set_autostart_status(Status::Enabled);
         f.main().set_settings_open(true); f.screen().Settle();
         f.Scroll(-5000.0f);
       }},
      {"settings-session-active", [](Fixture& f) {
         f.main().set_settings_session_active(true);
         f.main().set_settings_open(true); f.screen().Settle();
         f.ScrollToTop(); f.Scroll(-200.0f);
       }},
      {"settings-session-active-top", [](Fixture& f) {
         f.main().set_settings_session_active(true);
         f.main().set_settings_open(true); f.screen().Settle();
         f.ScrollToTop();
       }},
      {"settings-session-active-startup", [](Fixture& f) {
         f.main().set_settings_session_active(true);
         f.main().set_settings_open(true); f.screen().Settle();
         f.Scroll(-5000.0f);
       }},
      {"settings-autostart-handover", [](Fixture& f) {
         f.main().set_settings_session_active(true);
         f.main().set_autostart_handover(true);
         f.main().set_settings_open(true); f.screen().Settle();
         f.Scroll(-5000.0f);
       }},
      {"settings-save-error", [](Fixture& f) {
         f.main().set_settings_save_error(
             "The settings could not be saved because the configuration file is read only.");
         f.main().set_settings_open(true);
       }},
      {"settings-toggle-hint", [](Fixture& f) {
         f.main().set_settings_open(true); f.screen().Settle();
         f.ScrollToTop();
         // Hàng "low-load encoding" nằm ở nhóm thứ hai.
         f.MovePointer(f.RowLeft() + 120.0f, f.ViewportTop() + 74.0f + 24.0f + 36.0f + 18.0f);
       }},
      {"settings-language-dropdown", [](Fixture& f) {
         f.main().set_settings_open(true); f.screen().Settle();
         f.ScrollToTop();
         f.Click(f.DialogX() + 300.0f, f.DialogY() + 150.0f);
       }},
      {"settings-codec-dropdown", [](Fixture& f) {
         f.main().set_settings_open(true); f.screen().Settle();
         f.ScrollToTop();
         f.Click(f.DialogX() + 310.0f, f.DialogY() + 224.0f);
       }},
      {"settings-deskhub", [](Fixture& f) {
         // Mở Settings đưa tab về General, nên chỉ chuyển tab sau khi hộp thoại đã hiện.
         f.main().set_settings_open(true); f.screen().Settle();
         f.main().set_settings_tab(1);
       }},
      {"self-host-dialog", [](Fixture& f) {
         f.main().set_settings_open(true);
         f.main().set_self_host_settings_open(true);
       }},
      {"self-host-dialog-error", [](Fixture& f) {
         f.main().set_settings_open(true);
         f.main().set_self_host_settings_open(true);
         f.main().set_self_host_settings_error(
             "Enter a valid server host and a port between 1 and 65535 before saving.");
       }},
      {"trusted-devices", [](Fixture& f) {
         f.main().set_settings_open(true);
         f.main().set_trusted_devices_open(true);
       }},
      {"autostart-guide", [](Fixture& f) {
         f.main().set_autostart_system_managed(true);
         f.main().set_autostart_status(Status::Disabled);
         f.main().set_settings_open(true);
         f.main().set_autostart_guide_open(true);
       }},
      {"permission-dialog", [](Fixture& f) { f.main().set_permission_dialog_open(true); }},
      {"service-dialog", [](Fixture& f) { f.main().set_portable_service_dialog_open(true); }},
      {"feedback-log-export", [](Fixture& f) { f.main().set_feedback_open(true); }},
      {"about", [](Fixture& f) { f.main().set_about_open(true); }},
  };
  return pages;
}

bool WriteEvidence(ScaledPlatform& platform, const std::filesystem::path& root,
                   const DisplayCase& display, const LanguageCase& language) {
  for (const auto& page : EvidencePages()) {
    // Mỗi trang dùng một cửa sổ mới để trạng thái của trang trước không lọt sang.
    Fixture fixture(platform, display, language.index);
    page.open(fixture);
    fixture.screen().Settle(24);
    if (!WritePpm(fixture.screen(),
                  root / display.name / language.name / (std::string(page.name) + ".ppm")))
      return false;
  }
  return true;
}

}  // namespace

int main() {
  auto owned = std::make_unique<ScaledPlatform>();
  auto* platform = owned.get();
  slint::platform::set_platform(std::move(owned));
  RegisterIconFontLikeApplication();

  // Tên cấu hình gõ sai thì danh sách rỗng: báo lỗi thay vì "đạt" mà không kiểm gì.
  if (DisplayCases().empty()) {
    ReportUnknownDisplay(kDisplayEnv);
    return 1;
  }

  bool ok = true;
  for (const auto& display : DisplayCases()) {
    for (const auto& language : LayoutLanguages()) {
      for (const auto& probe : RowProbes()) {
        Fixture fixture(*platform, display, language.index);
        ok &= VerifyRowButton(fixture, probe,
                              std::string(display.name) + "/" + language.name);
      }
    }
  }
  if (ok)
    std::cout << "Settings row buttons fit and center at every scale and language, and Escape "
                 "still closes Settings after a click on them.\n";
  bool tabs_ok = true;
  for (const auto& display : DisplayCases()) {
    for (const auto& language : LayoutLanguages()) {
      Fixture fixture(*platform, display, language.index);
      tabs_ok &= VerifySettingsTabs(fixture, std::string(display.name) + "/" + language.name);
    }
  }
  if (tabs_ok)
    std::cout << "Settings tabs share the segmented control shape and switch on click at every "
                 "scale and language.\n";
  ok &= tabs_ok;
  bool startup_ok = true;
  for (const auto& display : DisplayCases()) {
    for (const auto& language : LayoutLanguages()) {
      Fixture fixture(*platform, display, language.index);
      startup_ok &= VerifyStartupToggles(
          fixture, std::string(display.name) + "/" + language.name);
    }
  }
  if (startup_ok)
    std::cout << "Auto Start and Daemon turn on with no session and stay locked with a "
                 "stated reason during a session, at every scale and language.\n";
  ok &= startup_ok;
  if (VerifyManageNames())
    std::cout << "Manage buttons keep their visible text in the accessible name in every "
                 "language.\n";
  else
    ok = false;

  if (const char* directory = std::getenv(kEvidenceEnv);
      directory && *directory) {
    const std::filesystem::path root(directory);
    for (const auto& display : DisplayCases())
      for (const auto& language : LayoutLanguages())
        ok &= WriteEvidence(*platform, root, display, language);
    // Mọi ngôn ngữ ở cấu hình mặc định (100%) để soát chữ dài hay bị cắt, kể cả khi
    // CROSSDESK_SETTINGS_DISPLAY chọn cấu hình khác cho phần trên.
    for (const auto& language : AllLanguages())
      ok &= WriteEvidence(*platform, root / "all-languages", AllDisplayCases().front(), language);
  }
  return ok ? 0 : 1;
}
