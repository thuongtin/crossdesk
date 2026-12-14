#ifndef CROSSDESK_BENCH_PRIVATE_DIRECTORY_H_
#define CROSSDESK_BENCH_PRIVATE_DIRECTORY_H_

// Thư mục làm việc riêng cho bench: tạo mới với hậu tố ngẫu nhiên, chỉ nhận thư mục do chính lần gọi
// này tạo ra, rồi để chỉ chủ sở hữu đọc ghi được. Một đường dẫn đã có sẵn (thư mục, tệp hay symlink do
// người dùng khác trên máy đặt trước) không bao giờ được dùng lại, nên bench không thể bị dẫn sang ghi
// đè hay xoá tệp nằm ngoài thư mục của nó. Nên tạo thẳng trong thư mục tạm của hệ thống (/tmp có sticky
// bit, macOS và Windows có thư mục tạm riêng cho từng người dùng); tạo dưới một thư mục cha có tên cố
// định thì người khác có thể chiếm thư mục cha đó trước và đổi chỗ thư mục con.

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <random>
#include <string>
#include <system_error>

namespace crossdesk::impairment {

// next_suffix cho test chọn trước tên ứng viên; để trống thì dùng std::random_device. Trả đường dẫn
// rỗng nếu 32 ứng viên liên tiếp đều đã có sẵn hoặc không tạo được.
inline std::filesystem::path CreatePrivateDirectory(const std::filesystem::path& parent, const std::string& prefix,
                                                    const std::function<uint64_t()>& next_suffix = {}) {
  std::random_device device;
  for (int attempt = 0; attempt < 32; ++attempt) {
    const uint64_t suffix =
        next_suffix ? next_suffix() : (static_cast<uint64_t>(device()) << 32) ^ static_cast<uint64_t>(device());
    char name[17];
    std::snprintf(name, sizeof(name), "%016llx", static_cast<unsigned long long>(suffix));
    const std::filesystem::path candidate = parent / (prefix + name);
    std::error_code ec;
    // create_directory chỉ trả true khi chính lần gọi này tạo ra thư mục; đường dẫn đã tồn tại, kể cả
    // symlink trỏ sang thư mục khác, cho false và bị bỏ qua.
    if (!std::filesystem::create_directory(candidate, ec) || ec) continue;
    std::filesystem::permissions(candidate, std::filesystem::perms::owner_all, std::filesystem::perm_options::replace,
                                 ec);
    if (ec) {
      std::filesystem::remove(candidate, ec);
      continue;
    }
    return candidate;
  }
  return {};
}

}  // namespace crossdesk::impairment

#endif  // CROSSDESK_BENCH_PRIVATE_DIRECTORY_H_
