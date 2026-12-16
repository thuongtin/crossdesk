// Helper cập nhật chạy bằng root dưới dạng LaunchDaemon do gói .pkg cài. Helper chỉ làm đúng
// một việc: cài một bản phát hành CrossDesk mới hơn chính nó, sau khi tự kiểm envelope có chữ
// ký Ed25519, checksum, và chữ ký Developer ID Installer cùng team trên bản sao nằm trong thư
// mục chỉ root ghi được. Mọi dữ liệu từ client đều bị coi là không tin cậy.

#include "platform/macos/update_helper/package_signature.h"
#include "platform/macos/updater/privileged_helper.h"
#include "updater/update_core.h"
#include "updater/update_platform.h"

#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#include <dispatch/dispatch.h>
#include <fcntl.h>
#include <libproc.h>
#include <mach-o/ldsyms.h>
#include <os/log.h>
#include <sys/stat.h>
#include <unistd.h>
#include <xpc/xpc.h>

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <exception>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace crossdesk::updater::macos {
namespace {
constexpr const char* kApplicationBundle = "/Applications/CrossDesk.app";
constexpr const char* kHelperBinary = "/Library/PrivilegedHelperTools/cn.crossdesk.app.update-helper";
constexpr const char* kHelperPlist = "/Library/LaunchDaemons/cn.crossdesk.app.update-helper.plist";
constexpr std::int64_t kAcceptSeconds = 60;
constexpr std::int64_t kPreparedSeconds = 180;
constexpr std::int64_t kIdleSeconds = 30;
constexpr std::int64_t kRemovalSeconds = 15;

std::string g_team;
std::string g_requirement;
int g_sessions = 0;
std::uint64_t g_idle_generation = 0;
// Thiết bị và inode của tệp mà kernel đã nạp làm binary của tiến trình này, đọc một lần lúc khởi
// động. Không có giá trị thì coi như binary đã bị thay.
std::optional<std::pair<std::uint32_t, std::uint64_t>> g_running_binary;
// Đặt sau khi tiến trình đã cài xong một gói: postinstall của gói đó đã thay binary trên đĩa.
bool g_retired = false;

void Log(const std::string& message) {
  os_log_error(OS_LOG_DEFAULT, "%{public}s", message.c_str());
}

template <typename T>
class CfRef {
 public:
  explicit CfRef(T value = nullptr) : value_(value) {}
  ~CfRef() { if (value_) CFRelease(value_); }
  CfRef(const CfRef&) = delete;
  CfRef& operator=(const CfRef&) = delete;
  T get() const { return value_; }
  T* out() { return &value_; }
 private:
  T value_;
};

// Giữ một tham chiếu tới đối tượng XPC. Block chép đối tượng C++ bằng copy constructor nên
// bắt biến kiểu này trong block giữ đối tượng sống tới khi block bị hủy.
class XpcObject {
 public:
  explicit XpcObject(xpc_object_t value = nullptr) : value_(value) {}
  XpcObject(const XpcObject& other) : value_(other.value_ ? xpc_retain(other.value_) : nullptr) {}
  XpcObject& operator=(const XpcObject&) = delete;
  ~XpcObject() { if (value_) xpc_release(value_); }
  xpc_object_t get() const { return value_; }
 private:
  xpc_object_t value_;
};

class ScopedFd {
 public:
  explicit ScopedFd(int value) : value_(value) {}
  ~ScopedFd() { if (value_ >= 0) close(value_); }
  ScopedFd(const ScopedFd&) = delete;
  ScopedFd& operator=(const ScopedFd&) = delete;
  int get() const { return value_; }
 private:
  int value_;
};

void After(std::int64_t seconds, std::function<void()> work) {
  dispatch_after(dispatch_time(DISPATCH_TIME_NOW, seconds * NSEC_PER_SEC),
                 dispatch_get_main_queue(), ^{ work(); });
}

bool ApplicationPresent();
void RemoveIfApplicationDeleted();

// Tệp chứa mã đang chạy, theo vùng nhớ kernel đã ánh xạ từ binary lúc exec. Đổi tên hay xóa tệp
// trên đĩa không làm thay đổi giá trị này, nên không có khe hở giữa exec và lúc đọc.
std::optional<std::pair<std::uint32_t, std::uint64_t>> RunningBinary() {
  struct proc_regionwithpathinfo region{};
  const auto address = reinterpret_cast<std::uint64_t>(&_mh_execute_header);
  if (proc_pidinfo(getpid(), PROC_PIDREGIONPATHINFO, address, &region, sizeof(region)) !=
          static_cast<int>(sizeof(region)) ||
      region.prp_prinfo.pri_address > address)
    return std::nullopt;
  const auto& file = region.prp_vip.vip_vi.vi_stat;
  return std::make_pair(file.vst_dev, file.vst_ino);
}

// Mốc phiên bản của helper là phiên bản của chính binary đang chạy. Khi một bản cập nhật đã thay
// binary trên đĩa (qua helper này hoặc qua Installer trong lúc launchd đang chạy bản cũ theo
// WatchPaths), tiến trình cũ không được nhận phiên mới: client giữ một envelope cũ hơn bản vừa
// cài nhưng mới hơn helper cũ sẽ hạ cấp được ứng dụng.
bool Stale() {
  struct stat info{};
  return g_retired || !g_running_binary || lstat(kHelperBinary, &info) || !S_ISREG(info.st_mode) ||
         static_cast<std::uint32_t>(info.st_dev) != g_running_binary->first ||
         static_cast<std::uint64_t>(info.st_ino) != g_running_binary->second;
}

// Thoát tiến trình. Script cài xóa binary và plist mà không bootout được khi helper đang chạy (gói
// không khớp ứng dụng); job còn nạp mà không còn binary thì launchd giữ mọi kết nối mới chờ mãi,
// nên tiến trình đó tự bootout job trước khi thoát.
[[noreturn]] void ExitHelper() {
  struct stat info{};
  if (lstat(kHelperBinary, &info) != 0 && errno == ENOENT) {
    Log("The update helper binary was removed; unloading its job");
    Run("/bin/launchctl", {"bootout", std::string("system/") + kHelperLabel});
  }
  std::exit(0);
}

void ScheduleIdleExit() {
  const auto generation = ++g_idle_generation;
  After(kIdleSeconds, [generation] {
    if (generation != g_idle_generation || g_sessions != 0) return;
    // Ứng dụng có thể bị xóa trong lúc helper đang chạy. Kiểm lại trước khi thoát để việc tự gỡ
    // không phụ thuộc vào chuyện launchd có khởi động lại helper theo WatchPaths hay không.
    if (!ApplicationPresent()) {
      RemoveIfApplicationDeleted();
      ScheduleIdleExit();
      return;
    }
    // launchd giữ cổng Mach và khởi động lại helper khi có kết nối mới.
    ExitHelper();
  });
}

// Gửi xong mọi reply đang chờ rồi mới đóng kết nối, để client không mất reply cuối.
void CancelAfterSend(xpc_connection_t peer) {
  XpcObject held(xpc_retain(peer));
  xpc_connection_send_barrier(peer, ^{
    xpc_connection_cancel(static_cast<xpc_connection_t>(held.get()));
  });
}

bool NumberHasBits(CFDictionaryRef info, CFStringRef key, std::uint32_t bits) {
  const auto number = static_cast<CFNumberRef>(CFDictionaryGetValue(info, key));
  std::uint32_t value = 0;
  return number && CFGetTypeID(number) == CFNumberGetTypeID() &&
         CFNumberGetValue(number, kCFNumberSInt32Type, &value) && (value & bits) == bits;
}

// Client phải là crossdesk_updater ký Developer ID cùng team, bật hardened runtime, không bị
// debug và không có entitlement cho phép nạp mã lạ. Kiểm theo audit token của chính message
// nên tiến trình gửi không thể bị tráo sau khi kết nối.
bool ValidClient(xpc_object_t message) {
  CfRef<SecCodeRef> code;
  if (SecCodeCreateWithXPCMessage(message, kSecCSDefaultFlags, code.out()) != errSecSuccess)
    return false;
  CfRef<CFStringRef> text(
      CFStringCreateWithCString(nullptr, g_requirement.c_str(), kCFStringEncodingUTF8));
  CfRef<SecRequirementRef> requirement;
  if (!text.get() ||
      SecRequirementCreateWithString(text.get(), kSecCSDefaultFlags, requirement.out()) !=
          errSecSuccess ||
      SecCodeCheckValidity(code.get(), kSecCSDefaultFlags, requirement.get()) != errSecSuccess)
    return false;
  CfRef<CFDictionaryRef> info;
  if (SecCodeCopySigningInformation(
          reinterpret_cast<SecStaticCodeRef>(code.get()),
          kSecCSSigningInformation | kSecCSDynamicInformation | kSecCSRequirementInformation,
          info.out()) != errSecSuccess)
    return false;
  if (!NumberHasBits(info.get(), kSecCodeInfoFlags, kSecCodeSignatureRuntime) ||
      !NumberHasBits(info.get(), kSecCodeInfoStatus, kSecCodeStatusValid) ||
      NumberHasBits(info.get(), kSecCodeInfoStatus, kSecCodeStatusDebugged))
    return false;
  const auto entitlements =
      static_cast<CFDictionaryRef>(CFDictionaryGetValue(info.get(), kSecCodeInfoEntitlementsDict));
  if (!entitlements) return true;
  if (CFGetTypeID(entitlements) != CFDictionaryGetTypeID()) return false;
  for (const char* name : {"com.apple.security.get-task-allow",
                           "com.apple.security.cs.disable-library-validation",
                           "com.apple.security.cs.allow-dyld-environment-variables"}) {
    CfRef<CFStringRef> key(CFStringCreateWithCString(nullptr, name, kCFStringEncodingUTF8));
    if (!key.get() || CFDictionaryContainsKey(entitlements, key.get())) return false;
  }
  return true;
}

// Chép đúng `size` byte từ descriptor client gửi sang file mới trong thư mục riêng của root.
// Client có thể sửa file nguồn bất cứ lúc nào, nên mọi bước kiểm sau đó chỉ đọc bản sao.
void CopyDescriptor(int source, const fs::path& destination, std::uint64_t size) {
  ScopedFd target(
      open(destination.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600));
  if (target.get() < 0) throw std::runtime_error("Cannot stage the update package");
  std::vector<char> buffer(1 << 20);
  std::uint64_t offset = 0;
  while (offset < size) {
    const auto wanted =
        static_cast<std::size_t>(std::min<std::uint64_t>(buffer.size(), size - offset));
    const ssize_t count = pread(source, buffer.data(), wanted, static_cast<off_t>(offset));
    if (count < 0 && errno == EINTR) continue;
    if (count <= 0) throw std::runtime_error("The downloaded update package is incomplete");
    for (ssize_t written = 0; written < count;) {
      const ssize_t result = write(target.get(), buffer.data() + written,
                                   static_cast<std::size_t>(count - written));
      if (result < 0 && errno == EINTR) continue;
      if (result <= 0) throw std::runtime_error("Cannot stage the update package");
      written += result;
    }
    offset += static_cast<std::uint64_t>(count);
  }
}

class Session {
 public:
  enum class State { kWaiting, kPrepared, kClosed };

  State state() const { return state_; }

  void Prepare(xpc_object_t message) {
    if (state_ != State::kWaiting) throw std::runtime_error("Unexpected update helper request");
    const char* envelope = xpc_dictionary_get_string(message, "envelope");
    if (!envelope) throw std::runtime_error("Missing update envelope");
    // Envelope phải có chữ ký của kênh cập nhật và mới hơn chính helper, nên client không thể
    // yêu cầu cài bản cũ hơn hay một gói tùy ý.
    const auto artifact =
        VerifyEnvelope(envelope, PublicKey(), PlatformKey(kInstalledApplication), BuildVersion());
    ScopedFd source(xpc_dictionary_dup_fd(message, "package"));
    struct stat info{};
    if (source.get() < 0 || fstat(source.get(), &info) || !S_ISREG(info.st_mode) ||
        static_cast<std::uint64_t>(info.st_size) != artifact.size)
      throw std::runtime_error("The downloaded update package does not match the update feed");
    lock_.emplace(kInstalledApplication);
    stage_ = PrivateDirectory();
    struct stat directory{};
    if (lstat(stage_.c_str(), &directory) || !S_ISDIR(directory.st_mode) ||
        directory.st_uid != 0 || (directory.st_mode & 07777) != 0700)
      throw std::runtime_error("Cannot create private update directory");
    package_ = stage_ / artifact.filename;
    CopyDescriptor(source.get(), package_, artifact.size);
    VerifyPackage(package_, artifact);
    VerifyPackageSignature(package_, g_team);
    artifact_ = artifact;
    state_ = State::kPrepared;
  }

  InstallResult Commit() {
    if (state_ != State::kPrepared) throw std::runtime_error("Unexpected update helper request");
    // Giữ trạng thái kPrepared trong lúc cài; mọi hẹn giờ đều chạy trên main queue nên không
    // thể chen vào giữa chừng.
    try {
      WaitForApplicationExit(kInstalledApplication);
    } catch (const std::exception& error) {
      // CrossDesk còn mở trong phiên khác: chưa đụng gì vào bản đang cài.
      Log(std::string("Update not started: ") + error.what());
      Close();
      return InstallResult::kNotStarted;
    }
    // InstallPackage kiểm bản đang cài, giữ bản sao, cài rồi kiểm bản mới; bản mới không đạt thì
    // đưa bản cũ về. Gói có thể đã chạy postinstall và thay binary helper dù kết quả là gì.
    const auto result = InstallPackage(package_, kInstalledApplication, artifact_);
    g_retired = true;
    Close();
    return result;
  }

  void Close() {
    if (!stage_.empty()) {
      std::error_code ignored;
      fs::remove_all(stage_, ignored);
      stage_.clear();
    }
    lock_.reset();
    state_ = State::kClosed;
  }

  // Trả về true đúng một lần khi phiên kết thúc, để bộ đếm phiên không bị giảm hai lần.
  bool Finish() {
    Close();
    if (finished_) return false;
    finished_ = true;
    return true;
  }

 private:
  State state_ = State::kWaiting;
  std::optional<MaintenanceLock> lock_;
  fs::path stage_;
  fs::path package_;
  Artifact artifact_;
  bool finished_ = false;
};

void HandleMessage(const std::shared_ptr<Session>& session, xpc_connection_t peer,
                   xpc_object_t message) {
  XpcObject reply(xpc_dictionary_create_reply(message));
  if (!reply.get()) {
    session->Close();
    xpc_connection_cancel(peer);
    return;
  }
  if (!ValidClient(message)) {
    Log("Rejected an update request from a client with an invalid code signature");
    session->Close();
    xpc_connection_cancel(peer);
    return;
  }
  if (xpc_dictionary_get_int64(message, "protocol") != kHelperProtocol) {
    xpc_dictionary_set_string(reply.get(), "status", "unsupported");
    xpc_connection_send_message(peer, reply.get());
    session->Close();
    CancelAfterSend(peer);
    return;
  }
  const char* value = xpc_dictionary_get_string(message, "operation");
  const std::string operation = value ? value : "";
  // Tiến trình cũ trả unsupported để client bỏ qua helper này (client mới thử đường cập nhật bằng
  // quyền người dùng, client từ v1.7.10-2 trở về trước dùng osascript), và thoát khi hết phiên để
  // lần kết nối sau launchd chạy binary mới.
  if (operation == "prepare" && Stale()) {
    Log("The update helper binary was replaced; this process no longer accepts updates");
    xpc_dictionary_set_string(reply.get(), "status", "unsupported");
    xpc_connection_send_message(peer, reply.get());
    session->Close();
    CancelAfterSend(peer);
    return;
  }
  try {
    if (operation == "commit" && Stale())
      throw std::runtime_error("The update helper was replaced before installation");
    if (operation == "prepare") {
      session->Prepare(message);
      xpc_dictionary_set_string(reply.get(), "status", "ready");
      xpc_connection_send_message(peer, reply.get());
      XpcObject held(xpc_retain(peer));
      std::weak_ptr<Session> weak = session;
      After(kPreparedSeconds, [weak, held] {
        const auto current = weak.lock();
        if (current && current->state() == Session::State::kPrepared) {
          Log("Update was not committed in time");
          current->Close();
          xpc_connection_cancel(static_cast<xpc_connection_t>(held.get()));
        }
      });
      return;
    }
    if (operation == "commit") {
      const auto result = session->Commit();
      // Client cũ chỉ hiểu "installed"; client mới đọc thêm "result" để biết bản đang cài còn
      // dùng được hay không khi cài hỏng.
      xpc_dictionary_set_string(reply.get(), "status",
                                result == InstallResult::kInstalled ? "installed" : "failed");
      xpc_dictionary_set_int64(reply.get(), "result", static_cast<std::int64_t>(result));
      if (result != InstallResult::kInstalled) {
        Log("Update helper finished without installing (result " +
            std::to_string(static_cast<int>(result)) + ")");
        xpc_dictionary_set_string(reply.get(), "error", "The macOS installer could not install the update");
      }
      xpc_connection_send_message(peer, reply.get());
      CancelAfterSend(peer);
      return;
    }
    throw std::runtime_error("Unexpected update helper request");
  } catch (const std::exception& error) {
    session->Close();
    Log(std::string("Update helper refused a request: ") + error.what());
    xpc_dictionary_set_string(reply.get(), "status", operation == "commit" ? "failed" : "rejected");
    xpc_dictionary_set_string(reply.get(), "error", error.what());
    xpc_connection_send_message(peer, reply.get());
    CancelAfterSend(peer);
  }
}

void Accept(xpc_connection_t peer) {
  auto session = std::make_shared<Session>();
  ++g_sessions;
  ++g_idle_generation;
  xpc_connection_set_target_queue(peer, dispatch_get_main_queue());
  xpc_connection_set_event_handler(peer, ^(xpc_object_t event) {
    if (xpc_get_type(event) == XPC_TYPE_DICTIONARY) {
      HandleMessage(session, peer, event);
      return;
    }
    // Mọi lỗi đều kết thúc phiên: dọn bản sao, nhả khóa và đóng kết nối.
    if (event != XPC_ERROR_CONNECTION_INVALID) {
      session->Close();
      xpc_connection_cancel(peer);
      return;
    }
    if (!session->Finish() || --g_sessions != 0) return;
    // Ứng dụng đã bị xóa thì đi đường hẹn giờ như thường để helper vẫn tự gỡ: thoát ngay ở đây
    // thì launchd không chạy lại helper, vì WatchPaths đã báo thay đổi lúc tiến trình này còn sống.
    if (Stale() && ApplicationPresent()) ExitHelper();
    ScheduleIdleExit();
  });
  xpc_connection_resume(peer);
  XpcObject held(xpc_retain(peer));
  std::weak_ptr<Session> weak = session;
  After(kAcceptSeconds, [weak, held] {
    const auto current = weak.lock();
    if (current && current->state() == Session::State::kWaiting) {
      current->Close();
      xpc_connection_cancel(static_cast<xpc_connection_t>(held.get()));
    }
  });
}

bool ApplicationPresent() {
  struct stat info{};
  return lstat(kApplicationBundle, &info) == 0 || errno != ENOENT;
}

// launchd khởi động helper khi /Applications/CrossDesk.app thay đổi. Nếu ứng dụng đã bị xóa
// hẳn và không có phiên cập nhật nào đang chạy, helper tự gỡ plist, binary rồi tự dừng. Trình gỡ
// cài (/Library/PrivilegedHelperTools/cn.crossdesk.app.uninstall) được giữ lại, vì chỉ nó dọn
// được mục tự khởi động của từng người dùng và biên nhận gói; nó tự xóa khi người dùng chạy nó.
void RemoveIfApplicationDeleted() {
  if (ApplicationPresent()) return;
  After(kRemovalSeconds, [] {
    try {
      if (ApplicationPresent() || MaintenanceActive(kInstalledApplication) || g_sessions) return;
    } catch (const std::exception&) {
      return;
    }
    Log("CrossDesk was removed; uninstalling the update helper");
    std::error_code ignored;
    fs::remove(kHelperPlist, ignored);
    fs::remove(kHelperBinary, ignored);
    Run("/bin/launchctl", {"bootout", std::string("system/") + kHelperLabel});
    std::exit(0);
  });
}
}  // namespace
}  // namespace crossdesk::updater::macos

int main() {
  using namespace crossdesk::updater::macos;
  if (getuid() != 0 || geteuid() != 0 || getppid() != 1) {
    Log("The update helper must be started by launchd as root");
    return 1;
  }
  umask(077);
  g_running_binary = RunningBinary();
  if (!g_running_binary) Log("Cannot identify the running update helper binary");
  g_team = CurrentTeamIdentifier();
  if (g_team.empty()) {
    Log("The update helper is not signed with a Developer ID certificate");
    return 1;
  }
  try {
    g_requirement = DeveloperIdRequirement(kUpdaterIdentifier, g_team);
  } catch (const std::exception& error) {
    Log(error.what());
    return 1;
  }
  xpc_connection_t listener = xpc_connection_create_mach_service(
      kHelperLabel, dispatch_get_main_queue(), XPC_CONNECTION_MACH_SERVICE_LISTENER);
  if (!listener) {
    Log("Cannot listen for update requests");
    return 1;
  }
  // Yêu cầu kết nối từ tiến trình không thỏa requirement bị XPC bỏ trước khi tới handler.
  // Mỗi message vẫn được kiểm lại theo audit token trong ValidClient.
  if (xpc_connection_set_peer_code_signing_requirement(listener, g_requirement.c_str()) != 0) {
    Log("Cannot apply the update client requirement");
    return 1;
  }
  xpc_connection_set_event_handler(listener, ^(xpc_object_t event) {
    if (xpc_get_type(event) == XPC_TYPE_CONNECTION) Accept(static_cast<xpc_connection_t>(event));
  });
  xpc_connection_resume(listener);
  RemoveIfApplicationDeleted();
  ScheduleIdleExit();
  dispatch_main();
}
