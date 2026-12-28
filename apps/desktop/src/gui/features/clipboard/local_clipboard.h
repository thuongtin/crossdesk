#ifndef CROSSDESK_GUI_FEATURES_CLIPBOARD_LOCAL_CLIPBOARD_H_
#define CROSSDESK_GUI_FEATURES_CLIPBOARD_LOCAL_CLIPBOARD_H_

// Lối vào duy nhất của tầng GUI tới clipboard của hệ điều hành. App thật đi thẳng
// tới Clipboard, SDL và rich_clipboard như trước. Bản chạy với hồ sơ kiểm thử cô
// lập (CROSSDESK_TEST_PROFILE) dùng một clipboard nằm trong bộ nhớ tiến trình, nên
// smoke test và fuzzer không bao giờ đọc hay ghi clipboard thật của người dùng.
//
// Mọi hàm đều inline: nền tảng không gọi tới một hàm thì không sinh tham chiếu
// link tới phần cài đặt của nó (OHOS chỉ dùng nhánh SDL).

#include <SDL3/SDL_clipboard.h>
#include <SDL3/SDL_stdinc.h>

#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "clipboard.h"
#include "common/test_profile.h"
#include "rich_clipboard.h"

namespace crossdesk::local_clipboard {

inline bool InMemory() { return platform::TestProfileActive(); }

struct MemoryStore {
  std::mutex mutex;
  std::string text;
  // Khác 0 để luồng thăm dò coi như có số đếm thay đổi giống macOS và Windows.
  uint64_t change = 1;
};

inline MemoryStore& Memory() {
  static MemoryStore store;
  return store;
}

// Chỉ dành cho kiểm thử: giả một lần người dùng sao chép text trên máy này.
inline uint64_t Copy(const std::string& text) {
  auto& memory = Memory();
  std::lock_guard lock(memory.mutex);
  memory.text = text;
  return ++memory.change;
}

// Chỉ dành cho kiểm thử: đọc text hiện có mà không đổi số đếm.
inline std::string Peek() {
  auto& memory = Memory();
  std::lock_guard lock(memory.mutex);
  return memory.text;
}

inline uint64_t ChangeCount() {
  if (!InMemory()) return Clipboard::ChangeCount();
  auto& memory = Memory();
  std::lock_guard lock(memory.mutex);
  return memory.change;
}

inline bool HasText() {
  if (!InMemory()) return SDL_HasClipboardText();
  return !Peek().empty();
}

// Người gọi giải phóng bằng SDL_free, giống SDL_GetClipboardText.
inline char* GetText() {
  if (!InMemory()) return SDL_GetClipboardText();
  return SDL_strdup(Peek().c_str());
}

inline bool SetText(const char* text) {
  if (!InMemory()) return SDL_SetClipboardText(text);
  Copy(text ? text : "");
  return true;
}

#ifdef _WIN32
inline std::optional<std::string> TryGetText() {
  if (!InMemory()) return Clipboard::TryGetText();
  return Peek();
}

inline Clipboard::TextWriteResult TrySetText(const std::string& text,
                                             std::optional<uint64_t> expected_change,
                                             uint64_t* written_sequence = nullptr) {
  if (!InMemory()) return Clipboard::TrySetText(text, expected_change, written_sequence);
  auto& memory = Memory();
  std::lock_guard lock(memory.mutex);
  if (expected_change && *expected_change != memory.change)
    return Clipboard::TextWriteResult::Superseded;
  memory.text = text;
  ++memory.change;
  if (written_sequence) *written_sequence = memory.change;
  return Clipboard::TextWriteResult::Written;
}

// Clipboard trong bộ nhớ chỉ chứa text, nên danh sách tệp luôn rỗng.
inline std::optional<std::vector<std::string>> GetFiles(uint64_t* sequence = nullptr) {
  if (!InMemory()) return Clipboard::GetFiles(sequence);
  return std::vector<std::string>{};
}
#else
inline std::optional<std::vector<std::string>> GetFiles() {
  if (!InMemory()) return Clipboard::GetFiles();
  return std::vector<std::string>{};
}
#endif

// Clipboard trong bộ nhớ không chứa ảnh: trả ảnh rỗng, không chạm pasteboard thật.
inline std::optional<ClipboardImage> GetImage(uint64_t& sequence, const std::vector<std::string>& files) {
  if (!InMemory()) return Clipboard::GetImage(sequence, files);
  return ClipboardImage{};
}

inline bool SetFileOffer(std::shared_ptr<ClipboardFilePromise> offer,
                         Clipboard::FileOfferError* error = nullptr) {
  if (!InMemory()) return Clipboard::SetFileOffer(std::move(offer), error);
  if (error) *error = Clipboard::FileOfferError::UnavailableRuntime;
  return false;
}

inline bool OwnsFileOffer(const std::shared_ptr<ClipboardFilePromise>& offer) {
  return !InMemory() && Clipboard::OwnsFileOffer(offer);
}

#if defined(_WIN32) || defined(__APPLE__)
// Dán tệp theo yêu cầu của máy điều khiển: bản trong bộ nhớ không có cửa sổ đích nào và không bao giờ chạm
// tới clipboard thật.
inline Clipboard::FilePasteTarget CaptureFilePasteTarget() {
  if (!InMemory()) return Clipboard::CaptureFilePasteTarget();
  return {};
}

inline bool PublishCachedFiles(const std::shared_ptr<ClipboardFilePromise>& offer,
                               const std::vector<std::string>& paths) {
  return !InMemory() && Clipboard::PublishCachedFiles(offer, paths);
}
#endif

inline void ClearFileOffer() {
  if (!InMemory()) Clipboard::ClearFileOffer();
}

inline std::optional<rich_clipboard::LocalContent> ReadRich() {
  if (!InMemory()) return rich_clipboard::ReadLocal();
  return rich_clipboard::LocalContent{};
}

// Bản trong bộ nhớ chỉ giữ phần text của bundle.
inline rich_clipboard::WriteResult WriteRich(const rich_clipboard::PreparedWrite& write,
                                             std::optional<uint64_t> expected_change,
                                             uint64_t* sequence) {
  if (!InMemory()) return rich_clipboard::Write(write, expected_change, sequence);
  auto& memory = Memory();
  std::lock_guard lock(memory.mutex);
  if (expected_change && *expected_change != memory.change)
    return rich_clipboard::WriteResult::kSuperseded;
  memory.text = write.bundle.text;
  ++memory.change;
  if (sequence) *sequence = memory.change;
  return rich_clipboard::WriteResult::kWritten;
}

}  // namespace crossdesk::local_clipboard

#endif  // CROSSDESK_GUI_FEATURES_CLIPBOARD_LOCAL_CLIPBOARD_H_
