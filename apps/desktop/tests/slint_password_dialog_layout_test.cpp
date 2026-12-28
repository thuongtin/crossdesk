// Do fork sở hữu: kiểm tra hộp thoại nhập mật khẩu và báo trạng thái kết nối
// (connection_prompt_dialog.slint) trên MainWindow thật, render bằng software renderer
// ở mọi mức scale DPI, vùng làm việc nhỏ và mọi ngôn ngữ. Lớp lỗi cần bắt là chữ tràn
// ra lề hộp thoại, thành phần lệch khỏi lưới chung (ô nhập, hộp kiểm, đường kẻ, hàng
// nút cùng mép trái và mép phải), các khối xếp chồng chạm nhau và hộp thoại bị cắt trên
// màn hình nhỏ. Test còn kiểm tra hành vi: focus nằm sẵn trong ô nhập, Enter gửi đúng
// một lần, Esc huỷ, ô trống thì nút chính bị tắt, mật khẩu được che cho tới khi bấm
// con mắt và liên kết sao chép lỗi chỉ hiện khi có lỗi. Mọi giá trị mẫu đều là giả.
// Đặt CROSSDESK_PASSWORD_DIALOG_EVIDENCE_DIR để xuất ảnh PPM của từng trạng thái.
#include "slint_component_probe.h"
#include "slint_layout_test_support.h"
#include "temporary_password.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

namespace {

using namespace crossdesk::layout_test;
namespace l10n = crossdesk::localization;

constexpr const char* kDisplayEnv = "CROSSDESK_PASSWORD_DIALOG_DISPLAY";
constexpr const char* kEvidenceEnv = "CROSSDESK_PASSWORD_DIALOG_EVIDENCE_DIR";

// Giá trị mẫu cố ý giả: không phải mật khẩu, ID, địa chỉ hay vân tay khoá thật.
constexpr const char* kFakeTarget = "987 654 321";
constexpr const char* kFakeEndpoint = "192.168.1.20:52888";
constexpr const char* kFakePassword = "Abc123";
constexpr const char* kFakeLanPassword = "Q7r8S9";
// Mã mời của mật khẩu tạm có dạng XXXX-XXXX (9 ký tự), dài hơn mật khẩu cố định 6 ký tự.
constexpr const char* kFakeInvite = "K7MP-Q2XZ";
constexpr const char* kFakeFingerprint =
    "AA:BB:CC:DD:EE:FF:00:11:22:33:44:55:66:77:88:99:"
    "AA:BB:CC:DD:EE:FF:00:11:22:33:44:55:66:77:88:99";

// Hình học của connection_prompt_dialog.slint, đơn vị canvas: viền hộp thoại 1px, lưới
// nội dung lùi 24px hai bên, tiêu đề cách mép trên 22px, hàng nút cách đáy 20px.
constexpr float kBorder = 1.0f;
constexpr float kGutter = 24.0f;
constexpr float kTitleTop = 22.0f;
constexpr float kBottomGutter = 20.0f;
constexpr float kCornerRadius = 12.0f;
// Chiều cao dòng đầu của tiêu đề (chữ 15px hoặc 18px).
constexpr float kTitleLine = 18.0f;
// Ô nhập: viền focus 2px; vùng chữ lùi 12px, nút con mắt rộng 36px ở mép phải và tâm
// nút cách mép phải ô 20px.
constexpr float kFieldBorder = 2.0f;
constexpr float kFieldTextInset = 12.0f;
constexpr float kEyeToggleWidth = 36.0f;
constexpr float kEyeCenterInset = 20.0f;
// Hộp kiểm ghi nhớ (PostcardCheckbox, ControlSize.check): ô vuông tô kín màu nhấn khi được
// chọn, không viền.
using component_probe::kCheckSize;
// Dải phải sạch mực giữa các khối xếp chồng (canvas): tiêu đề với ô nhập, ô nhập với
// khối bên dưới, nội dung với đường kẻ và đường kẻ với hàng nút.
constexpr float kFieldClearance = 8.0f;
constexpr float kSeparatorClearance = 12.0f;
// Chữ trong nút chính phải chừa lề tối thiểu này tới mép nút.
constexpr float kButtonLabelPadding = 6.0f;
// Tâm dọc của nhãn "Ghi nhớ mật khẩu" lệch tâm hộp kiểm không quá chừng này.
constexpr float kCheckboxCenterTolerance = 4.0f;
// Sai số đo cạnh, pixel vật lý: làm tròn toạ độ ở scale lẻ.
constexpr int kEdgeTolerance = 2;
// Mật khẩu bị che: năm chấm đầu phải rộng bằng nhau (chấm thứ sáu có thể dính con trỏ).
constexpr std::size_t kMaskedRuns = 5;

const std::vector<DisplayCase>& DisplayCases() {
  static const std::vector<DisplayCase> cases = SelectDisplayCases(kDisplayEnv);
  return cases;
}

bool Near(const slint::Rgb8Pixel& pixel, int r, int g, int b, int tolerance) {
  return std::abs(pixel.r - r) <= tolerance && std::abs(pixel.g - g) <= tolerance &&
         std::abs(pixel.b - b) <= tolerance;
}
// Nền Postcard (#faf6ec) chỉ còn nguyên màu trong hộp thoại: phần còn lại của cửa sổ
// nằm dưới lớp phủ tối.
bool Canvas(const slint::Rgb8Pixel& pixel) { return Near(pixel, 0xfa, 0xf6, 0xec, 2); }
// Nền ô nhập lúc đang focus; lúc mất focus nó trùng màu ô nhập thường (#f5efe2).
bool FocusedField(const slint::Rgb8Pixel& pixel) { return Near(pixel, 0xff, 0xfd, 0xf7, 2); }
bool Accent(const slint::Rgb8Pixel& pixel) { return Near(pixel, 0xbd, 0x41, 0x18, 10); }
// Đường kẻ #8f9088 và phần pha với nền khi scale lẻ đều là xám trung tính, tối hơn nền.
bool SeparatorGray(const slint::Rgb8Pixel& pixel) {
  const int r = pixel.r, g = pixel.g, b = pixel.b;
  return r >= 110 && r <= 232 && std::abs(r - g) <= 8 && std::abs(g - b) <= 12 &&
         r >= b && r - b <= 16;
}
bool InkOn(const slint::Rgb8Pixel& pixel, const slint::Rgb8Pixel& background) {
  return std::abs(int(pixel.r) - int(background.r)) +
             std::abs(int(pixel.g) - int(background.g)) +
             std::abs(int(pixel.b) - int(background.b)) >
         90;
}
bool Ink(const slint::Rgb8Pixel& pixel) { return InkOn(pixel, {0xfa, 0xf6, 0xec}); }

using Predicate = std::function<bool(const slint::Rgb8Pixel&)>;

struct Box {
  int x0 = 1 << 30, y0 = 1 << 30, x1 = -1, y1 = -1;
  bool Empty() const { return x1 < x0; }
  void Add(int x, int y) {
    x0 = std::min(x0, x); y0 = std::min(y0, y);
    x1 = std::max(x1, x); y1 = std::max(y1, y);
  }
  float CenterY() const { return (y0 + y1) / 2.0f; }
};

// Khung bao mọi pixel thỏa predicate trong vùng [x0, x1] x [y0, y1] (gồm cả hai đầu).
Box Find(const ScaledWindow& screen, int x0, int y0, int x1, int y1, const Predicate& match) {
  Box box;
  x0 = std::max(x0, 0); y0 = std::max(y0, 0);
  x1 = std::min(x1, int(screen.extent.width) - 1);
  y1 = std::min(y1, int(screen.extent.height) - 1);
  for (int y = y0; y <= y1; ++y)
    for (int x = x0; x <= x1; ++x)
      if (match(screen.At(x, y))) box.Add(x, y);
  return box;
}

struct Span {
  int begin = 0;
  int end = -1;  // bao gồm cả end
  int Width() const { return end - begin + 1; }
};

Span LongestRun(const ScaledWindow& screen, int y, int x0, int x1, const Predicate& match) {
  Span best, run;
  for (int x = x0; x <= x1; ++x) {
    if (!match(screen.At(x, y))) { run = {x + 1, x}; continue; }
    if (run.end < run.begin) run.begin = x;
    run.end = x;
    if (run.Width() > best.Width()) best = run;
  }
  return best;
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
    main_->on_connection_submit_password([this](slint::SharedString password, bool remember) {
      submitted.push_back(std::string(password));
      remembered = remember;
    });
    main_->on_connection_cancel([this] { ++cancels; });
    main_->on_connection_acknowledge([this] { ++acknowledgements; });
    main_->on_connection_retry([this] { ++retries; });
    // Dùng đúng quy tắc nhận mã mời của ứng dụng để hộp thoại đổi sang chế độ mã mời.
    main_->on_is_invite([](slint::SharedString input) {
      return !crossdesk::TemporaryPassword::Normalize(std::string_view(input)).empty();
    });
    main_->on_lan_connect([this](slint::SharedString, slint::SharedString,
                                 slint::SharedString password, bool remember, bool) {
      submitted.push_back(std::string(password));
      remembered = remember;
    });
    main_->on_lan_cancel_connect([this] { ++cancels; });
    main_->show();
    Render();
    scale_ = main_->get_ui_scale() * screen_->scale;
    content_top_ = (main_->get_design_height() - 650.0f) * scale_;
  }
  ~Fixture() { main_->hide(); }

  crossdesk::ui::MainWindow& main() { return *main_; }
  const ScaledWindow& screen() const { return *screen_; }
  int language() const { return language_; }
  // Số pixel vật lý trên mỗi đơn vị canvas.
  float Scale() const { return scale_; }
  int ContentTop() const { return int(std::ceil(content_top_)); }

  // Hộp thoại chỉ có timer 1ms (đưa focus vào ô nhập) và không chạy animation khi đổi
  // trạng thái, nên vài ms là đủ thay cho 256ms của ScaledWindow::Settle. Lần render
  // đầu dựng component của nhánh `if` vừa bật, nhờ đó timer focus của nó mới bắt đầu.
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
  void Type(std::string_view text) {
    for (const char ch : text) Key(slint::SharedString(std::string(1, ch)));
  }
  void ClickPhysical(float x, float y) {
    const slint::LogicalPosition point({x / screen_->scale, y / screen_->scale});
    main_->window().dispatch_pointer_move_event(point);
    main_->window().dispatch_pointer_press_event(point, slint::PointerEventButton::Left);
    main_->window().dispatch_pointer_release_event(point, slint::PointerEventButton::Left);
    Render();
  }
  // Đưa con trỏ ra góc cửa sổ để tooltip con mắt không che tiêu đề ở lần đo sau.
  void ParkPointer() {
    main_->window().dispatch_pointer_move_event(slint::LogicalPosition({1.0f, 1.0f}));
    Render();
  }

  void Close() {
    main_->set_lan_open(false);
    main_->set_connection_dialog_open(false);
    Render();
  }
  void OpenIdPrompt(const std::string& title, bool required, bool validating, bool pending,
                    bool has_error, const char* password) {
    Close();
    main_->set_connection_status_text(slint::SharedString(title));
    main_->set_connection_password_required(required);
    main_->set_connection_validating(validating);
    main_->set_connection_pending(pending);
    main_->set_connection_target(kFakeTarget);
    main_->set_connection_has_error(has_error);
    main_->set_connection_password(password);
    main_->set_connection_remember_password(true);
    main_->set_connection_dialog_open(true);
    Render();
  }
  void OpenLanPrompt(bool key_change, const char* password) {
    Close();
    main_->set_lan_connecting(false);
    main_->set_lan_message("");
    main_->set_lan_prompt_endpoint(kFakeEndpoint);
    main_->set_lan_key_change(key_change ? kFakeFingerprint : "");
    main_->set_lan_access_password(password);
    main_->set_lan_remember_password(true);
    main_->set_lan_open(true);
    Render();
  }

  std::vector<std::string> submitted;
  bool remembered = false;
  int cancels = 0;
  int acknowledgements = 0;
  int retries = 0;

 private:
  slint::ComponentHandle<crossdesk::ui::MainWindow> main_;
  ScaledWindow* screen_ = nullptr;
  int language_ = 0;
  float scale_ = 1.0f;
  float content_top_ = 0.0f;
};

// Thành phần mong đợi của một trạng thái hộp thoại.
struct Expect {
  bool entry;    // ô nhập mật khẩu và hộp kiểm ghi nhớ
  bool link;     // liên kết phụ màu nhấn dưới ô nhập (sao chép lỗi, sao chép vân tay)
  bool primary;  // nút chính màu nhấn đang bật
  // Mã mời: dòng ghi chú "không lưu mật khẩu tạm" thay chỗ hộp kiểm ghi nhớ.
  bool notice = false;
};

// Vị trí đo được, pixel vật lý; field là phần nền bên trong viền focus của ô nhập.
struct Measured {
  Box dialog;
  Box field;
  int left = 0;
  int right = 0;
};

bool VerifyLayout(Fixture& f, const Expect& expect, const std::string& label,
                  Measured* measured = nullptr) {
  const auto& s = f.screen();
  const float k = f.Scale();
  const int width = int(s.extent.width), height = int(s.extent.height);
  const int tolerance = kEdgeTolerance;
  const auto px = [k](float canvas) { return int(std::lround(canvas * k)); };

  const Box dialog = Find(s, 0, f.ContentTop(), width - 1, height - 1, Canvas);
  if (!Check(!dialog.Empty(), label + ": the dialog surface must be visible")) return false;
  bool ok = Check(dialog.x0 > 0 && dialog.y0 > f.ContentTop() && dialog.x1 < width - 1 &&
                      dialog.y1 < height - 1,
                  label + ": the whole dialog must fit inside the window");
  // Lưới nội dung tính từ mép trong của viền hộp thoại.
  const int left = dialog.x0 + px(kGutter - kBorder);
  const int right = dialog.x1 - px(kGutter - kBorder);
  const int corner = px(kCornerRadius);
  const auto clear = [&](int x0, int y0, int x1, int y1, const std::string& what) {
    return Check(Find(s, x0, y0, x1, y1, Ink).Empty(), label + ": " + what);
  };

  // Lề quanh lưới nội dung không có nét chữ hay thành phần nào lọt vào.
  ok &= clear(dialog.x0 + 1, dialog.y0 + corner, left - 3, dialog.y1 - corner,
              "text and controls must stay inside the left margin");
  ok &= clear(right + 3, dialog.y0 + corner, dialog.x1 - 1, dialog.y1 - corner,
              "text and controls must stay inside the right margin");
  ok &= clear(dialog.x0 + corner, dialog.y0 + 1, dialog.x1 - corner,
              dialog.y0 + px(kTitleTop - kBorder) - 4, "the title must keep its top margin");
  ok &= clear(dialog.x0 + corner, dialog.y1 - px(kBottomGutter - kBorder) + 3,
              dialog.x1 - corner, dialog.y1 - 1, "the buttons must keep their bottom margin");
  // Dòng đầu của tiêu đề phải có chữ: chuỗi trạng thái tra ra rỗng (thiếu trong catalog)
  // vẫn chiếm một dòng trống nên bố cục trông như đúng.
  const int title_top = dialog.y0 + px(kTitleTop - kBorder);
  ok &= Check(!Find(s, left, title_top, right, title_top + px(kTitleLine), Ink).Empty(),
              label + ": the dialog title must not be empty");

  // Đường kẻ phía trên hàng nút: các hàng có một đoạn xám liền gần bằng bề rộng lưới.
  int separator_top = -1, separator_bottom = -1;
  Span separator;
  for (int y = dialog.y0 + corner; y <= dialog.y1 - corner; ++y) {
    const Span run = LongestRun(s, y, dialog.x0 + 1, dialog.x1 - 1, SeparatorGray);
    if (run.Width() < (right - left) * 3 / 4) continue;
    if (separator_top < 0) separator_top = y;
    separator_bottom = y;
    if (run.Width() > separator.Width()) separator = run;
  }
  if (!Check(separator_top >= 0, label + ": the separator above the buttons must be visible"))
    return false;
  ok &= Check(separator_bottom - separator_top <= int(std::ceil(k)) + 1,
              label + ": exactly one separator line must cross the dialog");
  ok &= Check(std::abs(separator.begin - left) <= tolerance &&
                  std::abs(separator.end - right) <= tolerance,
              label + ": the separator must span the content grid");

  // Hàng nút: nằm gọn trong lưới, nút cuối chạm mép phải lưới. Bỏ các hàng của góc bo
  // tròn phía dưới vì lớp phủ tối lộ ra ở đó; lề dưới đã được kiểm ở trên.
  const int body_bottom = dialog.y1 - corner;
  const Box buttons = Find(s, dialog.x0 + 1, separator_bottom + 1, dialog.x1 - 1,
                           body_bottom, Ink);
  ok &= Check(!buttons.Empty() && buttons.x0 >= left - tolerance &&
                  std::abs(buttons.x1 - right) <= tolerance,
              label + ": the buttons must end on the right edge of the content grid");
  ok &= clear(left, separator_top - px(kSeparatorClearance), right, separator_top - 1,
              "content must leave clear space above the separator");
  ok &= clear(left, separator_bottom + 1, right, separator_bottom + px(kSeparatorClearance),
              "the buttons must leave clear space below the separator");
  const Box accent = Find(s, dialog.x0 + 1, separator_bottom + 1, dialog.x1 - 1,
                          body_bottom, Accent);
  if (expect.primary) {
    ok &= Check(!accent.Empty() && std::abs(accent.x1 - right) <= tolerance,
                label + ": the enabled primary button must sit on the right edge");
    if (!accent.Empty()) {
      // Chỉ một nút được tô màu nhấn: hai nút chính cạnh nhau tách thành hai đoạn trên
      // cùng một hàng nên đoạn dài nhất ngắn hơn cả khối màu nhấn. Đo ở sát mép trên của
      // nút, phía trên nhãn, vì chữ trắng cắt ngang hàng giữa.
      const Span run = LongestRun(s, accent.y0 + std::max(1, px(2)), accent.x0, accent.x1, Accent);
      ok &= Check(run.Width() >= accent.x1 - accent.x0 + 1 - tolerance,
                  label + ": exactly one button may use the primary accent");
      const Box text = Find(s, accent.x0 + 1, accent.y0 + 1, accent.x1 - 1, accent.y1 - 1,
                            [](const slint::Rgb8Pixel& p) { return !Accent(p); });
      ok &= Check(!text.Empty() && text.x0 - accent.x0 >= px(kButtonLabelPadding) &&
                      accent.x1 - text.x1 >= px(kButtonLabelPadding),
                  label + ": the primary button label must keep its padding");
    }
  } else {
    ok &= Check(accent.Empty(), label + ": no enabled primary action may show here");
  }

  // Ô nhập: phủ đúng lưới, tách khỏi tiêu đề và khối bên dưới.
  const Box field = Find(s, dialog.x0 + 1, dialog.y0 + 1, dialog.x1 - 1, separator_top - 1,
                         FocusedField);
  const int field_border = px(kFieldBorder);
  int below_field = dialog.y0 + 1;
  if (expect.entry) {
    if (!Check(!field.Empty(), label + ": the password field must be visible and focused"))
      return false;
    ok &= Check(std::abs(field.x0 - field_border - left) <= tolerance &&
                    std::abs(field.x1 + field_border - right) <= tolerance,
                label + ": the password field must span the content grid");
    ok &= clear(left, field.y0 - field_border - px(kFieldClearance), right,
                field.y0 - field_border - 1, "the heading must not touch the password field");
    ok &= clear(left, field.y1 + field_border + 1, right,
                field.y1 + field_border + px(kFieldClearance),
                "the password field must not touch the controls below it");
    below_field = field.y1 + field_border + 2;
  } else {
    ok &= Check(field.Empty(), label + ": status-only prompts must not show a password field");
  }

  // Hộp kiểm ghi nhớ cũng tô màu nhấn như liên kết phụ, nên nhận ra nó bằng hình: chỉ ô vuông
  // tô kín mới có hàng màu nhấn liền mạch gần bằng cạnh ô; nét chữ và icon 12px của liên kết
  // không bao giờ dài tới vậy. Hàng giữa bị dấu tích cắt đôi nhưng hàng trên và dưới vẫn liền.
  // Chữ Ả Rập nối liền thành nét ngang dài hơn cạnh ô, nhưng nằm sau icon của liên kết; ô kiểm thì
  // luôn bắt đầu ở mép trái lưới, nên chỉ nhận đoạn bắt đầu gần mép đó.
  Box check;
  const int check_run = px(kCheckSize) - tolerance - 2;
  for (int y = below_field; y < separator_top; ++y) {
    const Span run = LongestRun(s, y, dialog.x0 + 1, dialog.x1 - 1, Accent);
    if (run.Width() < check_run || run.begin > left + px(kCheckSize) / 2) continue;
    check.Add(run.begin, y);
    check.Add(run.end, y);
  }

  // Liên kết phụ màu nhấn chỉ hiện khi trạng thái có việc để làm với nó; nó nằm trên hàng hộp
  // kiểm nên chỉ tìm phía trên ô vuông (chừa 2px viền khử răng cưa của ô).
  const int link_bottom = check.Empty() ? separator_top - 1 : check.y0 - px(2) - 1;
  const Box link = Find(s, dialog.x0 + 1, below_field, dialog.x1 - 1, link_bottom, Accent);
  ok &= Check(link.Empty() != expect.link,
              label + (expect.link ? ": the secondary link must be visible"
                                   : ": the secondary link must stay hidden without an error"));
  // Icon của liên kết thẳng mép trái lưới; cho thêm 1px canvas vì nét icon có lề riêng.
  if (!link.Empty())
    ok &= Check(link.x0 >= left - tolerance && link.x0 <= left + px(1) + tolerance &&
                    link.x1 <= right,
                label + ": the secondary link must start on the content grid and stay inside it");

  // Hộp kiểm ghi nhớ: cùng mép trái với ô nhập, nhãn canh giữa theo chiều dọc.
  if (expect.entry && expect.notice) {
    ok &= Check(check.Empty(),
                label + ": an invite code must hide the remember-password checkbox");
    const Box notice = Find(s, left, below_field, right, separator_top - 1, Ink);
    ok &= Check(!notice.Empty() && notice.x0 <= left + px(2) + tolerance,
                label + ": the invite notice must show on the content grid below the field");
  } else if (expect.entry) {
    if (!Check(!check.Empty(), label + ": the remember-password checkbox must be visible"))
      return false;
    ok &= Check(std::abs(check.x0 - left) <= tolerance,
                label + ": the checkbox must align with the left edge of the password field");
    ok &= component_probe::VerifyCheckboxSize(k, label, check.x0, check.y0, check.x1, check.y1);
    // Viền khử răng cưa của chữ liên kết không khớp màu nhấn nên phải lùi thêm vài pixel.
    const int label_top = link.Empty() ? below_field : std::max(below_field, link.y1 + px(6));
    const Box text = Find(s, check.x1 + px(3), label_top, right, separator_top - 1, Ink);
    ok &= Check(!text.Empty() &&
                    std::abs(text.CenterY() - check.CenterY()) <= kCheckboxCenterTolerance * k,
                label + ": the remember-password label must be centred on its checkbox");
  } else {
    ok &= Check(check.Empty(), label + ": status-only prompts must not show the checkbox");
  }

  if (measured) *measured = {dialog, field, left, right};
  return ok;
}

// Các đoạn cột có mực trong vùng chữ của ô nhập: chấm che mật khẩu rộng bằng nhau, còn
// chữ thật có độ rộng khác nhau.
std::vector<Span> GlyphRuns(const Fixture& f, const Measured& m) {
  const auto& s = f.screen();
  const float k = f.Scale();
  const int border = int(std::lround(kFieldBorder * k));
  const int x0 = m.field.x0 - border + int(std::lround(kFieldTextInset * k));
  const int x1 = m.field.x1 + border -
                 int(std::lround((kFieldTextInset + kEyeToggleWidth) * k));
  const int y0 = m.field.y0 + int(std::lround(3 * k));
  const int y1 = m.field.y1 - int(std::lround(3 * k));
  const slint::Rgb8Pixel fill{0xff, 0xfd, 0xf7};
  std::vector<Span> runs;
  for (int x = x0; x <= x1; ++x) {
    bool ink = false;
    for (int y = y0; y <= y1 && !ink; ++y) ink = InkOn(s.At(x, y), fill);
    if (!ink) continue;
    if (!runs.empty() && runs.back().end == x - 1) runs.back().end = x;
    else runs.push_back({x, x});
  }
  return runs;
}

bool LooksMasked(const std::vector<Span>& runs) {
  if (runs.size() < kMaskedRuns) return false;
  const auto [low, high] = std::minmax_element(
      runs.begin(), runs.begin() + kMaskedRuns,
      [](const Span& a, const Span& b) { return a.Width() < b.Width(); });
  return high->Width() - low->Width() <= 1;
}

// on_revealed chạy lúc mật khẩu đang hiện (để chụp ảnh evidence) và trả false khi lỗi.
bool VerifyMasking(Fixture& f, const Measured& m, const std::string& label,
                   const std::function<bool()>& on_revealed) {
  bool ok = Check(LooksMasked(GlyphRuns(f, m)),
                  label + ": the password must be masked by default");
  const float eye_x = m.field.x1 + kFieldBorder * f.Scale() - kEyeCenterInset * f.Scale();
  const float eye_y = (m.field.y0 + m.field.y1) / 2.0f;
  f.ClickPhysical(eye_x, eye_y);
  ok &= Check(!LooksMasked(GlyphRuns(f, m)),
              label + ": the eye button must reveal the password");
  ok &= on_revealed();
  f.ClickPhysical(eye_x, eye_y);
  ok &= Check(LooksMasked(GlyphRuns(f, m)),
              label + ": the eye button must hide the password again");
  ok &= Check(std::string(f.main().get_connection_password()) == kFakePassword,
              label + ": revealing the password must not change it");
  f.ParkPointer();
  return ok;
}

bool EvidenceLanguage(int language) {
  return language == LanguageIndex("en-US") || language == LanguageIndex("vi");
}

// Ghi ảnh trạng thái hiện tại khi có thư mục evidence (chỉ tiếng Anh và tiếng Việt).
bool Evidence(const Fixture& f, const DisplayCase& display, const LanguageCase& language,
              const char* state) {
  const char* directory = std::getenv(kEvidenceEnv);
  if (!directory || !*directory || !EvidenceLanguage(language.index)) return true;
  return WritePpm(f.screen(), std::filesystem::path(directory) / display.name /
                                  language.name / (std::string(state) + ".ppm"));
}

bool VerifyIdPrompts(Fixture& f, const DisplayCase& display, const LanguageCase& language,
                     const std::string& label) {
  const int lang = f.language();
  const std::string input = crossdesk::ui_localization::WithoutTrailingColon(
      l10n::input_password[lang]);
  auto& main = f.main();
  bool ok = true;
  const auto step = [&](bool passed, const char* state) {
    if (!passed) WriteFailureFrame(f.screen(), kEvidenceEnv, label + "-" + state);
    ok &= passed && Evidence(f, display, language, state);
  };

  // Lần nhập đầu: ô trống, nút chính tắt, không có liên kết lỗi; Enter không gửi gì.
  f.OpenIdPrompt(input, true, false, false, false, "");
  step(VerifyLayout(f, {true, false, false}, label + "/id-empty"), "id-empty");
  f.Key(slint::platform::key_codes::Return);
  ok &= Check(f.submitted.empty(), label + ": Enter must not submit an empty password");

  // Phím thật (không ghi thẳng property) tới được ô nhập: focus nằm sẵn trong ô.
  f.Type(kFakePassword);
  ok &= Check(std::string(main.get_connection_password()) == kFakePassword,
              label + ": keyboard focus must start in the password field");
  Measured typed;
  step(VerifyLayout(f, {true, false, true}, label + "/id-typed", &typed), "id-typed");
  ok &= VerifyMasking(f, typed, label + "/id-typed", [&] {
    return Evidence(f, display, language, "id-revealed");
  });
  f.Key(slint::platform::key_codes::Return);
  ok &= Check(f.submitted == std::vector<std::string>{kFakePassword} && f.remembered,
              label + ": Enter must submit the password and remember choice exactly once");
  f.Key(slint::platform::key_codes::Escape);
  ok &= Check(f.cancels == 1, label + ": Esc must cancel the password prompt");

  // Sai mật khẩu: tiêu đề nhập lại, liên kết sao chép lỗi hiện dưới ô nhập.
  f.OpenIdPrompt(l10n::reinput_password[lang], true, false, false, true, kFakePassword);
  step(VerifyLayout(f, {true, true, true}, label + "/id-wrong-password"), "id-wrong-password");

  f.OpenIdPrompt(l10n::validate_password[lang], true, true, false, false, "");
  step(VerifyLayout(f, {false, false, false}, label + "/id-validating"), "id-validating");

  // Đang chờ máy đích: chỉ có nút huỷ, Esc huỷ.
  f.OpenIdPrompt(l10n::join_checking[lang], false, false, true, false, "");
  step(VerifyLayout(f, {false, false, false}, label + "/id-pending"), "id-pending");
  f.Key(slint::platform::key_codes::Escape);
  ok &= Check(f.cancels == 2, label + ": Esc must cancel a pending connection");

  // Kết nối thất bại với lời giải thích dài nhất mà PollIdJoin có thể hiện: liên kết lỗi
  // và nút OK; Enter, Esc đều đóng.
  f.OpenIdPrompt(l10n::Literal("连接信令服务器超时，请检查网络后重试。", lang), false, false, false,
                 true, "");
  step(VerifyLayout(f, {false, true, true}, label + "/id-failed"), "id-failed");
  f.Key(slint::platform::key_codes::Return);
  f.Key(slint::platform::key_codes::Escape);
  ok &= Check(f.acknowledgements == 2,
              label + ": Enter and Esc must both dismiss a failed connection");

  // Kết nối dừng mà còn thử lại được: nút Thử lại là nút chính duy nhất, OK lùi thành
  // nút phụ; Enter thử lại, Esc vẫn đóng.
  f.OpenIdPrompt(l10n::Literal("连接信令服务器超时，请检查网络后重试。", lang), false, false, false,
                 true, "");
  main.set_connection_retry_label(slint::SharedString(l10n::Literal("重试", lang)));
  f.Render();
  step(VerifyLayout(f, {false, true, true}, label + "/id-retry"), "id-retry");
  f.Key(slint::platform::key_codes::Return);
  ok &= Check(f.retries == 1 && f.acknowledgements == 2,
              label + ": Enter must retry a stopped connection that offers Retry");
  f.Key(slint::platform::key_codes::Escape);
  ok &= Check(f.acknowledgements == 3, label + ": Esc must still dismiss the retry prompt");
  main.set_connection_retry_label("");

  // Mã mời 9 ký tự: gửi được dù dài hơn mật khẩu cố định, ký tự thứ 10 bị chặn, ghi chú
  // thay hộp kiểm và mã mời không bao giờ được ghi nhớ.
  f.submitted.clear();
  f.OpenIdPrompt(input, true, false, false, false, "");
  f.Type(std::string(kFakeInvite) + "9");
  ok &= Check(std::string(main.get_connection_password()) == kFakeInvite,
              label + ": the ID prompt must take a 9-character invite code and stop there");
  step(VerifyLayout(f, {true, false, true, true}, label + "/id-invite"), "id-invite");
  f.Key(slint::platform::key_codes::Return);
  ok &= Check(f.submitted == std::vector<std::string>{kFakeInvite} && !f.remembered,
              label + ": Enter must submit the invite code once without remembering it");
  f.Key(slint::platform::key_codes::Escape);
  return ok;
}

bool VerifyLanPrompts(Fixture& f, const DisplayCase& display, const LanguageCase& language,
                      const std::string& label) {
  bool ok = true;
  const auto step = [&](bool passed, const char* state) {
    if (!passed) WriteFailureFrame(f.screen(), kEvidenceEnv, label + "-" + state);
    ok &= passed && Evidence(f, display, language, state);
  };
  f.submitted.clear();
  f.cancels = 0;

  // Kết nối IP cần đủ 6 ký tự mới gửi được.
  f.OpenLanPrompt(false, "");
  step(VerifyLayout(f, {true, false, false}, label + "/lan-empty"), "lan-empty");
  const std::string lan_password = kFakeLanPassword;
  f.Type(lan_password.substr(0, 5));
  f.Key(slint::platform::key_codes::Return);
  ok &= Check(f.submitted.empty(), label + ": a short IP password must not be submitted");
  f.Type(lan_password.substr(5));
  step(VerifyLayout(f, {true, false, true}, label + "/lan-typed"), "lan-typed");
  f.Key(slint::platform::key_codes::Return);
  ok &= Check(f.submitted == std::vector<std::string>{lan_password},
              label + ": Enter must submit the IP password exactly once");
  f.Key(slint::platform::key_codes::Escape);
  ok &= Check(f.cancels == 1 && !f.main().get_lan_open(),
              label + ": Esc must cancel and close the IP prompt");

  // Mã mời qua IP: 9 ký tự vẫn gửi được, ghi chú thay hộp kiểm, không ghi nhớ.
  f.submitted.clear();
  f.OpenLanPrompt(false, "");
  f.Type(kFakeInvite);
  step(VerifyLayout(f, {true, false, true, true}, label + "/lan-invite"), "lan-invite");
  f.Key(slint::platform::key_codes::Return);
  ok &= Check(f.submitted == std::vector<std::string>{kFakeInvite} && !f.remembered,
              label + ": Enter must submit the IP invite code once without remembering it");

  // Đổi khoá máy chủ: vân tay dài xuống dòng trong lưới, có liên kết sao chép vân tay.
  f.OpenLanPrompt(true, kFakeLanPassword);
  step(VerifyLayout(f, {true, true, true}, label + "/lan-key-change"), "lan-key-change");
  f.Close();
  return ok;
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
    for (const auto& language : AllLanguages()) {
      // Mỗi ngôn ngữ dùng một cửa sổ mới để trạng thái trước không lọt sang.
      Fixture fixture(*platform, display, language.index);
      const std::string label = std::string(display.name) + "/" + language.name;
      ok &= VerifyIdPrompts(fixture, display, language, label);
      ok &= VerifyLanPrompts(fixture, display, language, label);
    }
  }
  if (ok)
    std::cout << "Connection prompts keep one grid, mask passwords and handle Enter/Esc "
                 "at every scale and language.\n";
  return ok ? 0 : 1;
}
