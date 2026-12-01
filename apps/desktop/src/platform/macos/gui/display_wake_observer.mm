#include "display_wake_observer.h"

#import <AppKit/AppKit.h>

#include <utility>

#if !__has_feature(objc_arc)
#error "display_wake_observer.mm must be compiled with -fobjc-arc"
#endif

namespace {

// macOS phát thông báo phân tán này khi người dùng mở khoá màn hình. SDK không
// có hằng công khai cho tên này.
NSString* const kScreenUnlockedNotification = @"com.apple.screenIsUnlocked";

}  // namespace

// Đích nhận thông báo theo kiểu selector. Kiểu block không cho chọn
// suspensionBehavior, mà center phân tán mặc định gom thông báo lại tới khi app
// được kích hoạt; lúc mở khoá màn hình CrossDesk thường không phải app đang active.
@interface CrossDeskDisplayWakeTarget : NSObject
- (instancetype)initWithFlag:(std::shared_ptr<std::atomic<bool>>)flag;
- (void)handleWake:(NSNotification*)notification;
@end

@implementation CrossDeskDisplayWakeTarget {
  std::shared_ptr<std::atomic<bool>> flag_;
}

- (instancetype)initWithFlag:(std::shared_ptr<std::atomic<bool>>)flag {
  if ((self = [super init])) flag_ = std::move(flag);
  return self;
}

- (void)handleWake:(NSNotification*)notification {
  (void)notification;
  flag_->store(true);
}

@end

namespace crossdesk {

struct DisplayWakeObserver::Registration {
  CrossDeskDisplayWakeTarget* target = nil;
  NSNotificationCenter* workspace = nil;
  NSNotificationCenter* distributed = nil;

  // Center không giữ observer kiểu selector, nên phải gỡ trước khi target bị giải phóng.
  ~Registration() {
    [workspace removeObserver:target];
    [distributed removeObserver:target];
  }
};

DisplayWakeObserver::DisplayWakeObserver() = default;

DisplayWakeObserver::~DisplayWakeObserver() = default;

void DisplayWakeObserver::Start() {
  if (registration_) return;
  @autoreleasepool {
    StartWithCenters((__bridge void*)NSWorkspace.sharedWorkspace.notificationCenter,
                     (__bridge void*)NSDistributedNotificationCenter.defaultCenter);
  }
}

void DisplayWakeObserver::StartWithCenters(void* workspace_center,
                                           void* distributed_center) {
  if (registration_) return;
  @autoreleasepool {
    auto registration = std::make_unique<Registration>();
    registration->target = [[CrossDeskDisplayWakeTarget alloc] initWithFlag:pending_];
    registration->workspace = (__bridge NSNotificationCenter*)workspace_center;
    registration->distributed = (__bridge NSNotificationCenter*)distributed_center;

    const SEL handler = @selector(handleWake:);
    // Màn hình thức dậy, máy thức dậy, và phiên người dùng quay lại sau khi
    // chuyển người dùng nhanh.
    for (NSNotificationName name in @[
           NSWorkspaceScreensDidWakeNotification, NSWorkspaceDidWakeNotification,
           NSWorkspaceSessionDidBecomeActiveNotification
         ]) {
      [registration->workspace addObserver:registration->target
                                  selector:handler
                                      name:name
                                    object:nil];
    }
    if ([registration->distributed isKindOfClass:NSDistributedNotificationCenter.class]) {
      [(NSDistributedNotificationCenter*)registration->distributed
          addObserver:registration->target
             selector:handler
                 name:kScreenUnlockedNotification
               object:nil
   suspensionBehavior:NSNotificationSuspensionBehaviorDeliverImmediately];
    } else {
      [registration->distributed addObserver:registration->target
                                    selector:handler
                                        name:kScreenUnlockedNotification
                                      object:nil];
    }
    registration_ = std::move(registration);
  }
}

}  // namespace crossdesk
