#ifndef CROSSDESK_CONFIG_CENTER_CONFIG_FILE_COMMIT_H_
#define CROSSDESK_CONFIG_CENTER_CONFIG_FILE_COMMIT_H_

// Ghi config.ini an toàn: ghi bản tạm cạnh tệp đích rồi mới đổi tên, nên một lần ghi hỏng không
// cắt cụt cấu hình đang dùng được. Tách khỏi config_center.cpp để test lớp 15 trong docs/VERIFY.md
// biên dịch được mà không cần SimpleIni, spdlog hay các target của ConfigCenter.

#include <atomic>
#include <chrono>
#include <filesystem>
#include <string>
#include <system_error>

#include "common/filesystem_utf8.h"

namespace crossdesk {

// write(temporary) ghi toàn bộ nội dung vào đường dẫn tạm và trả về true khi thành công;
// log_failure(message) nhận mô tả lỗi. Trả về 0 khi đã thay tệp đích, -1 khi lỗi.
template <typename WriteFn, typename LogFn>
int CommitConfigFile(const std::filesystem::path& path, WriteFn&& write, LogFn&& log_failure) {
  std::error_code error;
  // Lần chạy đầu tiên thư mục cache chưa tồn tại khi ConfigCenter đầu tiên lưu giá trị mặc định
  // (chỉ bản PORTABLE của Windows tạo nó trước), nên mọi lần lưu tự tạo thư mục cha.
  if (path.has_parent_path()) {
    std::filesystem::create_directories(path.parent_path(), error);
    if (error) {
      log_failure("Failed to create configuration directory " + PathToUtf8(path.parent_path()) +
                  ": " + error.message());
      return -1;
    }
  }
  static std::atomic<unsigned long> sequence{0};
  auto temporary = path;
  temporary += ".tmp-" +
      std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) +
      "-" + std::to_string(sequence++);
  if (!write(temporary)) {
    log_failure("Failed to write configuration: " + PathToUtf8(path));
    std::filesystem::remove(temporary, error);
    return -1;
  }
  const auto previous = std::filesystem::status(path, error);
  if (!error && std::filesystem::is_regular_file(previous)) {
    std::filesystem::permissions(temporary, previous.permissions(), error);
    if (error) {
      log_failure("Failed to preserve configuration permissions: " + error.message());
      std::filesystem::remove(temporary, error);
      return -1;
    }
  }
  std::filesystem::rename(temporary, path, error);
  if (!error) return 0;
  log_failure("Failed to replace configuration " + PathToUtf8(path) + ": " + error.message());
  std::filesystem::remove(temporary, error);
  return -1;
}

}  // namespace crossdesk

#endif  // CROSSDESK_CONFIG_CENTER_CONFIG_FILE_COMMIT_H_
