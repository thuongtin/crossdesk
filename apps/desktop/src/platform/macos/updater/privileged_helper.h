#ifndef _MACOS_PRIVILEGED_HELPER_H_
#define _MACOS_PRIVILEGED_HELPER_H_

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

// Helper cập nhật chạy bằng root, do gói .pkg cài làm LaunchDaemon. Ứng dụng nói chuyện với
// helper qua dịch vụ Mach của XPC; hai đầu kiểm chữ ký mã của nhau bằng requirement dựng từ
// team đọc lúc chạy, không bao giờ hardcode team hay tên chứng chỉ.
namespace crossdesk::updater::macos {
inline constexpr const char* kHelperLabel = "cn.crossdesk.app.update-helper";
inline constexpr const char* kUpdaterIdentifier = "cn.crossdesk.app.updater";
inline constexpr const char* kInstalledApplication =
    "/Applications/CrossDesk.app/Contents/MacOS/CrossDesk";
inline constexpr std::int64_t kHelperProtocol = 1;

// Chuỗi Developer ID: chứng chỉ trung gian Developer ID của Apple và chứng chỉ lá loại
// Developer ID Application. Hai OID này là định nghĩa công khai của Apple, không phải bí mật.
inline constexpr char kDeveloperIdApplication[] =
    "certificate 1[field.1.2.840.113635.100.6.2.6] exists and "
    "certificate leaf[field.1.2.840.113635.100.6.1.13] exists";

// Team ID của Apple luôn gồm đúng 10 ký tự chữ in hoa hoặc số. Kiểm trước khi chèn vào
// chuỗi requirement để không có ký tự nào thay đổi được cú pháp của requirement.
inline bool IsTeamIdentifier(const std::string& value) {
  if (value.size() != 10) return false;
  for (const char c : value)
    if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) return false;
  return true;
}

// Team của chính tiến trình đang chạy, chỉ khi chữ ký Developer ID còn hợp lệ.
// Trả về chuỗi rỗng với bản chưa ký, ký ad-hoc hoặc ký bằng chứng chỉ khác.
std::string CurrentTeamIdentifier();

// Requirement cho một mã cụ thể: chuỗi chứng chỉ tới Apple, chứng chỉ Developer ID
// Application, đúng identifier và đúng team.
std::string DeveloperIdRequirement(const std::string& identifier, const std::string& team);

// Nhờ helper cài gói của job. Trả về std::nullopt khi helper không dùng được (chưa cài,
// bị tắt, chữ ký không khớp, khác giao thức hoặc ứng dụng chưa ký) để thử đường cập nhật bằng
// quyền người dùng. Ném std::runtime_error khi helper từ chối rõ ràng hoặc khi job bị hủy.
std::optional<int> InstallWithHelper(const std::filesystem::path& job);
}  // namespace crossdesk::updater::macos

#endif
