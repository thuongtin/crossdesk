#include "rich_clipboard.h"

#include <windows.h>

#include <cstring>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "rich_clipboard_formats.h"
#include "rich_clipboard_image.h"

namespace crossdesk::rich_clipboard {
namespace {

// Cửa sổ sở hữu riêng cho lần ghi nhiều định dạng; clipboard.cpp giữ cửa sổ của nó.
HWND OwnerWindow() {
  static HWND owner = CreateWindowExW(0, L"STATIC", L"CrossDesk rich clipboard", 0, 0, 0, 0, 0,
                                      HWND_MESSAGE, nullptr, GetModuleHandleW(nullptr), nullptr);
  return owner;
}

UINT HtmlFormat() {
  static const UINT format = RegisterClipboardFormatW(L"HTML Format");
  return format;
}

UINT PngFormat() {
  static const UINT format = RegisterClipboardFormatW(L"PNG");
  return format;
}

struct CloseOnExit {
  bool open = true;
  void Close() {
    if (open) CloseClipboard();
    open = false;
  }
  ~CloseOnExit() { Close(); }
};

std::string ReadGlobal(UINT format, size_t limit, size_t* dropped) {
  if (!format || !IsClipboardFormatAvailable(format)) return {};
  HANDLE handle = GetClipboardData(format);
  if (!handle) return {};
  const size_t size = GlobalSize(handle);
  if (size > limit) {
    if (dropped) *dropped = size;
    return {};
  }
  const void* data = GlobalLock(handle);
  if (!data) return {};
  std::string bytes(static_cast<const char*>(data), size);
  GlobalUnlock(handle);
  return bytes;
}

// Vùng nhớ chưa giao cho clipboard thì tự giải phóng; SetClipboardData thành công thì
// hệ thống sở hữu nó nên phải release().
struct GlobalFreeDeleter {
  void operator()(void* memory) const { GlobalFree(memory); }
};
using GlobalMemory = std::unique_ptr<void, GlobalFreeDeleter>;

struct Block {
  UINT format = 0;
  GlobalMemory memory;
};

bool AddBlock(std::vector<Block>& blocks, UINT format, std::string_view bytes,
              size_t trailing_zeros) {
  if (!format) return false;
  GlobalMemory memory(GlobalAlloc(GMEM_MOVEABLE, bytes.size() + trailing_zeros));
  if (!memory) return false;
  auto* output = static_cast<char*>(GlobalLock(memory.get()));
  if (!output) return false;
  if (!bytes.empty()) std::memcpy(output, bytes.data(), bytes.size());
  std::memset(output + bytes.size(), 0, trailing_zeros);
  GlobalUnlock(memory.get());
  blocks.push_back({format, std::move(memory)});
  return true;
}

std::wstring Utf16(const std::string& text) {
  const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
                                       int(text.size()), nullptr, 0);
  if (size <= 0) return {};
  std::wstring wide(size_t(size), L'\0');
  MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), int(text.size()), wide.data(),
                      size);
  return wide;
}

}  // namespace

std::optional<LocalContent> ReadLocal() {
  if (!OpenClipboard(nullptr)) return std::nullopt;
  CloseOnExit close;
  LocalContent content;
  const auto html = ReadGlobal(HtmlFormat(), kMaxSourceHtmlBytes, nullptr);
  // Chỉ gửi vùng chọn (kèm head và thẻ tổ tiên), không gửi phần tài liệu ngoài vùng chọn.
  if (!html.empty()) content.html = NormalizeHtml(SelectionHtml(DecodeCfHtml(html)));
  content.image = ReadGlobal(PngFormat(), kMaxSourceImageBytes, &content.dropped_image_bytes);
  if (!content.image.empty()) {
    content.image_kind = ImageKind::kPng;
    return content;
  }
  for (const UINT format : {UINT(CF_DIBV5), UINT(CF_DIB)}) {
    if (content.dropped_image_bytes) break;
    content.image = ReadGlobal(format, kMaxSourceImageBytes, &content.dropped_image_bytes);
    if (!content.image.empty()) {
      content.image_kind = ImageKind::kDib;
      break;
    }
  }
  return content;
}

std::string ToPng(const std::string& image, ImageKind kind) { return PortableToPng(image, kind); }

PreparedWrite PrepareWrite(Bundle bundle) {
  PreparedWrite write{std::move(bundle), {}};
  // Paint và nhiều ứng dụng cũ chỉ đọc bitmap; dựng sẵn ở worker để không chặn UI.
  if (!write.bundle.png.empty()) write.native_image = PngToDibV5(write.bundle.png);
  return write;
}

WriteResult Write(const PreparedWrite& write, std::optional<uint64_t> expected_change,
                  uint64_t* sequence) {
  const HWND owner = OwnerWindow();
  if (!owner) return WriteResult::kFailed;
  // Dựng mọi khối trước khi mở clipboard: thiếu bộ nhớ thì clipboard của người dùng còn
  // nguyên, thay vì bị EmptyClipboard xoá rồi mới biết không ghi được.
  const auto& bundle = write.bundle;
  std::vector<Block> blocks;
  bool ok = true;
  if (!bundle.text.empty()) {
    const auto wide = Utf16(bundle.text);
    ok = !wide.empty() &&
         AddBlock(blocks, CF_UNICODETEXT,
                  std::string_view(reinterpret_cast<const char*>(wide.data()),
                                   wide.size() * sizeof(wchar_t)),
                  sizeof(wchar_t));
  }
  if (ok && !bundle.html.empty()) {
    const auto cf_html = EncodeCfHtml(bundle.html);
    ok = !cf_html.empty() && AddBlock(blocks, HtmlFormat(), cf_html, 1);
  }
  if (ok && !bundle.png.empty()) {
    ok = AddBlock(blocks, PngFormat(), bundle.png, 0);
    if (ok && !write.native_image.empty()) ok = AddBlock(blocks, CF_DIBV5, write.native_image, 0);
  }
  if (!ok || blocks.empty()) return WriteResult::kFailed;
  if (!OpenClipboard(owner)) return WriteResult::kBusy;
  CloseOnExit close;
  if (expected_change && *expected_change != GetClipboardSequenceNumber())
    return WriteResult::kSuperseded;
  if (!EmptyClipboard()) return WriteResult::kFailed;
  for (auto& block : blocks) {
    if (!SetClipboardData(block.format, block.memory.get())) {
      // Không để lại clipboard ghi dở (chỉ có một phần định dạng).
      EmptyClipboard();
      return WriteResult::kFailed;
    }
    // Từ đây hệ thống sở hữu vùng nhớ.
    static_cast<void>(block.memory.release());
  }
  if (sequence) {
    const auto before_close = GetClipboardSequenceNumber();
    close.Close();
    // Windows tổng hợp thêm định dạng khi đóng clipboard nên số đếm tăng; nếu
    // tiến trình khác đã chiếm clipboard thì giữ số đếm trước khi đóng.
    const auto after_close = GetClipboardSequenceNumber();
    *sequence = GetClipboardOwner() == owner ? after_close : before_close;
  }
  return WriteResult::kWritten;
}

}  // namespace crossdesk::rich_clipboard
