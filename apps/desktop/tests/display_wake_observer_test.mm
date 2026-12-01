#import <AppKit/AppKit.h>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

#include "display_wake_observer.h"

// Test chỉ phát thông báo lên các NSNotificationCenter trong tiến trình: center
// do test tạo và center của NSWorkspace. Không phát thông báo phân tán ra hệ
// thống, không tạo cửa sổ, không kích hoạt app và không khoá màn hình.

namespace {

NSString* const kUnlocked = @"com.apple.screenIsUnlocked";

bool Expect(bool condition, const char* message) {
  if (condition) return true;
  std::cerr << message << '\n';
  return false;
}

std::string ReadSource(const char* relative) {
  // Đi ngược từ thư mục chạy test lên gốc repo để đọc mã nguồn thật.
  for (auto dir = std::filesystem::current_path(); !dir.empty();
       dir = dir.parent_path()) {
    const auto file = dir / relative;
    if (std::filesystem::exists(dir / "xmake.lua") && std::filesystem::exists(file)) {
      std::ifstream stream(file, std::ios::binary);
      std::ostringstream content;
      content << stream.rdbuf();
      return content.str();
    }
    if (dir == dir.parent_path()) break;
  }
  return {};
}

void Post(NSNotificationCenter* center, NSNotificationName name) {
  [center postNotificationName:name object:nil];
}

}  // namespace

int main() {
  bool ok = true;
  @autoreleasepool {
    NSNotificationCenter* workspace = [[NSNotificationCenter alloc] init];
    NSNotificationCenter* distributed = [[NSNotificationCenter alloc] init];
    NSArray<NSNotificationName>* workspace_names = @[
      NSWorkspaceScreensDidWakeNotification, NSWorkspaceDidWakeNotification,
      NSWorkspaceSessionDidBecomeActiveNotification
    ];

    {
      crossdesk::DisplayWakeObserver observer;
      ok &= Expect(!observer.Consume(), "a new observer has nothing pending");
      Post(workspace, NSWorkspaceScreensDidWakeNotification);
      ok &= Expect(!observer.Consume(), "an observer that has not started ignores notifications");

      observer.StartWithCenters((__bridge void*)workspace, (__bridge void*)distributed);
      for (NSNotificationName name in workspace_names) {
        Post(workspace, name);
        ok &= Expect(observer.Consume(), "every workspace wake notification must request a redraw");
        ok &= Expect(!observer.Consume(), "a redraw request must be consumed once");
      }
      Post(distributed, kUnlocked);
      ok &= Expect(observer.Consume(), "unlocking the screen must request a redraw");

      // Mỗi tên chỉ được nghe trên đúng center của nó.
      Post(workspace, kUnlocked);
      Post(distributed, NSWorkspaceScreensDidWakeNotification);
      Post(workspace, NSWorkspaceWillSleepNotification);
      Post(workspace, NSWorkspaceScreensDidSleepNotification);
      ok &= Expect(!observer.Consume(), "unrelated notifications must not request a redraw");

      // Hai thông báo liên tiếp trước một tick gộp thành một lần vẽ lại.
      Post(workspace, NSWorkspaceScreensDidWakeNotification);
      Post(distributed, kUnlocked);
      ok &= Expect(observer.Consume(), "notifications before a tick must request a redraw");
      ok &= Expect(!observer.Consume(), "notifications before a tick must be coalesced");

      // Gọi Start lần nữa không đăng ký thêm, kể cả với center khác.
      NSNotificationCenter* other = [[NSNotificationCenter alloc] init];
      observer.StartWithCenters((__bridge void*)other, (__bridge void*)other);
      observer.Start();
      Post(other, NSWorkspaceScreensDidWakeNotification);
      Post(other, kUnlocked);
      ok &= Expect(!observer.Consume(), "a started observer must not register again");
      Post(workspace, NSWorkspaceDidWakeNotification);
      ok &= Expect(observer.Consume(), "the first registration must stay active");
    }

    // Observer đã huỷ phải tự gỡ đăng ký: phát lại không được chạm vào bộ nhớ đã giải phóng.
    for (NSNotificationName name in workspace_names) Post(workspace, name);
    Post(distributed, kUnlocked);

    {
      // Start() thật đăng ký với center của NSWorkspace. Phát thông báo lên center
      // này chỉ tới observer trong chính tiến trình test.
      crossdesk::DisplayWakeObserver observer;
      observer.Start();
      Post(NSWorkspace.sharedWorkspace.notificationCenter, NSWorkspaceScreensDidWakeNotification);
      ok &= Expect(observer.Consume(), "Start must observe the NSWorkspace notification center");
    }
    Post(NSWorkspace.sharedWorkspace.notificationCenter, NSWorkspaceScreensDidWakeNotification);
  }

  // Ứng dụng phải bật observer và vẽ lại các cửa sổ sau mỗi lần thức dậy.
  const auto app = ReadSource("apps/desktop/src/gui/application/gui_application.cpp");
  ok &= Expect(!app.empty(), "gui_application.cpp must be readable from the test directory");
  ok &= Expect(app.find("ui_->display_wake.Start();") != std::string::npos,
               "the GUI must start the display wake observer");
  const auto tick = app.find("void GuiApplication::Tick() {");
  const auto consume =
      app.find("if (ui_ && ui_->display_wake.Consume()) RedrawAfterDisplayWake();");
  ok &= Expect(tick != std::string::npos && consume != std::string::npos && consume > tick &&
                   consume < app.find("\n}\n", tick),
               "Tick must redraw the windows after a display wake");

  // Cửa sổ xem phải vẽ lại khung hình đã lưu trên bề mặt video native, vì máy từ xa
  // đang đứng yên có thể không gửi khung hình mới nào.
  const auto redraw = app.find("void GuiApplication::RedrawAfterDisplayWake() {");
  const auto invalidate = app.find("view.presenter.InvalidateSurface();", redraw);
  ok &= Expect(redraw != std::string::npos && invalidate != std::string::npos &&
                   invalidate < app.find("\n}\n", redraw),
               "a display wake must redraw the cached frame of every viewer window");
  const auto presenter = ReadSource("apps/desktop/src/gui/rendering/slint_video_presenter.cpp");
  const auto forward = presenter.find("void SlintVideoPresenter::InvalidateSurface() {");
  ok &= Expect(forward != std::string::npos &&
                   presenter.find("metal_renderer->InvalidateSurface();", forward) <
                       presenter.find("\n}\n", forward),
               "the presenter must invalidate the native Metal video surface");

  // Patch Slint phải được đăng ký cho macOS cùng một config riêng trong cache.
  const auto recipe = ReadSource("deps/thirdparty/slint/xmake.lua");
  const auto macos = recipe.find("elseif is_plat(\"macosx\") then");
  const auto patch = recipe.find("patches/1.17.1-macos-metal-occluded-drawable.patch");
  ok &= Expect(macos != std::string::npos && patch != std::string::npos && patch > macos &&
                   patch < recipe.find("\n    end\n", macos),
               "the Slint recipe must apply the Metal occlusion patch on macOS");
  ok &= Expect(recipe.find("add_configs(\"macos_metal_occluded\"") != std::string::npos,
               "the Slint recipe must keep the patched runtime in its own cache");

  if (!ok) return 1;
  std::cout << "display_wake_observer_test passed\n";
  return 0;
}
