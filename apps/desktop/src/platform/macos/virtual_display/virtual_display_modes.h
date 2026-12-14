#ifndef CROSSDESK_PLATFORM_MACOS_VIRTUAL_DISPLAY_VIRTUAL_DISPLAY_MODES_H_
#define CROSSDESK_PLATFORM_MACOS_VIRTUAL_DISPLAY_VIRTUAL_DISPLAY_MODES_H_

#include <display_resolution.h>

#include <optional>
#include <vector>

// Chọn chế độ cho màn hình ảo do chính CrossDesk tạo. Tách khỏi CoreGraphics để kiểm được bằng màn hình giả:
// không máy nào trong đội được phép dựng màn hình ảo thật để thử.
namespace crossdesk::virtual_display {

// Kích thước desktop và số pixel của nó; pixels gấp đôi size là HiDPI.
struct Mode {
  DisplayResolution size;
  DisplayResolution pixels;
  bool operator==(const Mode& other) const { return size == other.size && pixels == other.pixels; }
};

// Mức lớn nhất của màn hình ảo, tính bằng pixel.
inline constexpr DisplayResolution kLimit{3840, 2160};

// Danh sách đưa cho hệ điều hành, theo điểm; chế độ đầu là chế độ ưa dùng. Bề cao 16:9 tính từ bề rộng.
struct ModeList {
  std::vector<DisplayResolution> sizes;
  bool hidpi = false;
};

inline ModeList DefaultModes() {
  ModeList list;
  for (const int width : {1920, kLimit.width, 2560, 1600, 1280}) list.sizes.push_back({width, width * 9 / 16});
  return list;
}

// Danh sách mặc định, có thêm wanted ở đầu. Với HiDPI, hệ điều hành lấy chế độ 2x từ kích thước điểm hay từ số
// pixel thì đều tìm thấy.
inline ModeList ModesFor(const Mode& wanted) {
  ModeList list;
  list.hidpi = !(wanted.pixels == wanted.size);
  list.sizes.push_back(wanted.size);
  if (list.hidpi) list.sizes.push_back(wanted.pixels);
  for (const auto& size : DefaultModes().sizes)
    if (!(size == list.sizes.front()) && !(size == list.sizes.back())) list.sizes.push_back(size);
  return list;
}

// Backend:
//   std::optional<Mode> Current();    chế độ đang dùng
//   bool Select(const Mode&);         chọn trong danh sách hiện có; true khi màn hình đã ở đúng chế độ đó
//   bool Offer(const ModeList&);      thay danh sách; màn hình có thể nhảy sang chế độ khác, hoặc cập nhật chậm
//   void Wait();                      chờ một nhịp ngắn
template <typename Backend>
bool Switch(Backend& backend, const Mode& mode) {
  // Chế độ có sẵn thì chọn thẳng, không dựng lại danh sách: đường trả về chế độ gốc không phụ thuộc vào đó.
  if (backend.Select(mode)) return true;
  if (!backend.Offer(ModesFor(mode))) return false;
  constexpr int kRounds = 20;
  for (int round = 0; round < kRounds; ++round) {
    if (backend.Select(mode)) return true;
    backend.Wait();
  }
  return false;
}

// Đổi sang mode; không được thì về lại chế độ trước đó và trả về false. Người gọi khi đó phải thôi quảng bá kích
// thước bất kỳ, để viewer chọn lại trong danh sách.
template <typename Backend>
bool Show(Backend& backend, const Mode& mode) {
  const auto before = backend.Current();
  if (Switch(backend, mode)) return true;
  if (before) Switch(backend, *before);
  return false;
}

}  // namespace crossdesk::virtual_display

#endif
