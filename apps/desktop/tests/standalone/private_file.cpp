#include "common/private_file.h"

#include <fstream>
#include <iterator>
#include <stdexcept>

// Thay private_file.cpp thật khi scripts/verify/run_checks.py biên dịch test C++ không qua xmake:
// bản thật cần OpenSSL và quyền tệp của hệ điều hành. Test dùng bản này không kiểm quyền hay tính
// nguyên tử của lần ghi, chỉ cần đọc và ghi được nội dung.
namespace crossdesk::private_file {

void EnsureDirectory(const std::filesystem::path& directory, bool) {
  std::filesystem::create_directories(directory);
}

std::string Read(const std::filesystem::path& path) {
  std::ifstream input(path, std::ios::binary);
  if (!input) throw std::runtime_error("Cannot open private file");
  return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
}

void Write(const std::filesystem::path& path, const std::string& text) {
  std::ofstream output(path, std::ios::binary | std::ios::trunc);
  if (!output || !output.write(text.data(), static_cast<std::streamsize>(text.size())))
    throw std::runtime_error("Cannot write private file");
}

}  // namespace crossdesk::private_file
