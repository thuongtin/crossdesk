#include "platform/macos/updater/bundle_install.h"

#include "platform/macos/updater/cf_ref.h"
#include "platform/macos/updater/privileged_helper.h"
#include "updater/launch_check.h"

#include <CommonCrypto/CommonDigest.h>
#include <Security/Security.h>
#include <fcntl.h>
#include <libproc.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <sys/attr.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <optional>
#include <thread>
#include <vector>

extern char** environ;

namespace crossdesk::updater::macos {
namespace {
using Clock = std::chrono::steady_clock;

// Công cụ hệ thống (pkgutil, ditto, codesign) có thể chậm với bundle vài trăm MB trên máy cũ.
constexpr auto kToolTimeout = std::chrono::minutes(4);
constexpr std::size_t kOutputLimit = 64 * 1024;

struct ProcessResult {
  int status = -1;
  bool timed_out = false;
  std::string output;
  bool succeeded() const { return !timed_out && WIFEXITED(status) && WEXITSTATUS(status) == 0; }
};

class ScopedFd {
 public:
  explicit ScopedFd(int value = -1) : value_(value) {}
  ~ScopedFd() { reset(); }
  ScopedFd(const ScopedFd&) = delete;
  ScopedFd& operator=(const ScopedFd&) = delete;
  int get() const { return value_; }
  int release() {
    const int value = value_;
    value_ = -1;
    return value;
  }
  void reset() {
    if (value_ >= 0) close(value_);
    value_ = -1;
  }

 private:
  int value_;
};

// Chạy chương trình trong nhóm tiến trình riêng, stdin nối /dev/null, chỉ giữ stdout (và stderr
// khi merge_stderr) qua một pipe. Mọi descriptor khác bị đóng nhờ POSIX_SPAWN_CLOEXEC_DEFAULT.
// Hết hạn thì giết cả nhóm để tiến trình con của nó không sống sót.
ProcessResult Spawn(const fs::path& program, const std::vector<std::string>& arguments,
                    std::chrono::milliseconds timeout, bool merge_stderr) {
  int fds[2];
  if (pipe(fds) != 0) throw std::runtime_error("Cannot create a pipe");
  ScopedFd reader(fds[0]);
  ScopedFd writer(fds[1]);

  posix_spawn_file_actions_t actions;
  posix_spawn_file_actions_init(&actions);
  posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
  posix_spawn_file_actions_adddup2(&actions, writer.get(), STDOUT_FILENO);
  if (merge_stderr)
    posix_spawn_file_actions_adddup2(&actions, writer.get(), STDERR_FILENO);
  else
    posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
  posix_spawnattr_t attributes;
  posix_spawnattr_init(&attributes);
  sigset_t defaults;
  sigfillset(&defaults);
  sigset_t empty;
  sigemptyset(&empty);
  posix_spawnattr_setsigdefault(&attributes, &defaults);
  posix_spawnattr_setsigmask(&attributes, &empty);
  posix_spawnattr_setpgroup(&attributes, 0);
  posix_spawnattr_setflags(&attributes, POSIX_SPAWN_CLOEXEC_DEFAULT | POSIX_SPAWN_SETSIGDEF |
                                            POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETPGROUP);

  std::vector<std::string> storage{program.string()};
  storage.insert(storage.end(), arguments.begin(), arguments.end());
  std::vector<char*> argv;
  for (auto& item : storage) argv.push_back(item.data());
  argv.push_back(nullptr);
  pid_t pid = 0;
  const int spawned = posix_spawn(&pid, program.c_str(), &actions, &attributes, argv.data(), environ);
  posix_spawn_file_actions_destroy(&actions);
  posix_spawnattr_destroy(&attributes);
  if (spawned != 0)
    throw std::runtime_error("Cannot start " + program.string() + ": " + std::strerror(spawned));
  writer.reset();

  ProcessResult result;
  const auto deadline = Clock::now() + timeout;
  char buffer[4096];
  while (true) {
    const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now());
    if (left.count() <= 0) {
      result.timed_out = true;
      kill(-pid, SIGKILL);
      kill(pid, SIGKILL);
      break;
    }
    pollfd item{reader.get(), POLLIN, 0};
    const int ready = poll(&item, 1, static_cast<int>(std::min<long long>(left.count(), 1000)));
    if (ready < 0 && errno != EINTR) break;
    if (ready <= 0) continue;
    const ssize_t count = read(reader.get(), buffer, sizeof(buffer));
    if (count < 0 && errno == EINTR) continue;
    if (count <= 0) break;
    if (result.output.size() < kOutputLimit)
      result.output.append(buffer, std::min<std::size_t>(count, kOutputLimit - result.output.size()));
  }
  while (waitpid(pid, &result.status, 0) < 0 && errno == EINTR) {}
  return result;
}

std::string FirstLine(const std::string& text) {
  const auto end = text.find_first_of("\r\n");
  return end == std::string::npos ? text : text.substr(0, end);
}

std::string Lowercase(std::string value) {
  for (auto& c : value)
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  return value;
}

[[noreturn]] void Fail(BundleFailure failure, const std::string& message) {
  throw BundleInstallError(failure, message);
}

// Mã ký của bundle trên đĩa, chưa kiểm hợp lệ. Người gọi giữ kết quả trong CfRef.
SecStaticCodeRef StaticCode(const fs::path& bundle) {
  const auto& text = bundle.native();
  CfRef<CFURLRef> url(CFURLCreateFromFileSystemRepresentation(
      nullptr, reinterpret_cast<const UInt8*>(text.c_str()), static_cast<CFIndex>(text.size()), true));
  SecStaticCodeRef code = nullptr;
  if (url.get() && SecStaticCodeCreateWithPath(url.get(), kSecCSDefaultFlags, &code) != errSecSuccess)
    code = nullptr;
  return code;
}

// Kiểm đầy đủ như codesign --verify --strict --deep, cộng thêm requirement cho trước.
bool StaticSatisfies(SecStaticCodeRef code, const std::string& text) {
  CfRef<CFStringRef> string(CFStringCreateWithCString(nullptr, text.c_str(), kCFStringEncodingUTF8));
  CfRef<SecRequirementRef> requirement;
  const SecCSFlags flags = kSecCSCheckAllArchitectures | kSecCSCheckNestedCode | kSecCSStrictValidate;
  return string.get() &&
         SecRequirementCreateWithString(string.get(), kSecCSDefaultFlags, requirement.out()) ==
             errSecSuccess &&
         SecStaticCodeCheckValidity(code, flags, requirement.get()) == errSecSuccess;
}

std::string InfoString(SecStaticCodeRef code, CFStringRef key, SecCSFlags flags) {
  CfRef<CFDictionaryRef> info;
  if (SecCodeCopySigningInformation(code, flags, info.out()) != errSecSuccess || !info.get())
    return {};
  const auto value = static_cast<CFStringRef>(CFDictionaryGetValue(info.get(), key));
  if (!value || CFGetTypeID(value) != CFStringGetTypeID()) return {};
  char buffer[256]{};
  if (!CFStringGetCString(value, buffer, sizeof(buffer), kCFStringEncodingUTF8)) return {};
  return buffer;
}

fs::path MakeStagingRoot(const fs::path& bundle) {
  auto pattern = (bundle.parent_path() / (std::string(kStagingPrefix) + "XXXXXX")).string();
  if (!mkdtemp(pattern.data()))
    Fail(BundleFailure::kNotWritable, "Cannot create a staging folder next to " + bundle.string() +
                                          ": " + std::strerror(errno));
  return pattern;
}

// Gói .pkg của CrossDesk là product archive: payload của app nằm ở <gói con>/Payload/<bundle>.
// Gói thành phần đơn thì nằm ở Payload/<bundle>. Phải có đúng một bundle trùng tên.
fs::path FindPayloadBundle(const fs::path& expanded, const fs::path& name) {
  std::vector<fs::path> found;
  const auto consider = [&](const fs::path& candidate) {
    std::error_code error;
    const auto status = fs::symlink_status(candidate, error);
    if (!error && fs::is_directory(status)) found.push_back(candidate);
  };
  consider(expanded / "Payload" / name);
  std::error_code error;
  for (const auto& entry : fs::directory_iterator(expanded, error)) {
    if (!entry.is_symlink() && entry.is_directory()) consider(entry.path() / "Payload" / name);
  }
  if (found.size() != 1)
    Fail(BundleFailure::kPackageLayout,
         "The update package does not contain exactly one " + name.string());
  return found.front();
}

void RemoveTree(const fs::path& path) {
  std::error_code ignored;
  fs::remove_all(path, ignored);
}

// Xoá thư mục tạm khi chuẩn bị thất bại giữa chừng.
class StagingGuard {
 public:
  explicit StagingGuard(fs::path root) : root_(std::move(root)) {}
  ~StagingGuard() { if (!root_.empty()) RemoveTree(root_); }
  StagingGuard(const StagingGuard&) = delete;
  StagingGuard& operator=(const StagingGuard&) = delete;
  void release() { root_.clear(); }

 private:
  fs::path root_;
};
}  // namespace

std::string InstallBlocker(const fs::path& bundle) {
  const auto parent = bundle.parent_path();
  struct stat parent_info {};
  struct stat bundle_info {};
  if (lstat(parent.c_str(), &parent_info) != 0 || access(parent.c_str(), W_OK) != 0)
    return parent.string();
  // Không đổi chỗ nguyên tử được thì không cập nhật tại chỗ: dời bản cũ đi rồi mới đưa bản mới vào
  // sẽ để đường cài trống, và máy tắt đúng lúc đó thì CrossDesk biến mất.
  if (!SupportsAtomicSwap(parent)) return parent.string() + " (no atomic folder swap on this volume)";
  if (lstat(bundle.c_str(), &bundle_info) != 0 || !S_ISDIR(bundle_info.st_mode))
    return bundle.string();
  // Trong thư mục có sticky bit, chỉ chủ sở hữu của mục hoặc của thư mục mới đổi tên được.
  if ((parent_info.st_mode & S_ISVTX) && bundle_info.st_uid != geteuid() &&
      parent_info.st_uid != geteuid())
    return bundle.string();
  // Chuyển một thư mục sang thư mục cha khác cần quyền ghi trên chính nó; xoá bản cũ sau này cần
  // quyền ghi trên mọi thư mục con. Cờ immutable hay append-only chặn cả hai.
  const auto blocked = [](const fs::path& path, const struct stat& info) {
    if (info.st_flags & (UF_IMMUTABLE | SF_IMMUTABLE | UF_APPEND | SF_APPEND)) return true;
    return S_ISDIR(info.st_mode) && access(path.c_str(), W_OK) != 0;
  };
  if (blocked(bundle, bundle_info)) return bundle.string();
  std::error_code error;
  for (fs::recursive_directory_iterator it(bundle, error), end; !error && it != end;
       it.increment(error)) {
    struct stat info {};
    if (lstat(it->path().c_str(), &info) != 0 || blocked(it->path(), info))
      return it->path().string();
  }
  return error ? bundle.string() : std::string();
}

bool SupportsAtomicSwap(const fs::path& directory) {
  struct attrlist request {};
  request.bitmapcount = ATTR_BIT_MAP_COUNT;
  request.volattr = ATTR_VOL_INFO | ATTR_VOL_CAPABILITIES;
  struct {
    u_int32_t length;
    vol_capabilities_attr_t capabilities;
  } __attribute__((aligned(4), packed)) reply {};
  if (getattrlist(directory.c_str(), &request, &reply, sizeof(reply), 0) != 0) return false;
  // HFS+ không khai báo bit này (valid = 0) và từ chối RENAME_SWAP, nên phải đòi cả hai mặt nạ.
  const auto valid = reply.capabilities.valid[VOL_CAPABILITIES_INTERFACES];
  const auto supported = reply.capabilities.capabilities[VOL_CAPABILITIES_INTERFACES];
  return (valid & supported & VOL_CAP_INT_RENAME_SWAP) != 0;
}

fs::path SwapLockPath(const fs::path& bundle) {
  return bundle.parent_path() / ("." + bundle.filename().string() + ".update-lock");
}

SwapLock::SwapLock(const fs::path& bundle, std::chrono::milliseconds wait) : path_(SwapLockPath(bundle)) {
  const auto deadline = Clock::now() + wait;
  while (true) {
    // Mở chỉ đọc vẫn flock được, nên tệp do người dùng khác để lại không chặn ta.
    ScopedFd fd(open(path_.c_str(), O_RDONLY | O_CREAT | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC, 0644));
    struct stat opened {};
    if (fd.get() < 0 || fstat(fd.get(), &opened) != 0 || !S_ISREG(opened.st_mode))
      Fail(BundleFailure::kSwapFailed, "Cannot open the update lock " + path_.string());
    // umask 077 của người tạo sẽ khiến người dùng khác không mở được tệp để hỏi khoá, và lần mở
    // CrossDesk của họ không thấy lần cập nhật này. Chỉ chủ tệp đổi được quyền.
    if (opened.st_uid == geteuid() && (opened.st_mode & 0777) != 0644) fchmod(fd.get(), 0644);
    if (flock(fd.get(), LOCK_EX | LOCK_NB) == 0) {
      // Lần cập nhật trước có thể đã xoá tệp sau khi ta mở nó: chỉ nhận khoá trên đúng tệp đang
      // mang tên này, nếu không thì mở lại.
      struct stat current {};
      if (lstat(path_.c_str(), &current) == 0 && current.st_dev == opened.st_dev &&
          current.st_ino == opened.st_ino) {
        fd_ = fd.release();
        return;
      }
      continue;
    }
    if (errno != EWOULDBLOCK || Clock::now() >= deadline)
      Fail(BundleFailure::kSwapFailed, "Another CrossDesk update is replacing " + bundle.string());
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  }
}

SwapLock::~SwapLock() {
  if (fd_ < 0) return;
  // Xoá trước khi nhả: ai mở được tên này sau đó đều gặp tệp mới hoặc không gặp gì.
  unlink(path_.c_str());
  close(fd_);
}

bool SwapLockHeld(const fs::path& bundle) {
  // O_NONBLOCK: một FIFO đặt sẵn ở tên này không làm lần mở app bị treo.
  ScopedFd fd(open(SwapLockPath(bundle).c_str(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC));
  struct stat info {};
  if (fd.get() < 0 || fstat(fd.get(), &info) != 0 || !S_ISREG(info.st_mode)) return false;
  if (flock(fd.get(), LOCK_SH | LOCK_NB) == 0) return false;
  return errno == EWOULDBLOCK;
}

bool SwapInProgress(const fs::path& executable) {
  const auto macos = executable.parent_path();
  const auto contents = macos.parent_path();
  const auto bundle = contents.parent_path();
  if (macos.filename() != "MacOS" || contents.filename() != "Contents" || bundle.extension() != ".app")
    return false;
  return SwapLockHeld(bundle);
}

std::string FileSha256(const fs::path& file) {
  std::ifstream input(file, std::ios::binary);
  if (!input) throw std::runtime_error("Cannot read " + file.string());
  CC_SHA256_CTX context;
  CC_SHA256_Init(&context);
  std::vector<char> buffer(1 << 20);
  while (input) {
    input.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
    if (input.gcount() > 0)
      CC_SHA256_Update(&context, buffer.data(), static_cast<CC_LONG>(input.gcount()));
  }
  if (input.bad()) throw std::runtime_error("Cannot read " + file.string());
  unsigned char digest[CC_SHA256_DIGEST_LENGTH];
  CC_SHA256_Final(digest, &context);
  std::string hex;
  char pair[3];
  for (const auto byte : digest) {
    std::snprintf(pair, sizeof(pair), "%02x", byte);
    hex += pair;
  }
  return hex;
}

std::string SignedTeam(const fs::path& bundle) {
  const CfRef<SecStaticCodeRef> code(StaticCode(bundle));
  // Chỉ đọc team sau khi toàn bộ chữ ký (mọi kiến trúc, mã lồng nhau, chế độ strict) hợp lệ và
  // chuỗi chứng chỉ là Developer ID của Apple.
  if (!code.get() ||
      !StaticSatisfies(code.get(), std::string("anchor apple generic and ") + kDeveloperIdApplication))
    return {};
  const auto team = InfoString(code.get(), kSecCodeInfoTeamIdentifier, kSecCSSigningInformation);
  // Team trong CodeDirectory phải trùng OU của chứng chỉ lá.
  if (!IsTeamIdentifier(team) ||
      !StaticSatisfies(code.get(), "anchor apple generic and certificate leaf[subject.OU] = \"" +
                                       team + "\" and " + kDeveloperIdApplication))
    return {};
  return team;
}

std::string SigningIdentifier(const fs::path& bundle) {
  const CfRef<SecStaticCodeRef> code(StaticCode(bundle));
  return code.get() ? InfoString(code.get(), kSecCodeInfoIdentifier, kSecCSSigningInformation)
                    : std::string();
}

bool RunLaunchCheck(const fs::path& bundle, const std::string& version,
                    std::chrono::milliseconds timeout) {
  const auto executable = bundle / "Contents" / "MacOS" / bundle.stem();
  try {
    const auto result = Spawn(executable, {kUpdateLaunchCheckArgument}, timeout, false);
    return result.succeeded() && FirstLine(result.output) == LaunchCheckLine(version);
  } catch (const std::exception&) {
    return false;
  }
}

void SwapDirectories(const fs::path& first, const fs::path& second) {
  if (renamex_np(first.c_str(), second.c_str(), RENAME_SWAP) == 0) return;
  const int saved = errno;
  Fail(BundleFailure::kSwapFailed, "Cannot replace " + second.string() + ": " + std::strerror(saved));
}

StagedBundle PrepareBundle(const fs::path& package, const ExpectedPackage& expected,
                           const fs::path& bundle, const BundleChecks& checks) {
  if (const auto blocker = InstallBlocker(bundle); !blocker.empty())
    Fail(BundleFailure::kNotWritable,
         "The install location is not writable without administrator rights: " + blocker);
  if (checks.expected_team.empty())
    Fail(BundleFailure::kTeamMissing,
         "This CrossDesk is not signed with a Developer ID, so it cannot verify an update");
  RemoveStaleStaging(bundle);

  StagedBundle staged{bundle, MakeStagingRoot(bundle), {}, expected.version};
  staged.incoming = staged.root / bundle.filename();
  StagingGuard guard(staged.root);

  // Kiểm đúng bản sao nằm trong thư mục riêng, không phải tệp tải về còn ghi được.
  const auto copy = staged.root / "update.pkg";
  std::error_code error;
  if (!fs::copy_file(package, copy, error))
    Fail(BundleFailure::kPackageMismatch, "Cannot copy the downloaded update: " + error.message());
  if (fs::file_size(copy, error) != expected.size || error)
    Fail(BundleFailure::kPackageMismatch, "The downloaded update does not match the signed feed (size)");
  if (FileSha256(copy) != Lowercase(expected.sha256))
    Fail(BundleFailure::kPackageMismatch, "The downloaded update does not match the signed feed (SHA-256)");

  const auto expanded = staged.root / "expanded";
  if (!Spawn("/usr/sbin/pkgutil", {"--expand-full", copy.string(), expanded.string()}, kToolTimeout, true)
           .succeeded())
    Fail(BundleFailure::kPackageLayout, "The update package could not be expanded");
  const auto payload = FindPayloadBundle(expanded, bundle.filename());
  // --noqtn: bản cài không mang cờ quarantine nên Gatekeeper không hỏi lại ở lần mở đầu tiên.
  if (!Spawn("/usr/bin/ditto", {"--noqtn", payload.string(), staged.incoming.string()}, kToolTimeout,
             true)
           .succeeded())
    Fail(BundleFailure::kPackageLayout, "Cannot stage the new application");
  RemoveTree(expanded);
  fs::remove(copy, error);

  // Kiểm chữ ký trên đúng bản sẽ được đổi vào chỗ. --deep ở đây chỉ để kiểm cả mã lồng nhau;
  // không bao giờ dùng --deep để ký.
  const auto verify = Spawn("/usr/bin/codesign", {"--verify", "--strict", "--deep", staged.incoming.string()},
                            kToolTimeout, true);
  if (!verify.succeeded())
    Fail(BundleFailure::kSignatureInvalid,
         "The new application's code signature is invalid: " + FirstLine(verify.output));
  const auto team = checks.team_of ? checks.team_of(staged.incoming) : SignedTeam(staged.incoming);
  if (team.empty())
    Fail(BundleFailure::kTeamMissing, "The new application is not signed with a Developer ID");
  if (team != checks.expected_team)
    Fail(BundleFailure::kTeamMismatch, "The new application is signed by a different developer team");
  const auto identifier = SigningIdentifier(staged.incoming);
  if (identifier.empty() || identifier != SigningIdentifier(bundle))
    Fail(BundleFailure::kIdentifierMismatch, "The new application has a different signing identifier");
  guard.release();
  return staged;
}

void CommitBundle(const StagedBundle& staged, const BundleChecks& checks) {
  std::optional<SwapLock> lock;
  try {
    // Khoá trước rồi mới kiểm: lần mở nào sau khi có khoá đều tự thoát, lần mở nào lọt trước đó
    // (kể cả của người dùng khác) thì BundleRunning thấy.
    lock.emplace(staged.bundle);
    if (BundleRunning(staged.bundle))
      Fail(BundleFailure::kSwapFailed, "CrossDesk started again before the update could replace it");
    SwapDirectories(staged.incoming, staged.bundle);
  } catch (const std::exception&) {
    // Chưa có gì bị dời: bỏ bản mới đang dựng, bản đang cài còn nguyên.
    RemoveTree(staged.root);
    throw;
  }
  bool started = false;
  try {
    started = checks.launch_check ? checks.launch_check(staged.bundle, staged.version)
                                  : RunLaunchCheck(staged.bundle, staged.version);
  } catch (const std::exception&) {
    started = false;
  }
  if (started) return;
  RollBackBundle(staged);
  Fail(BundleFailure::kLaunchFailed, "The new version did not start, so CrossDesk kept the previous version");
}

void RollBackBundle(const StagedBundle& staged) {
  SwapDirectories(staged.incoming, staged.bundle);
  RemoveTree(staged.root);
}

bool RestorePreviousVersion(const StagedBundle& staged) {
  SwapLock lock(staged.bundle);
  if (BundleRunning(staged.bundle)) return false;
  RollBackBundle(staged);
  return true;
}

void DiscardBackup(const StagedBundle& staged) { RemoveTree(staged.root); }

void RemoveStaleStaging(const fs::path& bundle, std::chrono::seconds max_age) {
  const auto limit = fs::file_time_type::clock::now() - max_age;
  std::error_code error;
  for (const auto& entry : fs::directory_iterator(bundle.parent_path(), error)) {
    const auto name = entry.path().filename().string();
    struct stat info {};
    if (name.rfind(kStagingPrefix, 0) != 0 || lstat(entry.path().c_str(), &info) != 0 ||
        !S_ISDIR(info.st_mode) || info.st_uid != geteuid())
      continue;
    std::error_code time_error;
    const auto modified = fs::last_write_time(entry.path(), time_error);
    if (!time_error && modified < limit) RemoveTree(entry.path());
  }
}

bool BundleRunning(const fs::path& bundle) {
  const auto executable = (bundle / "Contents" / "MacOS" / bundle.stem()).string();
  const int count = proc_listallpids(nullptr, 0);
  if (count <= 0) return false;
  std::vector<pid_t> pids(static_cast<std::size_t>(count) + 256);
  const int length = proc_listallpids(pids.data(), static_cast<int>(pids.size() * sizeof(pid_t)));
  for (int i = 0; i < length; ++i) {
    char path[PROC_PIDPATHINFO_MAXSIZE]{};
    if (proc_pidpath(pids[i], path, sizeof(path)) > 0 && executable == path) return true;
  }
  return false;
}
}  // namespace crossdesk::updater::macos
