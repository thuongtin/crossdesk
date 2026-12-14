#include "runtime/test_frame_export.h"

#include <slint.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <system_error>

#include "common/test_profile.h"

namespace crossdesk::test_frame_export {
namespace {

// Ghi tệp tạm rồi đổi tên, để fuzzer chỉ thấy tệp đã ghi xong.
bool WriteWhole(const std::filesystem::path& path, std::string_view bytes) {
  auto temporary = path;
  temporary += ".tmp";
  {
    std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
    if (!file) return false;
    file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    if (!file) return false;
  }
  std::error_code error;
  std::filesystem::rename(temporary, path, error);
  return !error;
}

// Cửa sổ ẩn không có ảnh và không tính là lỗi; cửa sổ đang hiện mà không cho ảnh là lỗi.
bool ExportWindow(const slint::Window& window, const std::filesystem::path& path) {
  if (!window.is_visible()) return true;
  const auto pixels = window.take_snapshot();
  if (!pixels || pixels->width() == 0 || pixels->height() == 0) return false;
  const auto* rgba = reinterpret_cast<const std::uint8_t*>(pixels->begin());
  return WriteWhole(path, EncodeBmp(pixels->width(), pixels->height(), rgba));
}

}  // namespace

void Poll(const slint::Window& main, const slint::Window& hub) {
  const auto& profile = platform::CurrentTestProfile();
  if (!profile.active()) return;
  const auto request = profile.root / std::string(kRequestFile);
  std::error_code error;
  if (!std::filesystem::is_regular_file(request, error)) return;
  std::string text;
  {
    std::ifstream file(request, std::ios::binary);
    text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
  }
  std::filesystem::remove(request, error);
  const auto token = ParseRequest(text);
  if (!token) return;
  const auto frames = profile.root / std::string(kFramesDirectory);
  std::filesystem::create_directories(frames, error);
  const bool main_ok = ExportWindow(main, frames / ("main-" + *token + ".bmp"));
  const bool hub_ok = ExportWindow(hub, frames / ("hub-" + *token + ".bmp"));
  WriteWhole(frames / (*token + (main_ok && hub_ok ? ".done" : ".failed")), "");
}

}  // namespace crossdesk::test_frame_export
