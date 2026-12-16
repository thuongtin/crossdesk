#include "updater/update_platform.h"

#include "platform/macos/updater/bundle_install.h"
#include "platform/macos/updater/privileged_helper.h"
#include "platform/macos/updater/user_install.h"

#include <CoreFoundation/CoreFoundation.h>
#include <copyfile.h>
#include <libproc.h>
#include <mach-o/dyld.h>
#include <stdio.h>
#include <unistd.h>
#include <chrono>
#include <cstdlib>
#include <stdexcept>
#include <thread>

namespace crossdesk::updater {
namespace macos {
std::string InstalledBundleVersion(const fs::path& bundle) {
  try {
    std::string version;
    if (Run("/usr/bin/plutil", {"-extract", "CFBundleVersion", "raw", "-o", "-",
                                (bundle / "Contents" / "Info.plist").string()}, &version) != 0)
      return {};
    while (!version.empty() && (version.back() == '\n' || version.back() == '\r')) version.pop_back();
    return version;
  } catch (const std::exception&) {
    return {};
  }
}

bool VerifiedBundle(const fs::path& bundle, const std::string& bundle_version) {
  try {
    const auto contents = bundle / "Contents";
    if (bundle_version.empty() || !fs::is_directory(fs::symlink_status(bundle))) return false;
    if (!InstalledExecutable(contents / "MacOS" / "CrossDesk") ||
        !InstalledExecutable(contents / "MacOS" / "crossdesk_updater")) return false;
    // Upstream so CFBundleVersion với chuỗi phiên bản gốc; fork ghi dạng <PATCH*1000+BUILD>, nên
    // nơi gọi truyền MacBundleVersion(...) hoặc giá trị đọc từ chính bundle.
    if (InstalledBundleVersion(bundle) != bundle_version) return false;
    return Run("/usr/bin/codesign", {"--verify", "--deep", "--strict",
                "-R=identifier \"cn.crossdesk.app\"", bundle.string()}) == 0;
  } catch (const std::exception&) {
    return false;
  }
}
}  // namespace macos
fs::path ExecutablePath() {
  uint32_t size = 0;
  _NSGetExecutablePath(nullptr, &size);
  std::vector<char> buffer(size);
  if (_NSGetExecutablePath(buffer.data(), &size)) throw std::runtime_error("Cannot locate executable");
  return fs::canonical(buffer.data());
}
bool SupportedInstallation(const fs::path& application) {
  return application == fs::path("/Applications/CrossDesk.app/Contents/MacOS/CrossDesk") &&
         fs::is_regular_file(HelperPath(application));
}
int RunElevated(const fs::path&, const fs::path& job) {
  // Helper do gói .pkg cài sẵn cài lại cả gói (app, helper, driver micrô, LaunchAgent) mà không
  // hỏi mật khẩu.
  if (const auto code = macos::InstallWithHelper(job)) return *code;
  // Người dùng có thể đã bấm Later trong lúc chờ helper.
  if (fs::exists(job / "cancel")) throw std::runtime_error("Update cancelled before application exit");
  // Không có helper thì chỉ thay bundle khi thư mục cài ghi được bằng quyền người dùng. Không bao
  // giờ mở hộp thoại mật khẩu quản trị: không ghi được thì báo cách sửa qua UpdateBlocked.
  return macos::InstallWithoutPrivileges(job);
}
void WaitForApplicationExit(const fs::path& application) {
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(45);
  do {
    const int count = proc_listallpids(nullptr, 0);
    if (count <= 0) throw std::runtime_error("Cannot enumerate CrossDesk processes");
    std::vector<pid_t> pids(static_cast<std::size_t>(count) + 256);
    const int length = proc_listallpids(pids.data(), static_cast<int>(pids.size() * sizeof(pid_t)));
    if (length <= 0 || length >= static_cast<int>(pids.size()))
      throw std::runtime_error("Cannot inspect all CrossDesk processes");
    bool running = false;
    for (int i = 0; i < length; ++i) {
      char path[PROC_PIDPATHINFO_MAXSIZE]{};
      if (proc_pidpath(pids[i], path, sizeof(path)) > 0) {
        if (fs::path(path) == application) running = true;
      } else {
        char name[1024]{};
        if (proc_name(pids[i], name, sizeof(name)) > 0 && std::string(name) == "CrossDesk")
          running = true;
      }
    }
    if (!running) return;
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
  } while (std::chrono::steady_clock::now() < deadline);
  throw std::runtime_error("CrossDesk is still running in another session");
}
InstallResult InstallPackage(const fs::path& package, const fs::path& application,
                             const Artifact& artifact) {
  const auto bundle = application.parent_path().parent_path().parent_path();
  // Fork: kiểm bản đang cài theo CFBundleVersion đọc từ chính nó, không theo BuildVersion() của
  // tiến trình gọi. Helper root chỉ được thay khi cài cả gói .pkg, còn đường không cần quyền quản
  // trị chỉ thay CrossDesk.app, nên helper có thể cũ hơn bản đang cài.
  const auto previous = macos::InstalledBundleVersion(bundle);
  if (!macos::VerifiedBundle(bundle, previous)) return InstallResult::kRepairRequired;

  // Keep a private, same-volume copy outside the disposable package stage.
  // copyfile clones individual files when possible and copies them otherwise.
  auto work = (bundle.parent_path() / ".crossdesk-update-XXXXXX").string();
  if (!mkdtemp(work.data())) return InstallResult::kNotStarted;
  const auto backup = fs::path(work) / bundle.filename();
  std::error_code ignored;
  if (copyfile(bundle.c_str(), backup.c_str(), nullptr,
               COPYFILE_ALL | COPYFILE_RECURSIVE | COPYFILE_CLONE | COPYFILE_NOFOLLOW) != 0 ||
      !macos::VerifiedBundle(backup, previous)) {
    fs::remove_all(work, ignored);
    return InstallResult::kNotStarted;
  }

  const int code = Run("/usr/sbin/installer", {"-pkg", package.string(), "-target", "/"});
  if (code == 0 && macos::VerifiedBundle(bundle, macos::MacBundleVersion(artifact.version))) {
    fs::remove_all(work, ignored);
    return InstallResult::kInstalled;
  }
  if (!macos::VerifiedBundle(bundle, previous)) {
    // Never remove a live bundle to make room for the backup. If the installer
    // removed it, restore only into the still-vacant destination.
    const auto target = fs::symlink_status(bundle);
    const auto flags = fs::exists(target) ? RENAME_SWAP : RENAME_EXCL;
    if ((fs::exists(target) && !fs::is_directory(target)) ||
        !macos::VerifiedBundle(backup, previous) ||
        renamex_np(backup.c_str(), bundle.c_str(), flags) != 0 ||
        !macos::VerifiedBundle(bundle, previous)) return InstallResult::kRepairRequired;
  }
  fs::remove_all(work, ignored);
  return InstallResult::kVerifiedAfterFailure;
}
void NotifyRepairRequired(const std::string& message) {
  // Fork: không chạy osascript (cổng macos-no-admin-prompt). CFUserNotificationDisplayNotice hiện
  // thông báo mà không chờ, không cần quyền Automation hay mật khẩu quản trị.
  const CFStringRef text =
      CFStringCreateWithCString(kCFAllocatorDefault, message.c_str(), kCFStringEncodingUTF8);
  CFUserNotificationDisplayNotice(0, kCFUserNotificationStopAlertLevel, nullptr, nullptr, nullptr,
                                  CFSTR("CrossDesk"), text ? text : CFSTR(""), nullptr);
  if (text) CFRelease(text);
}
bool FinishInstall(const fs::path& job, bool started) {
  return macos::FinishWithoutPrivileges(job, started);
}
std::vector<std::string> RestartArguments() { return {}; }
void Restart(const fs::path&, const std::vector<std::string>&) {
  Launch("/usr/bin/open", {"/Applications/CrossDesk.app"});
}
}  // namespace crossdesk::updater
