#ifndef _SIGNALING_CHECK_H_
#define _SIGNALING_CHECK_H_

namespace crossdesk {
// Tham số dòng lệnh để release gate chạy bước kiểm kết nối signaling trên
// chính app đã build: `crossdesk --signaling-check <report.json>`.
inline constexpr char kSignalingCheckArgument[] = "--signaling-check";

// Kết nối tới signaling server mặc định bằng một hồ sơ tạm, không đụng tới cấu
// hình, khoá hay ID thật của máy. Ghi báo cáo JSON vào report_path và trả 0 khi
// kiểm đạt, 1 khi trượt, 2 khi không ghi được báo cáo.
int RunSignalingCheck(const char* report_path);
}  // namespace crossdesk

#endif
