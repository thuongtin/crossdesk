#ifndef _RICH_CLIPBOARD_SYNC_H_
#define _RICH_CLIPBOARD_SYNC_H_

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace crossdesk::rich_clipboard {

// Phần logic thuần của đồng bộ clipboard giàu định dạng, tách khỏi ClipboardController
// để rich_clipboard_property_test mô phỏng đúng mã thật.

// Dấu vân tay 64 bit kiểu FNV cho nội dung giàu (HTML và ảnh nguồn). Dùng để nhận ra một
// lần sao chép mới khi hệ điều hành không có số đếm clipboard (Linux), và để không gửi
// lại đúng nội dung máy này vừa nhận từ máy kia. Trộn từng khối 8 byte (thay vì từng byte)
// vì hàm chạy trên luồng giao diện với ảnh DIB tới hàng chục MB.
inline uint64_t Digest(std::string_view html, std::string_view image, uint32_t image_kind) {
  uint64_t hash = 0xcbf29ce484222325ull;
  const auto mix_number = [&hash](uint64_t value) {
    hash ^= value;
    hash *= 0x100000001b3ull;
    hash ^= hash >> 29;
  };
  const auto mix = [&mix_number](std::string_view bytes) {
    const auto* data = reinterpret_cast<const unsigned char*>(bytes.data());
    size_t i = 0;
    for (; i + 8 <= bytes.size(); i += 8) {
      uint64_t word = 0;
      for (int j = 0; j < 8; ++j) word |= uint64_t(data[i + j]) << (8 * j);
      mix_number(word);
    }
    uint64_t tail = 0;
    for (int j = 0; i < bytes.size(); ++i, ++j) tail |= uint64_t(data[i]) << (8 * j);
    mix_number(tail);
  };
  // Trộn cả độ dài để ("ab", "c") khác ("a", "bc").
  mix_number(html.size());
  mix(html);
  // Không có ảnh thì loại ảnh vô nghĩa: ApplyRichWrite ghi nhớ kPng cho bundle chỉ có HTML,
  // còn lần đọc lại trả kNone; tính loại ảnh ở đây làm hai bên lệch và gửi ngược lần ghi.
  mix_number(image.empty() ? 0 : image_kind);
  mix_number(image.size());
  mix(image);
  return html.empty() && image.empty() ? 0 : hash;
}

// Dấu thay đổi clipboard: số đếm của hệ điều hành (macOS changeCount, Windows
// GetClipboardSequenceNumber); nơi không có số đếm (Linux) thì dùng revision của
// ClipboardController, vốn tăng ở mỗi lần sao chép cục bộ đã lấy mẫu và mỗi lần ghi.
inline uint64_t ChangeMarker(uint64_t os_change, uint64_t revision) {
  return os_change ? os_change : revision;
}

// Native Wayland has no OS counter. The SDL watch counts other applications' copies when SDL
// queues their events, but skips this process's own writes (Copy Password, remote writes) and
// misses copies found only by polling, which ClipboardController counts apart (unwatched_changes_),
// so the marker carries both. A copy the watch counted is not counted again when it is sampled:
// a transfer whose first chunk arrived between that copy and its sample is the newer one. Each
// count stays far below 2^32 in one session, so two different states never pack to the same marker.
inline uint64_t WatchedChangeMarker(uint64_t watch_change, uint64_t unwatched_changes) {
  return watch_change << 32 | (unwatched_changes & 0xffffffffu);
}

// Có đọc lại HTML và ảnh ở lần lấy mẫu này không. Nơi có số đếm (change khác 0) thì đọc
// mỗi lần số đếm đổi. Linux không có số đếm: chỉ đọc khi có dấu hiệu một lần sao chép mới
// (lấy mẫu đầu, ứng dụng khác báo đổi clipboard, hoặc text đổi); nếu đọc lại mọi lần thì
// lần ghi từ xa vừa xong bị coi là bản mới và gửi ngược về máy kia.
inline bool ShouldSampleRich(uint64_t change, bool baseline, bool external_change,
                             bool text_changed) {
  return change || baseline || external_change || text_changed;
}

// Text và nội dung giàu được đọc ở hai lần mở clipboard khác nhau; chỉ ghép thành một bundle
// khi không có lần sao chép nào xen giữa, nếu không máy kia nhận text của lần này cùng HTML
// hay ảnh của lần sau. Nơi có số đếm (change_before khác 0) thì số đếm không đổi là đủ. Linux
// không có số đếm nên so text đọc lại sau phần giàu; text_after là nullopt khi chưa đọc được.
inline bool SameCopy(uint64_t change_before, uint64_t change_after, std::string_view text_before,
                     const std::optional<std::string>& text_after) {
  if (change_before) return change_before == change_after;
  return text_after && *text_after == text_before;
}

// Bundle từ xa mất nhiều giây để tới. Khi ráp xong, chỉ ghi nếu từ lúc bắt đầu nhận
// máy này không có lần sao chép nào mới hơn. Dấu hiện tại khác dấu lúc bắt đầu nghĩa là
// clipboard đã đổi; nếu thay đổi đó chính là lần ghi từ xa gần nhất của máy này thì vẫn
// ghi được (bundle sau của cùng máy gửi mới hơn), còn lại là người dùng vừa sao chép.
inline bool LocalCopyIsNewer(uint64_t start_marker, uint64_t current_marker,
                             uint64_t last_remote_marker) {
  return current_marker != start_marker && current_marker != last_remote_marker;
}

}  // namespace crossdesk::rich_clipboard

#endif
