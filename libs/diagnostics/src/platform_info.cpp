// Hệ điều hành, kiến trúc và các tên riêng của máy này cho bản tóm tắt chẩn đoán.
//
// Không đọc tên máy để in ra: tên máy chỉ được lấy để thêm vào known_secrets, nhờ đó nó bị che
// nếu lọt vào một thông báo lỗi.
#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <pwd.h>
#include <sys/utsname.h>
#include <unistd.h>
#if defined(__APPLE__)
#include <sys/sysctl.h>
#else
#include <fstream>
#endif
#endif

#include "diagnostic_summary.h"

namespace crossdesk::diagnostics {
namespace {

#if defined(_WIN32)
std::string Utf8(const wchar_t* text) {
  if (!text || !*text) return {};
  const int size = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
  if (size <= 1) return {};
  std::string result(static_cast<std::size_t>(size), '\0');
  WideCharToMultiByte(CP_UTF8, 0, text, -1, result.data(), size, nullptr, nullptr);
  result.resize(static_cast<std::size_t>(size - 1));
  return result;
}
#endif

void Add(std::vector<std::string>& secrets, std::string value) {
  if (value.empty() || std::find(secrets.begin(), secrets.end(), value) != secrets.end()) return;
  secrets.push_back(std::move(value));
}

bool Digit(char c) { return c >= '0' && c <= '9'; }

}  // namespace

std::string LinuxSystemLabel(std::string_view pretty_name, std::string_view kernel_name,
                             std::string_view kernel_release) {
  // Phần số đầu của phiên bản kernel, dừng ở phần thứ ba hoặc ở ký tự đầu tiên không phải số.
  std::string version;
  std::size_t parts = 0;
  for (std::size_t index = 0; index < kernel_release.size() && Digit(kernel_release[index]) && parts < 3;) {
    std::size_t end = index;
    while (end < kernel_release.size() && Digit(kernel_release[end]) && end - index < 6) ++end;
    if (!version.empty()) version += '.';
    version.append(kernel_release.substr(index, end - index));
    ++parts;
    if (end + 1 >= kernel_release.size() || kernel_release[end] != '.' || !Digit(kernel_release[end + 1])) break;
    index = end + 1;
  }
  const bool plain_name = !kernel_name.empty() && kernel_name.size() <= 16 &&
      std::all_of(kernel_name.begin(), kernel_name.end(),
                  [](char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); });
  std::string kernel = plain_name ? std::string(kernel_name) : "Linux";
  if (!version.empty()) kernel += " " + version;
  if (pretty_name.empty()) return kernel;
  return std::string(pretty_name) + " (" + kernel + ")";
}

std::string OperatingSystem() {
#if defined(_WIN32)
  using RtlGetVersionFunction = LONG(WINAPI*)(PRTL_OSVERSIONINFOW);
  RTL_OSVERSIONINFOW info{};
  info.dwOSVersionInfoSize = sizeof(info);
  // GetVersionEx trả về phiên bản đã bị "manifest" che; RtlGetVersion trả về phiên bản thật.
  const auto ntdll = GetModuleHandleW(L"ntdll.dll");
  const auto function = ntdll ? reinterpret_cast<RtlGetVersionFunction>(
                                    reinterpret_cast<void*>(GetProcAddress(ntdll, "RtlGetVersion")))
                              : nullptr;
  if (!function || function(&info) != 0) return "Windows";
  // Windows 11 vẫn báo major 10; từ build 22000 trở lên là Windows 11.
  const char* name = info.dwMajorVersion != 10 ? "Windows"
                     : info.dwBuildNumber >= 22000 ? "Windows 11" : "Windows 10";
  return std::string(name) + " (build " + std::to_string(info.dwBuildNumber) + ")";
#elif defined(__APPLE__)
  char version[64]{};
  std::size_t size = sizeof(version) - 1;
  if (sysctlbyname("kern.osproductversion", version, &size, nullptr, 0) == 0 && version[0])
    return std::string("macOS ") + version;
  return "macOS";
#else
  utsname names{};
  const bool known = uname(&names) == 0;
  const std::string kernel_name = known ? names.sysname : "Linux";
  const std::string kernel_release = known ? names.release : "";
  std::ifstream release("/etc/os-release");
  for (std::string line; std::getline(release, line);) {
    if (line.rfind("PRETTY_NAME=", 0) != 0) continue;
    auto value = line.substr(12);
    if (value.size() >= 2 && (value.front() == '"' || value.front() == '\'') && value.back() == value.front())
      value = value.substr(1, value.size() - 2);
    if (!value.empty()) return LinuxSystemLabel(value, kernel_name, kernel_release);
  }
  return LinuxSystemLabel({}, kernel_name, kernel_release);
#endif
}

std::string Architecture() {
#if defined(__aarch64__) || defined(_M_ARM64)
  std::string result = "arm64";
#elif defined(__x86_64__) || defined(_M_X64)
  std::string result = "x86_64";
#elif defined(__i386__) || defined(_M_IX86)
  std::string result = "x86";
#elif defined(__arm__) || defined(_M_ARM)
  std::string result = "arm";
#else
  std::string result = "unknown";
#endif
#if defined(__APPLE__) && defined(__x86_64__)
  // Bản Intel chạy trên Apple silicon: hiệu năng và bộ mã hoá khác hẳn bản arm64 gốc.
  int translated = 0;
  std::size_t size = sizeof(translated);
  if (sysctlbyname("sysctl.proc_translated", &translated, &size, nullptr, 0) == 0 && translated)
    result += " (Rosetta)";
#endif
  return result;
}

std::vector<std::string> LocalSecrets() {
  std::vector<std::string> secrets;
#if defined(_WIN32)
  wchar_t computer[MAX_COMPUTERNAME_LENGTH + 1]{};
  DWORD size = MAX_COMPUTERNAME_LENGTH + 1;
  if (GetComputerNameW(computer, &size)) Add(secrets, Utf8(computer));
  for (const wchar_t* name : {L"USERNAME", L"USERDOMAIN", L"COMPUTERNAME"}) {
    wchar_t value[256]{};
    const DWORD length = GetEnvironmentVariableW(name, value, 256);
    if (length > 0 && length < 256) Add(secrets, Utf8(value));
  }
#else
  char host[256]{};
  if (gethostname(host, sizeof(host) - 1) == 0 && host[0]) {
    const std::string full(host);
    Add(secrets, full);
    // "studio.local" thường hiện trong log dưới dạng nhãn đầu "studio".
    Add(secrets, full.substr(0, full.find('.')));
  }
  for (const char* name : {"USER", "LOGNAME"}) {
    if (const char* value = std::getenv(name)) Add(secrets, value);
  }
  if (const passwd* account = getpwuid(getuid())) {
    if (account->pw_name) Add(secrets, account->pw_name);
    // Trường GECOS chứa họ tên thật, phần trước dấu phẩy đầu tiên.
    if (account->pw_gecos) {
      const std::string gecos(account->pw_gecos);
      Add(secrets, gecos.substr(0, gecos.find(',')));
    }
  }
#endif
  return secrets;
}

}  // namespace crossdesk::diagnostics
