#ifndef _MACOS_USER_INSTALL_H_
#define _MACOS_USER_INSTALL_H_

#include <filesystem>
#include <string>

// Đường cập nhật bằng quyền của chính người dùng, dùng khi helper root không có hoặc bị tắt.
// Chỉ đổi chỗ bundle khi thư mục cài ghi được mà không cần quyền quản trị; không thì ném
// UpdateBlocked(kInstallLocationLocked) để GUI hướng dẫn cách sửa. Không bao giờ hỏi mật khẩu.
// Đường này chỉ thay CrossDesk.app; helper, driver micrô và LaunchAgent chỉ gói .pkg cập nhật.
namespace crossdesk::updater::macos {
// Trả về mã InstallResult. Lỗi trước khi ứng dụng thoát được ném ra như cũ; sau khi ứng dụng đã
// thoát thì trả kNotStarted, kVerifiedAfterFailure hoặc kRepairRequired để trình điều phối biết
// có mở lại bản đang cài được hay không.
int InstallWithoutPrivileges(const std::filesystem::path& job);
// Sau khi trình điều phối chờ bản mới xác nhận khởi động: xoá bản cũ đang giữ, hoặc đưa bản cũ về
// chỗ khi bản mới không khởi động và không còn chạy. Trả về true khi đã đưa bản cũ về.
bool FinishWithoutPrivileges(const std::filesystem::path& job, bool started);
// CFBundleVersion của bundle, rỗng khi không đọc được.
std::string InstalledBundleVersion(const std::filesystem::path& bundle);
// Bundle có đủ CrossDesk và crossdesk_updater, đúng CFBundleVersion bundle_version và chữ ký hợp
// lệ của cn.crossdesk.app. Định nghĩa trong update_platform.cpp, dùng chung với InstallPackage.
bool VerifiedBundle(const std::filesystem::path& bundle, const std::string& bundle_version);
}  // namespace crossdesk::updater::macos

#endif
