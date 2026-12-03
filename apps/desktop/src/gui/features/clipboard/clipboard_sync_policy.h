#ifndef CROSSDESK_GUI_CLIPBOARD_SYNC_POLICY_H_
#define CROSSDESK_GUI_CLIPBOARD_SYNC_POLICY_H_

#include <cstdint>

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
