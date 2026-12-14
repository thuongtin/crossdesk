#ifndef CROSSDESK_COMMON_TEST_PROFILE_H_
#define CROSSDESK_COMMON_TEST_PROFILE_H_

// Hồ sơ kiểm thử cô lập: chỉ bật khi biến môi trường CROSSDESK_TEST_PROFILE trỏ
// tới một thư mục riêng. Khi bật, bản build đang chạy dùng thư mục dữ liệu, khoá
// một phiên bản, socket kích hoạt và kho mật khẩu của riêng nó, không khởi động
// service, daemon, trình cập nhật hay đăng ký khởi động cùng máy, và không giành
// focus trên macOS. Nhờ vậy smoke test và fuzzer chạy được song song với CrossDesk
// đã cài cho cùng người dùng mà không đọc hay đổi gì của bản đó.
//
// Biến không được đặt (trường hợp của người dùng thật) thì mọi hàm ở đây trả về
// trạng thái tắt và app chạy y như trước.

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <system_error>

#ifndef _WIN32
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace crossdesk::platform {

inline constexpr const char* kTestProfileVariable = "CROSSDESK_TEST_PROFILE";

struct TestProfile {
  // Biến môi trường có giá trị (kể cả giá trị không hợp lệ).
  bool requested = false;
  // Thư mục gốc đã kiểm tra; rỗng khi không bật hoặc không hợp lệ.
  std::filesystem::path root;
  // Lý do từ chối khi requested mà root rỗng.
  std::string error;

  bool active() const { return !root.empty(); }
};

// Kiểm tra giá trị của biến. Tách khỏi việc đọc môi trường để test gọi trực tiếp.
// Thư mục phải là đường dẫn tuyệt đối tới một thư mục thật (không phải symlink);
// trên POSIX nó còn phải thuộc người dùng hiện tại và không cho nhóm hay người
// khác ghi, để một tiến trình khác không thể cài sẵn khoá hay socket vào đó.
inline TestProfile ValidateTestProfile(const std::filesystem::path& value) {
  TestProfile profile;
  if (value.empty()) return profile;
  profile.requested = true;
  if (!value.is_absolute()) {
    profile.error = "must be an absolute path";
    return profile;
  }
  std::error_code error;
  const auto status = std::filesystem::symlink_status(value, error);
  if (error || !std::filesystem::is_directory(status)) {
    profile.error = "must be an existing directory, not a link";
    return profile;
  }
#ifndef _WIN32
  struct stat info {};
  if (lstat(value.c_str(), &info) != 0 || info.st_uid != geteuid() ||
      (info.st_mode & (S_IWGRP | S_IWOTH)) != 0) {
    profile.error = "must be owned by this user and not writable by others";
    return profile;
  }
#endif
  profile.root = value.lexically_normal();
  return profile;
}

inline const TestProfile& CurrentTestProfile() {
  static const TestProfile profile = [] {
#ifdef _WIN32
    const wchar_t* value = _wgetenv(L"CROSSDESK_TEST_PROFILE");
    return ValidateTestProfile(value ? std::filesystem::path(value) : std::filesystem::path());
#else
    const char* value = std::getenv(kTestProfileVariable);
    return ValidateTestProfile(value ? std::filesystem::path(value) : std::filesystem::path());
#endif
  }();
  return profile;
}

// Chỉ true khi hồ sơ hợp lệ; main() từ chối khởi động khi biến sai.
inline bool TestProfileActive() { return CurrentTestProfile().active(); }

// Tên dùng cho khoá một phiên bản và socket/cửa sổ kích hoạt. Mỗi thư mục hồ sơ
// có tên riêng, nên hai bản kiểm thử chạy cùng lúc và không bản nào chạm khoá
// "CrossDesk" của app đã cài. Chỉ gồm chữ và số, hợp với ValidInstanceApplication.
inline std::string TestProfileInstanceName(const std::filesystem::path& root) {
  std::uint64_t hash = 14695981039346656037ull;
  for (const unsigned char byte : root.generic_u8string()) {
    hash ^= byte;
    hash *= 1099511628211ull;
  }
  char digits[17];
  std::snprintf(digits, sizeof(digits), "%016llx", static_cast<unsigned long long>(hash));
  return std::string("CrossDeskTest") + digits;
}

// Thư mục con của hồ sơ kiểm thử ("config", "cache", "logs"); rỗng khi không bật.
inline std::filesystem::path TestProfilePath(const char* leaf) {
  const auto& profile = CurrentTestProfile();
  return profile.active() ? profile.root / leaf : std::filesystem::path();
}

inline std::string InstanceApplication() {
  const auto& profile = CurrentTestProfile();
  return profile.active() ? TestProfileInstanceName(profile.root) : std::string("CrossDesk");
}

}  // namespace crossdesk::platform

#endif  // CROSSDESK_COMMON_TEST_PROFILE_H_
