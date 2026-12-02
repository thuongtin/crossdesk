#include "platform/macos/updater/privileged_helper.h"

#include "updater/update_core.h"
#include "updater/update_platform.h"

#include <Security/Security.h>
#include <fcntl.h>
#include <os/log.h>
#include <unistd.h>
#include <xpc/xpc.h>

#include <nlohmann/json.hpp>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <utility>

namespace crossdesk::updater::macos {
namespace {
// Chuỗi Developer ID: chứng chỉ trung gian Developer ID của Apple và chứng chỉ lá loại
// Developer ID Application. Hai OID này là định nghĩa công khai của Apple, không phải bí mật.
constexpr const char* kDeveloperIdApplication =
    "certificate 1[field.1.2.840.113635.100.6.2.6] exists and "
    "certificate leaf[field.1.2.840.113635.100.6.1.13] exists";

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

// Giữ một tham chiếu tới đối tượng XPC. Blocks chép đối tượng C++ bằng copy constructor,
// nên bắt biến kiểu này trong block sẽ giữ đối tượng sống tới khi block bị hủy.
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

bool SatisfiesRequirement(SecCodeRef code, const std::string& text) {
  CfRef<CFStringRef> string(CFStringCreateWithCString(nullptr, text.c_str(), kCFStringEncodingUTF8));
  CfRef<SecRequirementRef> requirement;
  return string.get() &&
         SecRequirementCreateWithString(string.get(), kSecCSDefaultFlags, requirement.out()) ==
             errSecSuccess &&
         SecCodeCheckValidity(code, kSecCSDefaultFlags, requirement.get()) == errSecSuccess;
}

// Reply đến sau khi người gửi đã thôi chờ vẫn được giải phóng cùng đối tượng này.
struct PendingReply {
  std::mutex mutex;
  std::condition_variable arrived;
  xpc_object_t reply = nullptr;
  ~PendingReply() { if (reply) xpc_release(reply); }
};

// Không có reply mà helper cũng không giữ khóa bảo trì trong chừng này thì coi như helper không
// làm việc. Helper chỉ sao chép và kiểm gói, vài giây là xong; 60 giây là hạn rộng cho máy chậm.
constexpr auto kPrepareStall = std::chrono::seconds(60);
// Hạn tuyệt đối cho `prepare`, dưới hạn 5 phút mà GUI chờ trạng thái sẵn sàng.
constexpr auto kPrepareLimit = std::chrono::minutes(4);

// Gửi `prepare` và chờ reply. Job helper còn nạp mà binary đã bị xóa thì launchd giữ message chờ
// mãi, nên không được dùng bản gửi đồng bộ không có hạn. Helper giữ khóa bảo trì suốt lúc sao
// chép và kiểm gói, nên khi khóa còn được giữ thì hạn kPrepareStall được tính lại. Trả đối tượng
// rỗng khi hết hạn đó lúc khóa đã nhả, để client quay về osascript; khi còn giữ khóa thì đường
// osascript cũng không lấy được khóa, nên tới kPrepareLimit thì báo lỗi thay vì hỏi mật khẩu.
XpcObject AwaitPrepare(xpc_connection_t peer, xpc_object_t message, const fs::path& job) {
  auto pending = std::make_shared<PendingReply>();
  xpc_connection_send_message_with_reply(
      peer, message, dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^(xpc_object_t reply) {
        std::lock_guard<std::mutex> lock(pending->mutex);
        pending->reply = xpc_retain(reply);
        pending->arrived.notify_all();
      });
  const auto start = std::chrono::steady_clock::now();
  auto progress = start;
  std::unique_lock<std::mutex> lock(pending->mutex);
  while (!pending->arrived.wait_for(lock, std::chrono::seconds(1),
                                    [&] { return pending->reply != nullptr; })) {
    lock.unlock();
    if (fs::exists(job / "cancel"))
      throw std::runtime_error("Update cancelled before application exit");
    const auto now = std::chrono::steady_clock::now();
    if (MaintenanceActive(kInstalledApplication)) progress = now;
    if (now - start >= kPrepareLimit)
      throw std::runtime_error("The update helper did not finish preparing the update");
    if (now - progress >= kPrepareStall) return XpcObject();
    lock.lock();
  }
  return XpcObject(std::exchange(pending->reply, nullptr));
}

std::string ReplyString(xpc_object_t reply, const char* key) {
  const char* value = xpc_dictionary_get_string(reply, key);
  return value ? value : "";
}

// Ghi lý do không dùng được helper vào unified log rồi báo cho RunElevated quay về hộp thoại mật
// khẩu. Thiếu dòng này thì không phân biệt được helper chưa cài, bị tắt trong Login Items hay bị
// trình dọn dẹp gỡ plist. Xem bằng:
// /usr/bin/log show --predicate 'subsystem == "cn.crossdesk.app.updater"' --info
std::nullopt_t FallBackToPassword(const std::string& reason, const std::string& detail = {}) {
  static const os_log_t updater_log = os_log_create("cn.crossdesk.app.updater", "helper");
  const auto message = detail.empty() ? reason : reason + " (" + detail + ")";
  os_log_error(updater_log, "Update helper unavailable, falling back to the administrator prompt: %{public}s",
               message.c_str());
  return std::nullopt;
}

// Mô tả lỗi XPC, ví dụ "Connection invalid" khi launchd không có job nào mang label của helper.
std::string XpcErrorDescription(xpc_object_t object) {
  if (!object || xpc_get_type(object) != XPC_TYPE_ERROR) return {};
  return ReplyString(object, XPC_ERROR_KEY_DESCRIPTION);
}
}  // namespace

bool IsTeamIdentifier(const std::string& value) {
  if (value.size() != 10) return false;
  for (const char c : value)
    if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) return false;
  return true;
}

std::string DeveloperIdRequirement(const std::string& identifier, const std::string& team) {
  if (!IsTeamIdentifier(team) || identifier.empty() ||
      identifier.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789.-") != std::string::npos)
    throw std::invalid_argument("Invalid code signing requirement input");
  return "anchor apple generic and identifier \"" + identifier +
         "\" and certificate leaf[subject.OU] = \"" + team + "\" and " + kDeveloperIdApplication;
}

std::string CurrentTeamIdentifier() {
  CfRef<SecCodeRef> self;
  if (SecCodeCopySelf(kSecCSDefaultFlags, self.out()) != errSecSuccess) return {};
  // Chỉ tin dữ liệu chữ ký sau khi chữ ký Developer ID của chính tiến trình còn hợp lệ.
  if (!SatisfiesRequirement(self.get(), std::string("anchor apple generic and ") +
                                            kDeveloperIdApplication))
    return {};
  CfRef<CFDictionaryRef> info;
  if (SecCodeCopySigningInformation(reinterpret_cast<SecStaticCodeRef>(self.get()),
                                    kSecCSSigningInformation, info.out()) != errSecSuccess)
    return {};
  const auto team = static_cast<CFStringRef>(
      CFDictionaryGetValue(info.get(), kSecCodeInfoTeamIdentifier));
  if (!team || CFGetTypeID(team) != CFStringGetTypeID()) return {};
  char buffer[32]{};
  if (!CFStringGetCString(team, buffer, sizeof(buffer), kCFStringEncodingUTF8)) return {};
  const std::string value(buffer);
  // Team trong CodeDirectory phải trùng OU của chứng chỉ lá đã được kiểm ở trên.
  if (!IsTeamIdentifier(value) ||
      !SatisfiesRequirement(self.get(), "anchor apple generic and certificate leaf[subject.OU] = \"" +
                                            value + "\" and " + kDeveloperIdApplication))
    return {};
  return value;
}

std::optional<int> InstallWithHelper(const fs::path& job) {
  const auto team = CurrentTeamIdentifier();
  if (team.empty()) return FallBackToPassword("the updater has no valid Developer ID signature");
  const auto request = nlohmann::json::parse(ReadText(job / "request.json"));
  const auto envelope = request.at("envelope").get<std::string>();
  const auto artifact = VerifyEnvelope(envelope, PublicKey(), PlatformKey(kInstalledApplication),
                                       BuildVersion());

  // Helper đọc gói qua file descriptor này, sao chép vào thư mục riêng của root rồi mới kiểm.
  // Nó không bao giờ mở đường dẫn trong thư mục job mà người dùng ghi được.
  ScopedFd package(open((job / artifact.filename).c_str(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC));
  if (package.get() < 0) throw std::runtime_error("Cannot open the downloaded update package");

  const xpc_connection_t peer = xpc_connection_create_mach_service(
      kHelperLabel, nullptr, XPC_CONNECTION_MACH_SERVICE_PRIVILEGED);
  if (!peer) return FallBackToPassword("cannot create the helper connection");
  XpcObject connection(peer);
  auto broken = std::make_shared<std::atomic<bool>>(false);
  xpc_connection_set_event_handler(peer, ^(xpc_object_t event) {
    if (xpc_get_type(event) == XPC_TYPE_ERROR) broken->store(true);
  });
  // Requirement phải đặt trước khi resume. Kết nối luôn được resume rồi cancel, kể cả khi đặt
  // requirement thất bại, vì XPC không cho giải phóng một kết nối còn treo.
  const bool pinned = xpc_connection_set_peer_code_signing_requirement(
                          peer, DeveloperIdRequirement(kHelperLabel, team).c_str()) == 0;
  xpc_connection_resume(peer);
  struct CancelOnExit {
    xpc_connection_t value;
    ~CancelOnExit() { xpc_connection_cancel(value); }
  } cancel_on_exit{peer};
  if (!pinned) return FallBackToPassword("cannot pin the helper code signing requirement");

  XpcObject prepare(xpc_dictionary_create(nullptr, nullptr, 0));
  xpc_dictionary_set_int64(prepare.get(), "protocol", kHelperProtocol);
  xpc_dictionary_set_string(prepare.get(), "operation", "prepare");
  xpc_dictionary_set_string(prepare.get(), "envelope", envelope.c_str());
  xpc_dictionary_set_fd(prepare.get(), "package", package.get());
  XpcObject prepared(AwaitPrepare(peer, prepare.get(), job));
  // Lỗi kết nối hay hết hạn nghĩa là helper chưa cài, bị tắt trong Login Items, plist của nó trong
  // /Library/LaunchDaemons bị trình dọn dẹp như Mole xóa, chữ ký helper không khớp, launchd không
  // chạy được nó hoặc nó dừng giữa chừng. Chưa có gì được cài nên quay về đường osascript.
  if (!prepared.get())
    return FallBackToPassword("the helper did not answer the prepare request in time");
  if (xpc_get_type(prepared.get()) != XPC_TYPE_DICTIONARY)
    return FallBackToPassword("the helper connection failed; its launchd job may be missing or disabled",
                              XpcErrorDescription(prepared.get()));
  const auto status = ReplyString(prepared.get(), "status");
  if (status == "unsupported")
    return FallBackToPassword("the helper does not support this request",
                              ReplyString(prepared.get(), "error"));
  if (status != "ready")
    throw std::runtime_error("The update helper rejected the update: " +
                             ReplyString(prepared.get(), "error"));

  // Từ đây giống tiến trình root của đường osascript: báo sẵn sàng bằng một thư mục rỗng,
  // chờ trình điều phối giữ xong khóa phiên rồi mới cho helper cài.
  if (!fs::create_directory(job / "ready"))
    throw std::runtime_error("Update readiness was already published");
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(120);
  while (!fs::exists(job / "coordinator-ready")) {
    if (fs::exists(job / "cancel"))
      throw std::runtime_error("Update cancelled before application exit");
    if (broken->load()) throw std::runtime_error("The update helper stopped before installation");
    if (std::chrono::steady_clock::now() >= deadline)
      throw std::runtime_error("Application did not confirm update installation");
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }
  if (!fs::exists(job / "commit")) throw std::runtime_error("Application did not commit the update");

  XpcObject commit(xpc_dictionary_create(nullptr, nullptr, 0));
  xpc_dictionary_set_int64(commit.get(), "protocol", kHelperProtocol);
  xpc_dictionary_set_string(commit.get(), "operation", "commit");
  XpcObject installed(xpc_connection_send_message_with_reply_sync(peer, commit.get()));
  if (xpc_get_type(installed.get()) != XPC_TYPE_DICTIONARY)
    throw std::runtime_error("The update helper stopped during installation");
  if (ReplyString(installed.get(), "status") != "installed")
    throw std::runtime_error("The update helper could not install the update: " +
                             ReplyString(installed.get(), "error"));
  return 0;
}
}  // namespace crossdesk::updater::macos
