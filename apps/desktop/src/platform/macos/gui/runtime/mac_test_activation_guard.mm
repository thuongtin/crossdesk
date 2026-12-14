#include "mac_test_activation_guard.h"

#import <AppKit/AppKit.h>
#include <objc/runtime.h>

namespace crossdesk {
namespace {

using SetPolicyImp = BOOL (*)(id, SEL, NSApplicationActivationPolicy);
using OrderFrontImp = void (*)(id, SEL, id);
SetPolicyImp original_set_policy = nullptr;
OrderFrontImp original_make_key_and_order_front = nullptr;

void IgnoreActivateFlag(id, SEL, BOOL) {}
void IgnoreActivate(id, SEL) {}

BOOL ForceAccessoryPolicy(id self, SEL selector, NSApplicationActivationPolicy) {
  return original_set_policy(self, selector, NSApplicationActivationPolicyAccessory);
}

// App chưa bao giờ được kích hoạt nên -makeKeyAndOrderFront: chỉ đặt cửa sổ lên
// đầu nhóm cửa sổ của chính app, vẫn nằm sau app người dùng đang dùng. Slint giữ
// cửa sổ ở alpha 0 tới khung hình đầu tiên và không vẽ khi cửa sổ bị che hoàn toàn,
// nên cửa sổ sẽ vô hình mãi. -orderFrontRegardless đưa cửa sổ lên trên mà không đổi
// app đang hoạt động hay nơi nhận bàn phím.
void MakeKeyAndOrderFrontRegardless(id self, SEL selector, id sender) {
  original_make_key_and_order_front(self, selector, sender);
  [static_cast<NSWindow*>(self) orderFrontRegardless];
}

// Thay phần cài đặt trên chính lớp gốc. Lớp con của SDL hay winit không ghi đè
// các selector này nên cũng đi qua phần thay thế.
IMP Replace(Class cls, SEL selector, IMP replacement) {
  Method method = class_getInstanceMethod(cls, selector);
  return method ? method_setImplementation(method, replacement) : nullptr;
}

}  // namespace

void SuppressAppActivationForTestProfile() {
  static dispatch_once_t once;
  dispatch_once(&once, ^{
    Class app = [NSApplication class];
    Replace(app, @selector(activateIgnoringOtherApps:), reinterpret_cast<IMP>(IgnoreActivateFlag));
    // macOS 14 thêm -activate; trên bản cũ hơn selector không tồn tại nên bỏ qua.
    Replace(app, NSSelectorFromString(@"activate"), reinterpret_cast<IMP>(IgnoreActivate));
    original_set_policy = reinterpret_cast<SetPolicyImp>(
        Replace(app, @selector(setActivationPolicy:), reinterpret_cast<IMP>(ForceAccessoryPolicy)));
    original_make_key_and_order_front = reinterpret_cast<OrderFrontImp>(
        Replace([NSWindow class], @selector(makeKeyAndOrderFront:),
                reinterpret_cast<IMP>(MakeKeyAndOrderFrontRegardless)));
  });
}

}  // namespace crossdesk
