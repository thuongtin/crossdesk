#ifndef CROSSDESK_GUI_CLIPBOARD_SYNC_POLICY_H_
#define CROSSDESK_GUI_CLIPBOARD_SYNC_POLICY_H_

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string_view>

namespace crossdesk {

// Khi không còn phiên nào nhận được clipboard, bộ điều khiển ngừng lấy mẫu và
// lần lấy mẫu đầu tiên sau đó chỉ ghi lại clipboard làm mốc (baseline) mà không
// gửi, để một máy vừa kết nối không tự nhận nội dung cũ. Nhưng một bản sao chép
// làm trong khoảng không có người nhận (phiên đang nối lại, hoặc cửa sổ stream
// chưa từng giữ focus khi đã kết nối) cũng bị nuốt theo, nên máy được điều khiển
// dán ra clipboard của chính nó.
//
// Hàm này trả về true khi cửa sổ stream có quyền điều khiển vừa nhận focus, nội
// dung hiện tại chưa gửi tới ai (lần lấy mẫu đầu tiên đó, hoặc một mốc mà lần
// poll định kỳ đã ghi ngay khi phiên nối lại, trước khi người dùng bấm lại vào
// cửa sổ stream) và clipboard đã đổi kể từ mốc đã biết (lúc ứng dụng khởi động,
// lần ghi gần nhất từ máy ở xa, hoặc lần gửi văn bản thành công gần nhất tới
// một phiên xem; lời mời nhận tệp không tính vì nó mất khi kết nối rớt). Khi đó
// người dùng đang chủ động dán sang máy kia nên nội dung hiện tại phải được gửi.
//
// change == 0 nghĩa là nền tảng không có số đếm thay đổi (Linux): không phân
// biệt được bản sao chép mới với nội dung cũ, nên giữ nguyên hành vi baseline.
inline bool ResyncOnStreamFocus(bool unsent_sample, bool stream_focus, uint64_t change,
                                uint64_t known_change) {
  return unsent_sample && stream_focus && change != 0 && change != known_change;
}

// Dấu vết của một văn bản clipboard, lưu theo từng phiên xem thay cho chính văn
// bản (có thể tới 128 KiB).
inline size_t ClipboardTextHash(std::string_view text) {
  return std::hash<std::string_view>{}(text);
}

// Mốc chống gửi lặp ở trên (known_change_ và văn bản đã đồng bộ gần nhất) là
// chung cho mọi phiên. Khi máy điều khiển nối tới hai máy A và B, văn bản sao
// chép trên A được ghi vào clipboard của máy điều khiển, và chính mốc chung đó
// chặn nó tới B: lúc B nhận focus, số đếm bằng mốc của lần ghi từ A, và các lần
// sao chép lại cùng văn bản bị coi là đã đồng bộ. Vì vậy dán ở B ra nội dung cũ.
//
// Hàm này trả về true khi văn bản hiện tại phải được gửi tới một phiên xem đang
// có quyền clipboard: clipboard đã đổi kể từ lúc ứng dụng khởi động (nội dung có
// trước đó không bao giờ được gửi) và phiên đó chưa giữ văn bản này, tức là chưa
// nhận nó từ máy điều khiển và cũng không phải nơi nó được sao chép. Điều kiện
// sau giữ việc chống gửi ngược cho đúng máy nguồn, và không ghi đè thứ máy kia
// sao chép sau lần nhận trước nếu máy điều khiển không có gì mới.
//
// viewer_copy_change khác 0 khi máy kia đã tự sao chép trong lúc phiên không có
// quyền clipboard, lúc clipboard của máy điều khiển ở số đếm đó. Khi ấy không
// biết máy kia đang giữ gì, nhưng bản của nó mới hơn nội dung máy điều khiển có
// ở số đếm đó, nên chỉ gửi khi máy điều khiển đã có nội dung mới hơn nữa.
//
// change == 0 nghĩa là nền tảng không có số đếm thay đổi (Linux): không phân
// biệt được nội dung có trước lúc khởi động, nên không gửi tiếp kiểu này.
inline bool RelayTextToViewer(uint64_t change, uint64_t startup_change,
                              uint64_t viewer_copy_change,
                              const std::optional<size_t>& viewer_text, size_t text) {
  if (change == 0 || change == startup_change) return false;
  if (viewer_copy_change != 0) return change != viewer_copy_change;
  return viewer_text != text;
}

// Số lần thử gửi lại một bản sao chép đã hoãn khi kênh dữ liệu báo lỗi. Bản hoãn
// được thử lại ở mỗi lần kiểm tra clipboard (250ms trên macOS và Windows), nên
// 20 lần là khoảng 5 giây: đủ cho kênh vừa nối lại sẵn sàng, mà không gửi mãi
// tới một kết nối đã hỏng.
inline constexpr uint32_t kMaxDeferredSendAttempts = 20;

// Trả về true khi còn được thử gửi lại sau attempts lần đã thất bại.
inline bool RetryDeferredSend(uint32_t failed_attempts) {
  return failed_attempts < kMaxDeferredSendAttempts;
}

}  // namespace crossdesk

#endif  // CROSSDESK_GUI_CLIPBOARD_SYNC_POLICY_H_
