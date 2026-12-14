#include "rich_clipboard.h"

#include <AppKit/AppKit.h>

#include <cstring>
#include <string>

#include "rich_clipboard_formats.h"
#include "rich_clipboard_image.h"

// Cung cấp TIFF khi ứng dụng khác thật sự dán: nhiều ứng dụng macOS cũ chỉ đọc TIFF,
// còn chuyển PNG sang TIFF ngay lúc ghi thì tốn thời gian của luồng giao diện.
@interface CrossDeskRichTiffProvider : NSObject <NSPasteboardItemDataProvider>
@property(nonatomic, strong) NSData* png;
@end

@implementation CrossDeskRichTiffProvider
- (void)pasteboard:(NSPasteboard*)pasteboard
                  item:(NSPasteboardItem*)item
    provideDataForType:(NSPasteboardType)type {
  if (![type isEqualToString:NSPasteboardTypeTIFF] || !self.png) return;
  NSBitmapImageRep* rep = [NSBitmapImageRep imageRepWithData:self.png];
  NSData* tiff = rep ? [rep TIFFRepresentation] : nil;
  if (tiff) [item setData:tiff forType:NSPasteboardTypeTIFF];
}

- (void)pasteboardFinishedWithDataProvider:(NSPasteboard*)pasteboard {
  self.png = nil;
}
@end

namespace crossdesk::rich_clipboard {
namespace {

// NSPasteboardItem không chắc giữ provider tới lúc dán; giữ bản mới nhất ở đây.
CrossDeskRichTiffProvider* g_tiff_provider = nil;

std::string HtmlFromPasteboard(NSPasteboard* pasteboard) {
  NSData* data = [pasteboard dataForType:NSPasteboardTypeHTML];
  if (!data || !data.length || data.length > kMaxSourceHtmlBytes) return {};
  auto html = NormalizeHtml(std::string_view(static_cast<const char*>(data.bytes), data.length));
  if (!html.empty()) return html;
  // Dữ liệu không phải UTF-8: để AppKit giải mã theo bảng mã nó nhận ra.
  NSString* string = [pasteboard stringForType:NSPasteboardTypeHTML];
  const char* utf8 = string.UTF8String;
  return utf8 ? NormalizeHtml(std::string_view(utf8, std::strlen(utf8))) : std::string{};
}

}  // namespace

std::optional<LocalContent> ReadLocal() {
  LocalContent content;
  @autoreleasepool {
    NSPasteboard* pasteboard = [NSPasteboard generalPasteboard];
    NSArray<NSPasteboardType>* types = pasteboard.types;
    if ([types containsObject:NSPasteboardTypeHTML]) content.html = HtmlFromPasteboard(pasteboard);
    NSPasteboardType image_type = nil;
    if ([types containsObject:NSPasteboardTypePNG]) {
      image_type = NSPasteboardTypePNG;
      content.image_kind = ImageKind::kPng;
    } else if ([types containsObject:NSPasteboardTypeTIFF]) {
      image_type = NSPasteboardTypeTIFF;
      content.image_kind = ImageKind::kTiff;
    }
    NSData* image = image_type ? [pasteboard dataForType:image_type] : nil;
    if (image.length > kMaxSourceImageBytes) {
      content.dropped_image_bytes = image.length;
    } else if (image.length) {
      content.image.assign(static_cast<const char*>(image.bytes), image.length);
    }
    if (content.image.empty()) content.image_kind = ImageKind::kNone;
  }
  return content;
}

std::string ToPng(const std::string& image, ImageKind kind) {
  if (kind != ImageKind::kTiff) return PortableToPng(image, kind);
  if (image.empty() || image.size() > kMaxSourceImageBytes) return {};
  @autoreleasepool {
    NSData* data = [NSData dataWithBytesNoCopy:const_cast<char*>(image.data())
                                        length:image.size()
                                  freeWhenDone:NO];
    NSBitmapImageRep* rep = [NSBitmapImageRep imageRepWithData:data];
    if (!rep || rep.pixelsWide <= 0 || rep.pixelsHigh <= 0 ||
        uint64_t(rep.pixelsWide) * uint64_t(rep.pixelsHigh) > kMaxImagePixels)
      return {};
    NSData* png = [rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
    if (!png) return {};
    std::string result(static_cast<const char*>(png.bytes), png.length);
    return ValidPng(result) ? result : std::string{};
  }
}

PreparedWrite PrepareWrite(Bundle bundle) { return PreparedWrite{std::move(bundle), {}}; }

WriteResult Write(const PreparedWrite& write, std::optional<uint64_t> expected_change,
                  uint64_t* sequence) {
  @autoreleasepool {
    const auto& bundle = write.bundle;
    NSPasteboardItem* item = [[NSPasteboardItem alloc] init];
    bool ok = true;
    if (!bundle.text.empty()) {
      NSString* text = [[NSString alloc] initWithBytes:bundle.text.data()
                                                length:bundle.text.size()
                                              encoding:NSUTF8StringEncoding];
      ok = text && [item setString:text forType:NSPasteboardTypeString];
    }
    if (ok && !bundle.html.empty()) {
      // Ghi byte UTF-8 kèm khai báo charset để ứng dụng đọc dữ liệu thô không đoán sai.
      const auto html = WithUtf8Meta(bundle.html);
      ok = [item setData:[NSData dataWithBytes:html.data() length:html.size()]
                 forType:NSPasteboardTypeHTML];
    }
    CrossDeskRichTiffProvider* provider = nil;
    if (ok && !bundle.png.empty()) {
      NSData* png = [NSData dataWithBytes:bundle.png.data() length:bundle.png.size()];
      provider = [[CrossDeskRichTiffProvider alloc] init];
      provider.png = png;
      ok = [item setData:png forType:NSPasteboardTypePNG] &&
           [item setDataProvider:provider forTypes:@[ NSPasteboardTypeTIFF ]];
    }
    if (!ok) return WriteResult::kFailed;
    NSPasteboard* pasteboard = [NSPasteboard generalPasteboard];
    if (expected_change && uint64_t(pasteboard.changeCount) != *expected_change)
      return WriteResult::kSuperseded;
    [pasteboard clearContents];
    if (![pasteboard writeObjects:@[ item ]]) return WriteResult::kFailed;
    if (provider) g_tiff_provider = provider;
    if (sequence) *sequence = uint64_t(pasteboard.changeCount);
    return WriteResult::kWritten;
  }
}

}  // namespace crossdesk::rich_clipboard
