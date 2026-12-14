#ifndef _MACOS_USER_INSTALL_H_
#define _MACOS_USER_INSTALL_H_

#include <filesystem>

// Đường cập nhật bằng quyền của chính người dùng, dùng khi helper root không có hoặc bị tắt.
// Chỉ đổi chỗ bundle khi thư mục cài ghi được mà không cần quyền quản trị; không thì ném
// UpdateBlocked(kInstallLocationLocked) để GUI hướng dẫn cách sửa. Không bao giờ hỏi mật khẩu.
// Đường này chỉ thay CrossDesk.app; helper, driver micrô và LaunchAgent chỉ gói .pkg cập nhật.
namespace crossdesk::updater::macos {
int InstallWithoutPrivileges(const std::filesystem::path& job);
// Sau khi trình điều phối chờ bản mới xác nhận khởi động: xoá bản cũ đang giữ, hoặc đưa bản cũ về
// chỗ khi bản mới không khởi động và không còn chạy. Trả về true khi đã đưa bản cũ về.
bool FinishWithoutPrivileges(const std::filesystem::path& job, bool started);
}  // namespace crossdesk::updater::macos

#endif
