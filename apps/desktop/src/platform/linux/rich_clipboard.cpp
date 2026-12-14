#include "rich_clipboard.h"

#include <SDL3/SDL_clipboard.h>
#include <SDL3/SDL_stdinc.h>

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "rich_clipboard_formats.h"
#include "rich_clipboard_image.h"

namespace crossdesk::rich_clipboard {
namespace {

// Đọc một kiểu MIME qua SDL (X11 và Wayland đều đi đường này như text hiện nay).
std::string ReadMime(const char* type, size_t limit, size_t* dropped) {
  if (!SDL_HasClipboardData(type)) return {};
  size_t size = 0;
  void* data = SDL_GetClipboardData(type, &size);
  std::string bytes;
  if (data && size <= limit) bytes.assign(static_cast<const char*>(data), size);
  else if (data && dropped) *dropped = size;
  SDL_free(data);
  return bytes;
}

struct Payload {
  std::string text, html, png;
};

// Kiểu MIME của text giống SDL_SetClipboardText, để ứng dụng X11 cũ vẫn dán được.
constexpr const char* kTextTypes[] = {"text/plain;charset=utf-8", "UTF8_STRING", "text/plain",
                                      "TEXT", "STRING"};

}  // namespace

std::optional<LocalContent> ReadLocal() {
  LocalContent content;
  content.html = NormalizeHtml(ReadMime("text/html", kMaxSourceHtmlBytes, nullptr));
  content.image = ReadMime("image/png", kMaxSourceImageBytes, &content.dropped_image_bytes);
  if (!content.image.empty()) {
    content.image_kind = ImageKind::kPng;
  } else if (!content.dropped_image_bytes) {
    content.image = ReadMime("image/bmp", kMaxSourceImageBytes, &content.dropped_image_bytes);
    if (!content.image.empty()) content.image_kind = ImageKind::kBmp;
  }
  return content;
}

std::string ToPng(const std::string& image, ImageKind kind) { return PortableToPng(image, kind); }

PreparedWrite PrepareWrite(Bundle bundle) { return PreparedWrite{std::move(bundle), {}}; }

WriteResult Write(const PreparedWrite& write, std::optional<uint64_t>, uint64_t* sequence) {
  // SDL có thể giữ userdata cả khi báo lỗi; giữ quyền sở hữu ở đây như Clipboard::SetFiles.
  static std::unique_ptr<Payload> offered;
  auto payload = std::make_unique<Payload>(
      Payload{write.bundle.text, write.bundle.html, write.bundle.png});
  std::vector<const char*> types;
  if (!payload->text.empty()) types.insert(types.end(), std::begin(kTextTypes), std::end(kTextTypes));
  if (!payload->html.empty()) types.push_back("text/html");
  if (!payload->png.empty()) types.push_back("image/png");
  if (types.empty()) return WriteResult::kFailed;
  const bool ok = SDL_SetClipboardData(
      [](void* user, const char* type, size_t* size) -> const void* {
        if (!type || !size) return nullptr;
        const auto* payload = static_cast<const Payload*>(user);
        const std::string_view mime(type);
        const std::string* value = mime == "text/html"   ? &payload->html
                                   : mime == "image/png" ? &payload->png
                                                         : &payload->text;
        *size = value->size();
        return value->data();
      },
      nullptr, payload.get(), types.data(), types.size());
  if (!ok) {
    SDL_ClearClipboardData();
    return WriteResult::kFailed;
  }
  offered = std::move(payload);
  if (sequence) *sequence = 0;
  return WriteResult::kWritten;
}

}  // namespace crossdesk::rich_clipboard
