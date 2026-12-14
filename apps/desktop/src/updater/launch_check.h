#ifndef _UPDATE_LAUNCH_CHECK_H_
#define _UPDATE_LAUNCH_CHECK_H_

#include <string>

// Trình cập nhật macOS chạy bản mới với đối số này ngay sau khi đổi chỗ bundle. Ứng dụng chỉ in
// một dòng phiên bản rồi thoát, trước mọi khởi tạo GUI, daemon hay khoá một phiên bản. Chạy được
// tới đây nghĩa là dyld đã nạp đủ thư viện và binary chạy được trên máy này; không chạy được thì
// trình cập nhật đưa bản cũ về chỗ.
namespace crossdesk::updater {
inline constexpr char kUpdateLaunchCheckArgument[] = "--update-launch-check";
inline constexpr char kUpdateLaunchCheckPrefix[] = "CrossDesk ";

// Phiên bản trong feed và CROSSDESK_VERSION có thể có hoặc không có tiền tố 'v'.
inline std::string LaunchCheckLine(std::string version) {
  if (!version.empty() && version[0] == 'v') version.erase(0, 1);
  return kUpdateLaunchCheckPrefix + version;
}
}  // namespace crossdesk::updater

#endif
