// Do fork sở hữu: hộp thoại đánh thức máy (wake_dialog.slint) và mục "Đánh thức" trong menu của thẻ
// thiết bị, trên MainWindow thật, render bằng software renderer ở mọi mức scale DPI, vùng làm việc nhỏ
// và mọi ngôn ngữ. Lời văn lấy từ DescribeWake như ứng dụng thật, nên chuỗi dài nhất của từng ngôn ngữ
// đều đi qua đây. Lỗi cần bắt: chữ tràn lề hay bị cắt mất phần cuối, các khối chồng lên nhau khi câu dài xuống dòng, nút lệch
// lưới, nhãn menu bị cắt, và phím Enter/Esc/Tab làm sai việc. Mọi giá trị mẫu đều là giả.
// Đặt CROSSDESK_WAKE_DIALOG_EVIDENCE_DIR để xuất ảnh PPM của từng trạng thái.
#include "slint_layout_test_support.h"
#include "ui/wake_dialog_view.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

namespace {

using namespace crossdesk::layout_test;
namespace l10n = crossdesk::localization;
using crossdesk::wake::RelayStatus;
using crossdesk::wake::WakeProgress;
using Action = crossdesk::WakeDialogView::Action;
using State = crossdesk::wake::WakeAttempt::State;

constexpr const char* kDisplayEnv = "CROSSDESK_WAKE_DIALOG_DISPLAY";
constexpr const char* kEvidenceEnv = "CROSSDESK_WAKE_DIALOG_EVIDENCE_DIR";

constexpr const char* kTargetId = "987654321";
constexpr const char* kTargetName = "Studio fixture";
constexpr const char* kHelperName = "Office fixture laptop";

// Hình học của wake_dialog.slint, đơn vị canvas: lề trong Space.xxl, khoảng cách khối Space.lg,
// khoảng cách hai nút Space.sm, thanh tiến độ cao 4px.
constexpr float kPadding = 24.0f;
constexpr float kMaxWidth = 420.0f;
constexpr float kBarHeight = 4.0f;
// Khoảng trống giữa hai khối không nhỏ hơn chừng này; khoảng hở giữa hai dòng trong cùng một đoạn luôn
// nhỏ hơn, kể cả giữa tiêu đề và tên máy.
constexpr float kBlockGap = 13.0f;
constexpr float kButtonLabelPadding = 6.0f;
// Thẻ đầu tiên của Recent Devices và menu của nó (GalleryMenuButton compact-menu).
constexpr float kCardLeft = 34.0f;
constexpr float kCardTop = 375.0f;
constexpr float kMenuTriggerInset = 26.0f;
constexpr float kMenuTop = 48.0f;
constexpr float kMenuRight = 8.0f;
constexpr float kMenuPadding = 2.0f;
constexpr float kMenuRow = 24.0f;
constexpr float kMenuDivider = 4.0f;
constexpr float kMenuWidth = 250.0f;
constexpr float kMenuCompactWidth = 142.0f;
constexpr float kMenuLabel = 30.0f;
// Hàng "Quản lý nguồn"; "Đánh thức" là mục đầu trong menu con của nó.
constexpr int kPowerRow = 4;
constexpr int kMenuRows = 6;
constexpr int kEdgeTolerance = 2;

using Predicate = std::function<bool(const slint::Rgb8Pixel&)>;

int Distance(const slint::Rgb8Pixel& a, const slint::Rgb8Pixel& b) {
  return std::abs(int(a.r) - int(b.r)) + std::abs(int(a.g) - int(b.g)) + std::abs(int(a.b) - int(b.b));
}
// Nền Postcard chỉ còn nguyên màu trong hộp thoại: phần còn lại của cửa sổ nằm dưới lớp phủ tối.
bool Canvas(const slint::Rgb8Pixel& pixel) { return Distance(pixel, {0xfa, 0xf6, 0xec}) <= 6; }
bool Ink(const slint::Rgb8Pixel& pixel) { return Distance(pixel, {0xfa, 0xf6, 0xec}) > 90; }
bool Accent(const slint::Rgb8Pixel& pixel) { return Distance(pixel, {0xbd, 0x41, 0x18}) <= 24; }
bool Track(const slint::Rgb8Pixel& pixel) { return Distance(pixel, {0xd8, 0xd0, 0xc1}) <= 12; }

struct Box {
  int x0 = 1 << 30, y0 = 1 << 30, x1 = -1, y1 = -1;
  bool Empty() const { return x1 < x0; }
  int Width() const { return x1 - x0 + 1; }
  int Height() const { return y1 - y0 + 1; }
};

Box Find(const ScaledWindow& screen, int x0, int y0, int x1, int y1, const Predicate& match) {
  Box box;
  for (int y = std::max(y0, 0); y <= std::min(y1, int(screen.extent.height) - 1); ++y)
    for (int x = std::max(x0, 0); x <= std::min(x1, int(screen.extent.width) - 1); ++x)
      if (match(screen.At(x, y))) {
        box.x0 = std::min(box.x0, x); box.y0 = std::min(box.y0, y);
        box.x1 = std::max(box.x1, x); box.y1 = std::max(box.y1, y);
      }
  return box;
}

const std::vector<DisplayCase>& DisplayCases() {
  static const std::vector<DisplayCase> cases = SelectDisplayCases(kDisplayEnv);
  return cases;
}

class Fixture {
 public:
  Fixture(ScaledPlatform& platform, const DisplayCase& display, int language)
      : main_(crossdesk::ui::MainWindow::create()), language_(language) {
    screen_ = platform.adapter;
    PrepareMainWindow(main_, *screen_, display, language);
    main_->set_local_id("123 456 789");
    main_->set_local_password("A1b2C3");
    main_->set_signal_connected(true);
    main_->on_wake_closed([this] { ++closes; });
    main_->on_wake_action([this] { ++actions; });
    main_->on_wake_requested([this](slint::SharedString id) { requested.push_back(std::string(id)); });
    main_->on_recent_connect([this](slint::SharedString) { ++connects; });
    main_->show();
    Render();
    scale_ = main_->get_ui_scale() * screen_->scale;
    titlebar_ = main_->get_design_height() - 650.0f;
  }
  ~Fixture() { main_->hide(); }

  crossdesk::ui::MainWindow& main() { return *main_; }
  const ScaledWindow& screen() const { return *screen_; }
  int language() const { return language_; }
  float Scale() const { return scale_; }
  float ContentTop() const { return titlebar_; }
  int Px(float canvas) const { return int(std::lround(canvas * scale_)); }

  // Hộp thoại không có animation; lần render đầu dựng component của nhánh `if` vừa bật.
  void Render() {
    screen_->software.render(screen_->pixels, screen_->extent.width);
    for (int i = 0; i < 2; ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(3));
      slint::platform::update_timers_and_animations();
    }
    screen_->software.render(screen_->pixels, screen_->extent.width);
  }
  void Key(const slint::SharedString& key) {
    main_->window().dispatch_key_press_event(key);
    main_->window().dispatch_key_release_event(key);
    Render();
  }
  void Click(float canvas_x, float canvas_y) {
    const float unit = main_->get_ui_scale();
    const slint::LogicalPosition point({canvas_x * unit, canvas_y * unit});
    main_->window().dispatch_pointer_move_event(point);
    main_->window().dispatch_pointer_press_event(point, slint::PointerEventButton::Left);
    main_->window().dispatch_pointer_release_event(point, slint::PointerEventButton::Left);
    Render();
  }

  // Cùng phép gán với GuiApplication::SyncWakeDialog.
  crossdesk::WakeDialogView Show(const WakeProgress& progress) {
    const auto view = crossdesk::DescribeWake(
        progress, [](const std::string&) { return std::string(kHelperName); }, language_);
    crossdesk::ui::WakeStatus shown;
    shown.open = true;
    shown.running = view.running;
    shown.device = kTargetName;
    shown.title = slint::SharedString(view.title);
    shown.message = slint::SharedString(view.message);
    shown.hint = slint::SharedString(view.hint);
    shown.remaining = slint::SharedString(view.remaining);
    shown.progress = view.progress;
    if (view.action == Action::kConnect) shown.action = slint::SharedString(l10n::connect[language_]);
    if (view.action == Action::kRetry) shown.action = slint::SharedString(l10n::Literal("重试", language_));
    shown.close = slint::SharedString(view.running ? l10n::cancel[language_] : l10n::message_close[language_]);
    main_->set_wake_status({});
    Render();
    main_->set_wake_status(shown);
    Render();
    return view;
  }
  void Hide() {
    main_->set_wake_status({});
    Render();
  }

  int closes = 0;
  int actions = 0;
  int connects = 0;
  std::vector<std::string> requested;

 private:
  slint::ComponentHandle<crossdesk::ui::MainWindow> main_;
  ScaledWindow* screen_ = nullptr;
  int language_ = 0;
  float scale_ = 1.0f;
  float titlebar_ = 0.0f;
};

bool VerifyDialog(Fixture& f, const crossdesk::WakeDialogView& view, const std::string& label) {
  const auto& s = f.screen();
  const int width = int(s.extent.width), height = int(s.extent.height);
  const int top = int(std::ceil(f.ContentTop() * f.Scale()));
  const Box dialog = Find(s, 0, top, width - 1, height - 1, Canvas);
  if (!Check(!dialog.Empty(), label + ": the dialog must be visible")) return false;
  bool ok = Check(dialog.x0 > 0 && dialog.y0 > top && dialog.x1 < width - 1 && dialog.y1 < height - 1,
                  label + ": the whole dialog must fit inside the window");
  ok &= Check(dialog.Width() <= f.Px(kMaxWidth) + kEdgeTolerance,
              label + ": the dialog must not grow wider with longer text");

  // Viền 1px của hộp thoại nằm ngoài khung màu nền, nên lưới nội dung lùi 23px từ khung đó.
  const int left = dialog.x0 + f.Px(kPadding - 1), right = dialog.x1 - f.Px(kPadding - 1);
  const auto clear = [&](int x0, int y0, int x1, int y1, const char* what) {
    return Check(Find(s, x0, y0, x1, y1, Ink).Empty(), label + ": " + what);
  };
  ok &= clear(dialog.x0 + 1, dialog.y0 + 1, left - 3, dialog.y1 - 1, "text must stay inside the left margin");
  ok &= clear(right + 3, dialog.y0 + 1, dialog.x1 - 1, dialog.y1 - 1, "text must stay inside the right margin");
  ok &= clear(dialog.x0 + 1, dialog.y0 + 1, dialog.x1 - 1, dialog.y0 + f.Px(kPadding - 1) - 2,
              "the title must keep its top margin");
  ok &= clear(dialog.x0 + 1, dialog.y1 - f.Px(kPadding - 1) + 3, dialog.x1 - 1, dialog.y1 - 1,
              "the buttons must keep their bottom margin");

  // Các khối: tiêu đề và tên máy, lời nhắn, thanh tiến độ cùng giờ còn lại, lời khuyên, hàng nút. Câu
  // dài xuống dòng mà khối không cao theo thì hai khối dính vào nhau và số khối đếm được sẽ thiếu.
  std::vector<std::pair<int, int>> blocks;
  for (int y = dialog.y0 + 1; y < dialog.y1; ++y) {
    if (Find(s, left, y, right, y, [](const auto& p) { return Ink(p) || Track(p); }).Empty()) continue;
    if (blocks.empty() || y - blocks.back().second > f.Px(kBlockGap)) blocks.push_back({y, y});
    blocks.back().second = y;
  }
  const std::size_t expected = 2 + !view.message.empty() + view.running + !view.hint.empty();
  if (!Check(blocks.size() == expected, label + ": expected " + std::to_string(expected) +
                                            " separate blocks, found " + std::to_string(blocks.size())))
    return false;

  // Hàng nút kết thúc ở mép phải lưới; nút chính chỉ có khi có việc để làm.
  const auto [row_top, row_bottom] = blocks.back();
  const Box row = Find(s, dialog.x0 + 1, row_top, dialog.x1 - 1, row_bottom, Ink);
  ok &= Check(std::abs(row.x1 - right) <= kEdgeTolerance && row.x0 >= left - kEdgeTolerance,
              label + ": the buttons must end on the right edge of the content grid");
  const Box primary = Find(s, dialog.x0 + 1, row_top, dialog.x1 - 1, row_bottom, Accent);
  ok &= Check(primary.Empty() == (view.action == Action::kNone),
              label + ": the primary button must show exactly when there is something to do");
  if (!primary.Empty()) {
    const Box text = Find(s, primary.x0 + 1, primary.y0 + 1, primary.x1 - 1, primary.y1 - 1,
                          [](const slint::Rgb8Pixel& p) { return !Accent(p); });
    ok &= Check(!text.Empty() && text.x0 - primary.x0 >= f.Px(kButtonLabelPadding) &&
                    primary.x1 - text.x1 >= f.Px(kButtonLabelPadding),
                label + ": the primary button label must keep its padding");
    ok &= Check(std::abs(primary.x1 - right) <= kEdgeTolerance && row.x0 < primary.x0 - f.Px(8.0f),
                label + ": the primary button must sit right of the close button");
  }

  // Thanh tiến độ phủ hết lưới và phần đã qua dài đúng tỉ lệ.
  if (view.running) {
    const auto [bar_top, bar_bottom] = blocks[blocks.size() - 2];
    const Box bar = Find(s, dialog.x0 + 1, bar_top, dialog.x1 - 1, bar_top + f.Px(kBarHeight) + 1,
                         [](const auto& p) { return Accent(p) || Track(p); });
    const Box done = Find(s, dialog.x0 + 1, bar_top, dialog.x1 - 1, bar_top + f.Px(kBarHeight) + 1, Accent);
    ok &= Check(std::abs(bar.x0 - left) <= kEdgeTolerance && std::abs(bar.x1 - right) <= kEdgeTolerance,
                label + ": the progress bar must span the content grid");
    const float ratio = done.Empty() ? 0.0f : float(done.Width()) / float(bar.Width());
    ok &= Check(std::abs(ratio - view.progress) <= 0.02f, label + ": the progress bar must match the time passed");
    ok &= Check(bar_bottom > bar_top + f.Px(kBarHeight) + 2, label + ": the time left must show below the bar");
  }
  return ok;
}

// Slint cắt chữ ở mép phải thay vì để nó tràn, nên câu dài quên xuống dòng vẫn giữ đúng lề. Thêm một ký
// tự vào cuối câu: không điểm ảnh nào đổi nghĩa là cuối câu đã không hiện.
bool VerifyTextEnds(Fixture& f, const std::string& label) {
  using crossdesk::ui::WakeStatus;
  const WakeStatus shown = f.main().get_wake_status();
  const auto before = f.screen().pixels;
  bool ok = true;
  for (const auto field : {&WakeStatus::title, &WakeStatus::message, &WakeStatus::hint}) {
    auto longer = shown;
    if ((longer.*field).empty()) continue;
    const std::string text(longer.*field);
    longer.*field = slint::SharedString(text + "!");
    f.main().set_wake_status(longer);
    f.Render();
    const auto& after = f.screen().pixels;
    ok &= Check(!std::equal(before.begin(), before.end(), after.begin(), after.end(),
                            [](const auto& a, const auto& b) { return Distance(a, b) == 0; }),
                label + ": the end of the text must be visible: " + text);
  }
  f.main().set_wake_status(shown);
  f.Render();
  return ok;
}

bool EvidenceLanguage(int language) { return language == LanguageIndex("en-US") || language == LanguageIndex("vi"); }

bool Evidence(const Fixture& f, const DisplayCase& display, const LanguageCase& language, const std::string& state) {
  const char* directory = std::getenv(kEvidenceEnv);
  if (!directory || !*directory || !EvidenceLanguage(language.index)) return true;
  return WritePpm(f.screen(), std::filesystem::path(directory) / display.name / language.name / (state + ".ppm"));
}

struct Sample {
  std::string name;
  WakeProgress progress;
};

std::vector<Sample> Samples() {
  WakeProgress base;
  base.target_id = kTargetId;
  base.remaining_ms = 127'000;
  std::vector<Sample> samples;
  const auto add = [&](std::string name, const std::function<void(WakeProgress&)>& change) {
    auto progress = base;
    change(progress);
    samples.push_back({std::move(name), progress});
  };
  add("searching", [](auto& p) { p.remaining_ms = 180'000; });
  add("sent-direct", [](auto& p) { p.sent_direct = true; });
  add("asking", [](auto& p) { p.sent_direct = true; p.asking = kTargetId; });
  add("sent-by-helper", [](auto& p) { p.sent_through = kTargetId; p.remaining_ms = 1'000; });
  add("online", [](auto& p) { p.state = State::kOnline; });
  add("timed-out", [](auto& p) { p.state = State::kTimedOut; p.sent_direct = true; });
  for (const auto status : {RelayStatus::kNotAuthorized, RelayStatus::kUnknownTarget, RelayStatus::kNotSameLan,
                            RelayStatus::kRateLimited, RelayStatus::kSendFailed, RelayStatus::kNotSupported,
                            RelayStatus::kNoConnection}) {
    const auto number = std::to_string(int(status));
    add("timed-out-refusal-" + number, [&](auto& p) {
      p.state = State::kTimedOut; p.sent_direct = true; p.refused_by = kTargetId; p.refusal = status;
    });
    add("unreachable-" + number,
        [&](auto& p) { p.state = State::kUnreachable; p.refused_by = kTargetId; p.refusal = status; });
  }
  add("unreachable-no-helper", [](auto& p) { p.state = State::kUnreachable; });
  return samples;
}

bool VerifyDialogs(Fixture& f, const DisplayCase& display, const LanguageCase& language, const std::string& label) {
  bool ok = true;
  for (const auto& sample : Samples()) {
    const auto view = f.Show(sample.progress);
    const std::string where = label + "/" + sample.name;
    const bool passed =
        VerifyDialog(f, view, where) && Evidence(f, display, language, sample.name) && VerifyTextEnds(f, where);
    if (!passed) WriteFailureFrame(f.screen(), kEvidenceEnv, where);
    ok &= passed;

    // Enter làm việc của nút chính, hoặc không làm gì khi chưa có kết quả; Esc luôn đóng.
    f.closes = f.actions = 0;
    f.Key(slint::platform::key_codes::Return);
    ok &= Check(f.actions == (view.action == Action::kNone ? 0 : 1) && f.closes == 0,
                where + ": Enter must run the primary action only");
    f.Key(slint::platform::key_codes::Escape);
    ok &= Check(f.closes == 1, where + ": Esc must close the dialog");
    // Tab đưa focus tới nút đóng trước, nên Enter sau đó đóng chứ không chạy nút chính.
    f.closes = f.actions = 0;
    f.Key(slint::platform::key_codes::Tab);
    f.Key(slint::platform::key_codes::Return);
    ok &= Check(f.closes == 1 && f.actions == 0, where + ": Tab must reach the close button first");
    f.closes = 0;
    f.Key(slint::platform::key_codes::Tab);
    f.Key(slint::platform::key_codes::Return);
    ok &= Check(view.action == Action::kNone ? f.closes == 1 && f.actions == 0 : f.closes == 0 && f.actions == 1,
                where + ": Tab must move between the buttons and stay inside the dialog");
  }
  // Bấm ra ngoài hộp thoại không dừng lượt đánh thức và không chạm tới thẻ bên dưới.
  f.closes = f.actions = f.connects = 0;
  f.Click(kCardLeft + 40.0f, f.ContentTop() + kCardTop + 60.0f);
  ok &= Check(f.closes == 0 && f.actions == 0 && f.connects == 0,
              label + ": clicks outside the dialog must not stop it or reach the window below");
  f.Hide();
  return ok;
}

crossdesk::ui::RecentConnection Device(bool online, bool wakeable, bool lan) {
  crossdesk::ui::RecentConnection device{};
  device.remote_id = kTargetId;
  device.display_name = kTargetName;
  device.platform = "windows";
  device.online = online;
  device.wakeable = wakeable;
  device.lan = lan;
  return device;
}

bool VerifyMenu(Fixture& f, const DisplayCase& display, const LanguageCase& language, const std::string& label) {
  const auto& s = f.screen();
  const float card_top = f.ContentTop() + kCardTop;
  const float card_right = kCardLeft + f.main().get_recent_preview_width();
  const auto open = [&](const crossdesk::ui::RecentConnection& device) {
    f.main().set_recent_connections(std::make_shared<slint::VectorModel<crossdesk::ui::RecentConnection>>(
        std::vector{device}));
    f.Render();
    f.Click(card_right - kMenuTriggerInset, card_top + kMenuTriggerInset);
  };
  const auto choose = [&](int row) {
    for (int i = 0; i < row; ++i) f.Key(slint::platform::key_codes::DownArrow);
    f.Key(slint::platform::key_codes::Return);
  };
  const auto choose_wake = [&] {
    choose(kPowerRow);  // mở menu con, mục đầu được chọn sẵn
    f.Key(slint::platform::key_codes::Return);
  };
  bool ok = true;

  // Máy ngoại tuyến đã có hồ sơ: mục "Đánh thức" bật, mọi nhãn nằm gọn trong menu.
  open(Device(false, true, false));
  const int menu_right = f.Px(card_right - kMenuRight), menu_top = f.Px(card_top + kMenuTop + kMenuPadding);
  // Cùng điều kiện với compact-language của main_window.slint.
  const std::string code = language.name;
  const bool compact = code == "zh-Hans" || code == "zh-Hant" || code == "ja" || code == "ko";
  const int menu_left = menu_right - f.Px(compact ? kMenuCompactWidth : kMenuWidth);
  for (int row = 0; row < kMenuRows; ++row) {
    const float extra = row == kMenuRows - 1 ? kMenuDivider : 0.0f;
    const int y0 = menu_top + f.Px(row * kMenuRow + extra) + f.Px(3.0f), y1 = y0 + f.Px(kMenuRow - 6.0f);
    const auto where = label + " menu row " + std::to_string(row);
    ok &= Check(!Find(s, menu_left + f.Px(kMenuLabel), y0, menu_right - f.Px(10.0f), y1, Ink).Empty(),
                where + ": the label must be visible");
    ok &= Check(Find(s, menu_right - f.Px(10.0f), y0, menu_right - f.Px(2.0f), y1, Ink).Empty(),
                where + ": the label must not run into the edge of the menu");
  }
  if (!ok) WriteFailureFrame(f.screen(), kEvidenceEnv, label + "-menu");
  ok &= Evidence(f, display, language, "menu-offline");
  f.requested.clear();
  choose_wake();
  ok &= Check(f.requested == std::vector<std::string>{kTargetId},
              label + ": choosing Wake must ask for exactly this device");

  // Mọi trường hợp không đánh thức được: mục bị tắt và không gửi yêu cầu nào.
  f.requested.clear();
  for (const auto& device : {Device(true, true, false), Device(false, false, false), Device(false, true, true)}) {
    open(device);
    choose_wake();
    f.Key(slint::platform::key_codes::Escape);  // đóng menu con
    f.Key(slint::platform::key_codes::Escape);  // đóng menu
  }
  auto connected = Device(false, true, false);
  connected.connected = true;
  open(connected);
  choose_wake();
  ok &= Evidence(f, display, language, "menu-connected");
  f.Key(slint::platform::key_codes::Escape);
  f.Key(slint::platform::key_codes::Escape);
  ok &= Check(f.requested.empty(), label + ": a device that cannot be woken must not offer Wake");

  // Mục xoá đã dời xuống một hàng và vẫn là mục xoá.
  open(Device(false, true, false));
  choose(kMenuRows - 1);
  ok &= Check(f.main().get_delete_open() && f.requested.empty(), label + ": the last item must still delete");
  f.main().set_delete_open(false);
  f.Render();
  return ok;
}

}  // namespace

int main() {
  auto owned = std::make_unique<ScaledPlatform>();
  auto* platform = owned.get();
  slint::platform::set_platform(std::move(owned));
  RegisterIconFontLikeApplication();

  if (DisplayCases().empty()) {
    ReportUnknownDisplay(kDisplayEnv);
    return 1;
  }

  bool ok = true;
  for (const auto& display : DisplayCases()) {
    for (const auto& language : AllLanguages()) {
      Fixture fixture(*platform, display, language.index);
      const std::string label = std::string(display.name) + "/" + language.name;
      ok &= VerifyMenu(fixture, display, language, label);
      ok &= VerifyDialogs(fixture, display, language, label);
    }
  }
  if (ok)
    std::cout << "The wake dialog and the Wake menu item fit and take Enter, Esc and Tab "
                 "at every scale and language.\n";
  return ok ? 0 : 1;
}
