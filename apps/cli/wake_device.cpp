#include "wake_device.h"

#include <cstdlib>
#include <fstream>
#include <iterator>
#include <stdexcept>

namespace wake = crossdesk::wake;

namespace {

// CLI chỉ in 160 ký tự đầu của một thông báo lỗi.
constexpr const char* kNoInformation =
    "no wake information for this device; connect to it once from the CrossDesk app while it trusts this computer, "
    "or use --mac";

#ifndef _WIN32
std::filesystem::path AbsoluteEnv(const char* name) {
  const char* value = std::getenv(name);
  std::filesystem::path path = value ? value : "";
  return path.is_absolute() ? path : std::filesystem::path();
}
#endif

}  // namespace

std::filesystem::path WakeBookPath(const std::filesystem::path& data_directory) {
  if (!data_directory.empty()) return data_directory / "wake" / "devices.json";
#ifdef _WIN32
  const wchar_t* roaming = _wgetenv(L"APPDATA");
  std::filesystem::path config = roaming ? roaming : L"";
#else
  auto config = AbsoluteEnv("XDG_CONFIG_HOME");
  if (const auto home = AbsoluteEnv("HOME"); config.empty() && !home.empty()) config = home / ".config";
#endif
  return config.empty() ? config : config / "CrossDesk" / "wake" / "devices.json";
}

std::string ReadWakeBook(const std::filesystem::path& path) {
  std::ifstream file;
  if (!path.empty()) file.open(path, std::ios::binary);
  if (!file.is_open())
    throw std::runtime_error(kNoInformation);
  std::string text(wake::kMaxBookSize + 1, '\0');
  file.read(text.data(), static_cast<std::streamsize>(text.size()));
  text.resize(static_cast<std::size_t>(file.gcount()));
  return text;
}

std::vector<wake::LocalSend> PlanDeviceWake(const std::string& device_id, std::string_view book,
                                            const std::vector<wake::LanInterface>& interfaces) {
  wake::RecordBook records;
  // Ứng dụng đã kiểm chữ ký trước khi lưu và tệp chỉ chủ tài khoản đọc ghi được, nên ở đây chỉ kiểm dạng.
  const auto accept = [](const std::string&, std::string_view, const std::string&) { return true; };
  if (!records.Load(book, accept))
    throw std::runtime_error("the wake information saved by CrossDesk cannot be read; use --mac");
  const auto* target = records.Find(device_id);
  if (!target)
    throw std::runtime_error(kNoInformation);
  auto sends = wake::PlanLocalSends(*target, interfaces);
  if (sends.empty())
    throw std::runtime_error(
        "this device is on another network; choose Wake device in the CrossDesk app, which can ask another computer "
        "there");
  return sends;
}
