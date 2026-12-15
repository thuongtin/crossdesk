// Display creation adapted from Snug 2.8.0 (MIT), VirtualDisplayService.swift.
// The private CoreGraphics declarations originate from FreeDisplay via Snug.
// See apps/desktop/resources/macos/Snug-LICENSE.txt.
#import <AppKit/AppKit.h>

#include "headless_display.h"
#include "display_info.h"
#include "display_resolution_mac.h"
#include "display_topology_mac.h"
#include "rd_log.h"

<<<<<<< db5712e7
#include <atomic>
#include <thread>
=======
#include <algorithm>
>>>>>>> upstream-v1.7.11-2-20261215
#include <vector>

// Look up the classes at runtime so a macOS change cannot prevent app launch.
@interface CDVirtualDisplayDescriptor : NSObject
@property(copy) NSString* name;
@property CGSize sizeInMillimeters;
@property uint32_t maxPixelsWide, maxPixelsHigh, vendorID, productID, serialNum;
@end

@interface CDVirtualDisplayMode : NSObject
- (instancetype)initWithWidth:(NSUInteger)width height:(NSUInteger)height
                  refreshRate:(double)rate;
@end

@interface CDVirtualDisplaySettings : NSObject
@property BOOL hiDPI;
@property(copy) NSArray* modes;
@end

@interface CDVirtualDisplay : NSObject
- (instancetype)initWithDescriptor:(CDVirtualDisplayDescriptor*)descriptor;
- (BOOL)applySettings:(CDVirtualDisplaySettings*)settings;
@property(readonly) CGDirectDisplayID displayID;
@end

namespace crossdesk {
namespace {

constexpr uint32_t kVendor = 0x4352;
constexpr uint32_t kProduct = 1;
<<<<<<< db5712e7

// Màn hình headless đang sống. MacHeadlessDisplay sở hữu nó và chỉ luồng UI dùng con trỏ; luồng khác chỉ hỏi
// id, và id chỉ có mặt khi màn hình còn dựng được kích thước bất kỳ.
CFTypeRef live_display = nullptr;
virtual_display::State live_state;
std::atomic<CGDirectDisplayID> exact_display{kCGNullDirectDisplay};

// Áp danh sách chế độ lên màn hình, dùng cả lúc tạo lẫn lúc đổi. Chế độ đầu tiên là chế độ ưa dùng.
bool OfferModes(CDVirtualDisplay* screen, const virtual_display::ModeList& list) {
  Class mode_class = NSClassFromString(@"CGVirtualDisplayMode");
  Class settings_class = NSClassFromString(@"CGVirtualDisplaySettings");
  if (!screen || !mode_class || !settings_class) return false;
  CDVirtualDisplaySettings* settings = [[settings_class alloc] init];
  settings.hiDPI = list.hidpi;
  NSMutableArray* modes = [NSMutableArray array];
  NSMutableArray* standardModes = [NSMutableArray array];
  for (const auto& size : list.sizes) {
    for (int refresh : {60, 120, 144}) {
      CDVirtualDisplayMode* mode = [(CDVirtualDisplayMode*)[mode_class alloc]
          initWithWidth:size.width height:size.height refreshRate:refresh];
      if (mode) {
        [modes addObject:mode];
        if (refresh == 60) [standardModes addObject:mode];
      }
    }
  }
  settings.modes = modes;
  if ([screen applySettings:settings]) return true;
  settings.modes = standardModes;
  return [screen applySettings:settings];
}

// Phần hệ điều hành của virtual_display::Show.
struct LiveDisplay {
  CDVirtualDisplay* screen;

  std::optional<virtual_display::Mode> Current() const {
    MacResolutionModes modes(screen.displayID);
    const auto size = MacDisplayResolution(modes.current);
    const auto pixels = MacDisplayPixelSize(modes.current);
    if (!ValidDisplayResolution(size) || !pixels) return std::nullopt;
    return virtual_display::Mode{size, *pixels};
  }
  bool Select(const virtual_display::Mode& mode) const {
    return SelectMacResolution(screen.displayID, mode.size, mode.pixels);
  }
  bool Offer(const virtual_display::ModeList& list) const {
    @try {
      return OfferModes(screen, list);
    } @catch (NSException* exception) {
      LOG_WARN("macOS virtual display rejected a mode list: {}", exception.name.UTF8String);
      return false;
    }
  }
  void Wait() const { std::this_thread::sleep_for(std::chrono::milliseconds(50)); }
  std::chrono::milliseconds Now() const {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch());
  }
};
=======
constexpr uint32_t kHeadlessSerial = 1;
constexpr uint32_t kPrivacySerial = 2;
constexpr uint32_t kMaxDisplayWidth = 3840;
>>>>>>> upstream-v1.7.11-2-20261215

bool MatchesDisplay(CGDirectDisplayID id, uint32_t serial) {
  return CGDisplayVendorNumber(id) == kVendor && CGDisplayModelNumber(id) == kProduct &&
         CGDisplaySerialNumber(id) == serial;
}

CDVirtualDisplay* CreateDisplay(unsigned serial) {
  Class descriptor_class = NSClassFromString(@"CGVirtualDisplayDescriptor");
  Class display_class = NSClassFromString(@"CGVirtualDisplay");
  if (!descriptor_class || !display_class || !NSClassFromString(@"CGVirtualDisplayMode") ||
      !NSClassFromString(@"CGVirtualDisplaySettings"))
    return nil;

  @try {
    CDVirtualDisplayDescriptor* descriptor = [[descriptor_class alloc] init];
    descriptor.name = @(kCrossDeskVirtualDisplayName);
    descriptor.maxPixelsWide = virtual_display::kLimit.width;
    descriptor.maxPixelsHigh = virtual_display::kLimit.height;
    descriptor.sizeInMillimeters = CGSizeMake(509, 286);
    // Stable identity, distinct from standalone Snug screens.
    descriptor.vendorID = kVendor;
    descriptor.productID = kProduct;
    descriptor.serialNum = serial;

    CDVirtualDisplay* screen = [(CDVirtualDisplay*)[display_class alloc]
        initWithDescriptor:descriptor];
    return OfferModes(screen, virtual_display::DefaultModes()) ? screen : nil;
  } @catch (NSException* exception) {
    LOG_WARN("macOS virtual display API failed: {}", exception.name.UTF8String);
    return nil;
  }
}

// A monitorless Mac can report a 1080p synthetic output instead of an empty
// list. Leave all other outputs (including sleeping panels and Snug) alone.
bool IsSystemPlaceholder(CGDirectDisplayID id) {
  return !CGDisplayIsBuiltin(id) && CGDisplayVendorNumber(id) == 0x756e6b6e &&
         CGDisplayModelNumber(id) == 0x76697274;  // 'unkn' / 'virt'
}

}  // namespace

CFTypeRef CreateMacPrivacyVirtualDisplay(CGDirectDisplayID& id) {
  auto* screen = CreateDisplay(kPrivacySerial);
  if (!screen) return nullptr;
  id = screen.displayID;
  return CFBridgingRetain(screen);
}

MacHeadlessDisplay::~MacHeadlessDisplay() { Release(); }

const char* MacHeadlessDisplay::NameFor(CGDirectDisplayID id) {
  return MatchesDisplay(id, kHeadlessSerial) ? kCrossDeskVirtualDisplayName : nullptr;
}

bool MacHeadlessDisplay::IsPrivacyDisplay(CGDirectDisplayID id) {
  return MatchesDisplay(id, kPrivacySerial);
}

std::optional<DisplayResolution> MacHeadlessDisplay::CustomLimit(CGDirectDisplayID id) {
  if (id == kCGNullDirectDisplay || id != exact_display.load()) return std::nullopt;
  return virtual_display::kLimit;
}

bool MacHeadlessDisplay::Owns(CGDirectDisplayID id) {
  return live_display && id != kCGNullDirectDisplay && ((__bridge CDVirtualDisplay*)live_display).displayID == id;
}

bool MacHeadlessDisplay::Show(CGDirectDisplayID id, const virtual_display::Mode& mode) {
  if (!Owns(id) || !live_state.exact) return false;
  @autoreleasepool {
    LiveDisplay backend{(__bridge CDVirtualDisplay*)live_display};
    if (virtual_display::Show(backend, mode, live_state)) {
      LOG_INFO("Headless virtual display shows {}x{} ({}x{} pixels)", mode.size.width, mode.size.height,
               mode.pixels.width, mode.pixels.height);
      return true;
    }
  }
  exact_display = kCGNullDirectDisplay;
  LOG_WARN("Headless virtual display could not show {}x{} ({}x{} pixels); only listed modes are offered now",
           mode.size.width, mode.size.height, mode.pixels.width, mode.pixels.height);
  return false;
}

bool MacHeadlessDisplay::Restore(CGDirectDisplayID id, const virtual_display::Mode& original) {
  if (!Owns(id)) return false;
  @autoreleasepool {
    LiveDisplay backend{(__bridge CDVirtualDisplay*)live_display};
    return virtual_display::Restore(backend, original, live_state);
  }
}

void MacHeadlessDisplay::Release() {
  if (display_) {
    live_display = nullptr;
    exact_display = kCGNullDirectDisplay;
    // Snug waits at least 2.5 s before retiring a newly created screen. A
    // rapid settings toggle must not tear it down mid-registration in WindowServer.
    CFTypeRef retiring = display_;
    display_ = nullptr;
    LOG_INFO("Retiring macOS headless virtual display: id={}", display_id_);
    display_id_ = kCGNullDirectDisplay;
    const auto delay = std::chrono::duration_cast<std::chrono::nanoseconds>(
        release_after_ - std::chrono::steady_clock::now());
    if (delay.count() > 0) {
      dispatch_after(dispatch_time(DISPATCH_TIME_NOW, delay.count()),
                     dispatch_get_main_queue(), ^{ CFRelease(retiring); });
    } else {
      CFRelease(retiring);
    }
  }
  next_check_ = {};
}

void MacHeadlessDisplay::Update(bool enabled, bool capturing, int frame_rate) {
  if (!enabled && !capturing) {
    Release();
    return;
  }
  if (!enabled && !display_) return;
  const auto now = std::chrono::steady_clock::now();
  if (now < next_check_) return;
  next_check_ = now + std::chrono::seconds(2);

  std::vector<CGDirectDisplayID> ids;
  if (!GetMacOnlineDisplays(ids)) return;
  // The privacy guard temporarily disables the original outputs and restores
  // them before releasing its own screen. Leave that transition alone.
  if (std::any_of(ids.begin(), ids.end(), IsPrivacyDisplay)) return;
  // An exclusive display can evict our screen during a live session. AppKit
  // may have announced the switch before the new output became available.
  if (display_ && (std::find(ids.begin(), ids.end(), display_id_) == ids.end() ||
                   !NameFor(display_id_))) {
    const auto retired = display_id_;
    Release();
    next_check_ = now + std::chrono::seconds(2);
    [NSNotificationCenter.defaultCenter postNotificationName:@"CrossDeskHeadlessDisplayLost"
                                                      object:nil
                                                    userInfo:@{@"retiredDisplayID": @(retired)}];
    return;  // Let the new layout settle before considering another screen.
  }
  if (!enabled) return;
  for (const auto id : ids) {
    if (id == display_id_ || IsSystemPlaceholder(id)) continue;
    // Keep a still-online negotiated display until the last viewer leaves.
    if (display_ && !capturing) Release();
    return;
  }
  if (display_) {
    if (CGDisplayIsActive(display_id_) != 1) return;
    const int refresh = std::max(60, frame_rate);
    CGDisplayModeRef current = CGDisplayCopyDisplayMode(display_id_);
    if (current) {
      const bool needs_change = std::abs(CGDisplayModeGetRefreshRate(current) - refresh) >= 0.5;
      CGDisplayModeRelease(current);
      if (!needs_change) return;
      MacResolutionModes modes(display_id_);
      if (const auto mode = modes.AtRefreshRate(refresh))
        CGDisplaySetDisplayMode(display_id_, mode, nullptr);
    }
    return;
  }
  @autoreleasepool {
    CDVirtualDisplay* screen = CreateDisplay(kHeadlessSerial);
    if (screen) {
      display_ = CFBridgingRetain(screen);
<<<<<<< db5712e7
      live_display = display_;
      live_state = {};
      exact_display = screen.displayID;
=======
      display_id_ = screen.displayID;
>>>>>>> upstream-v1.7.11-2-20261215
      release_after_ = std::chrono::steady_clock::now() + std::chrono::milliseconds(2500);
      LOG_INFO("Created macOS headless virtual display: id={}", display_id_);
    } else {
      LOG_WARN("Could not create macOS headless virtual display; keeping system output");
    }
  }
  // Allow WindowServer to publish the new screen; rate-limit failed attempts.
  next_check_ = now + std::chrono::seconds(8);
}

}  // namespace crossdesk
