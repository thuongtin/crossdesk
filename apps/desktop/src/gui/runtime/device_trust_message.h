#pragma once

#include <cstddef>
#include <string_view>

namespace crossdesk {

// Thông điệp bộ xử lý tin cậy chịu đọc. Nó đứng trước mọi bộ đọc khác của kênh điều khiển nên phải từ
// chối sớm dữ liệu lớn, nhưng thông tin máy mang cả danh sách chế độ của từng màn hình, nhiều nhất 32 màn
// hình với 256 chế độ mỗi cái (display_resolution.h), nên có thể vượt 4 KiB rất xa. Bỏ qua nó thì máy này
// không biết peer hỗ trợ xác minh thiết bị hay đánh thức từ xa.
inline bool IsDeviceTrustMessageSize(std::string_view text) {
  constexpr std::size_t kMaxMessage = 4096;
  constexpr std::size_t kMaxHostInformation = 512 * 1024;
  if (text.size() <= kMaxMessage) return true;
  return text.size() <= kMaxHostInformation && text.find("\"host_info\"") != std::string_view::npos;
}

}  // namespace crossdesk
