#ifndef CROSSDESK_GUI_RUNTIME_TEST_RELEASE_SMOKE_H_
#define CROSSDESK_GUI_RUNTIME_TEST_RELEASE_SMOKE_H_

// Cổng smoke phát hành: hai bản CrossDesk cách ly trên cùng máy nối nhau qua LAN trực tiếp,
// truyền khung hình tổng hợp, input chỉ ghi lại và clipboard trong bộ nhớ. Chỉ bật khi hồ sơ
// kiểm thử (CROSSDESK_TEST_PROFILE) có tệp release-smoke.conf hợp lệ, và chỉ trên Windows và
// macOS. Khi bật, app không bao giờ chụp màn hình thật, không tiêm input vào hệ điều hành và
// không đọc hay ghi clipboard thật.

#include <filesystem>
#include <optional>
#include <vector>

#include "runtime/test_release_smoke_core.h"
#include "runtime/test_release_smoke_displays.h"
#include "runtime/test_release_smoke_typing.h"

namespace crossdesk {

class GuiRuntime;
class KeyboardCapturer;
class MouseController;
class ScreenCapturer;

namespace release_smoke {

// Đọc cấu hình một lần cho cả tiến trình. Tệp có mà sai thì ghi báo cáo config_invalid,
// trả false, và app chạy như một bản test bình thường không có thiết bị tổng hợp.
bool Active();
// Chỉ gọi khi Active() trả true.
const Config& CurrentConfig();
InputLog& Inputs();
TypingLog& Typing();
// Vết gõ trong hồ sơ của bên điều khiển: rỗng khi script không đặt tệp, nullopt khi tệp hỏng.
std::optional<std::vector<TypingStep>> LoadTypingTrace();
// Chỉ ghi khi host đã nhận phím hoặc chữ nào đó.
bool WriteTypingLog();
// Vùng hình của cửa sổ phiên, thay cho cỡ cửa sổ thật; chỉ đọc và ghi trên luồng GUI.
VideoArea& SessionVideoArea();
// Tab màn hình mà driver muốn bấm; GuiApplication gọi đúng callback của cửa sổ phiên rồi đặt lại -1.
// Chỉ đọc và ghi trên luồng GUI.
int& PickedDisplayTab();
// Trạng thái công tắc "Match my screen" mà driver muốn; GuiApplication gọi đúng callback của cửa sổ phiên
// rồi xoá. Chỉ đọc và ghi trên luồng GUI.
std::optional<bool>& WantedMatchScreen();
// Ghi báo cáo vào hồ sơ kiểm thử theo kiểu tệp tạm rồi đổi tên, nên script đọc không bao giờ
// thấy JSON viết dở.
void WriteReport(const Report& report);

// Gọi trước khi khởi tạo LAN: khoá mọi truy vấn giao diện vào đúng địa chỉ cấu hình và, với
// host, đặt mật khẩu cùng cổng nghe trong kho danh tính LAN của hồ sơ.
void Prepare(const std::filesystem::path& lan_directory);

// Thiết bị thay thế. Trả nullptr khi smoke không bật; caller xoá bằng delete như thiết bị thật.
SyntheticDisplays& DisplayModes();  // chỉ gọi khi Active() trả true
ScreenCapturer* NewScreenCapturer();
MouseController* NewMouseController();
KeyboardCapturer* NewKeyboardCapturer();
bool IsSynthetic(const ScreenCapturer* capturer);
bool IsRecording(const MouseController* controller);
bool IsRecording(const KeyboardCapturer* capturer);

}  // namespace release_smoke

// Driver chạy trên luồng GUI mỗi tick; friend của GuiRuntime và SessionDeviceManager.
class TestReleaseSmoke {
 public:
  static void Poll(GuiRuntime& runtime);

 private:
  // Lớp lồng của một lớp friend cũng được quyền của friend đó (định nghĩa trong .cpp).
  class Driver;
};

}  // namespace crossdesk

#endif  // CROSSDESK_GUI_RUNTIME_TEST_RELEASE_SMOKE_H_
