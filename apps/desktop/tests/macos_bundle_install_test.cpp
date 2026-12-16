// Kiểm đường cập nhật macOS không cần quyền quản trị (platform/macos/updater/bundle_install.cpp).
//
// Fixture dựng lúc chạy trong thư mục tạm: CrossDesk.app giả ký ad-hoc (codesign -s -, không --deep),
// đóng thành product archive bằng pkgbuild và productbuild như gói thật. Executable của app giả là
// bản sao của chính chương trình này: với --update-launch-check nó đọc Info.plist cạnh nó và trả
// lời theo khoá CrossDeskTestBehavior (ok, wrong, exit, hang, silent-hang), nên bước chạy thử là thật.
//
// Cách chạy:
//   macos_bundle_install_test [--seed <n>] [--rounds <n>]
//       Mọi đường lỗi, rồi một vòng hoán vị có seed trên ma trận lỗi. Test về volume không đổi chỗ
//       nguyên tử được gắn một ảnh đĩa FAT nhỏ bằng hdiutil (không cần quyền quản trị, -nobrowse
//       nên Finder không hiện gì).
//   macos_bundle_install_test --smoke <bản trước.app> <gói mới.pkg> <phiên bản> [--sha256 <hex>]
//       Cập nhật một bản sao của bản phát hành trước lên gói mới bằng đúng engine này, trong thư mục
//       tạm, với Team ID đọc từ chữ ký của bản trước; rồi diễn tập rollback. Không đụng /Applications.

#include "platform/macos/updater/bundle_install.h"
#include "updater/launch_check.h"

#include <fcntl.h>
#include <mach-o/dyld.h>
#include <signal.h>
#include <spawn.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <iostream>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

extern char** environ;

namespace {
using namespace crossdesk::updater::macos;
namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

constexpr char kTeam[] = "FAKETEAM00";
constexpr char kOtherTeam[] = "OTHERTEAM1";
constexpr char kIdentifier[] = "cn.crossdesk.app.fixture";
constexpr char kOldVersion[] = "1.0.0";
constexpr char kNewVersion[] = "2.0.0";

int g_failures = 0;

void Expect(bool condition, const std::string& name) {
  if (condition) return;
  ++g_failures;
  std::cerr << "Failed: " << name << '\n';
}

std::string ReadFile(const fs::path& path) {
  std::ifstream input(path, std::ios::binary);
  std::ostringstream text;
  text << input.rdbuf();
  return text.str();
}

void WriteFile(const fs::path& path, const std::string& text) {
  fs::create_directories(path.parent_path());
  std::ofstream(path, std::ios::binary) << text;
}

// Giá trị <string> ngay sau <key>name</key> trong Info.plist dạng XML.
std::string PlistValue(const std::string& plist, const std::string& name) {
  const auto key = plist.find("<key>" + name + "</key>");
  if (key == std::string::npos) return {};
  const auto open = plist.find("<string>", key);
  const auto close = plist.find("</string>", open);
  if (open == std::string::npos || close == std::string::npos) return {};
  return plist.substr(open + 8, close - open - 8);
}

std::string BundleVersion(const fs::path& bundle) {
  return PlistValue(ReadFile(bundle / "Contents" / "Info.plist"), "CFBundleShortVersionString");
}

std::string BundleBuild(const fs::path& bundle) {
  return PlistValue(ReadFile(bundle / "Contents" / "Info.plist"), "CFBundleVersion");
}

std::string BundleFingerprint(const fs::path& bundle) {
  const auto info = ReadFile(bundle / "Contents" / "Info.plist");
  const auto executable = bundle / "Contents" / "MacOS" / PlistValue(info, "CFBundleExecutable");
  std::error_code missing;
  if (!fs::is_regular_file(executable, missing)) return PlistValue(info, "CFBundleVersion") + ":";
  return PlistValue(info, "CFBundleVersion") + ":" + FileSha256(executable);
}

fs::path SelfPath() {
  uint32_t size = 0;
  _NSGetExecutablePath(nullptr, &size);
  std::string path(size, '\0');
  if (_NSGetExecutablePath(path.data(), &size) != 0) return {};
  return fs::weakly_canonical(path.c_str());
}

// Vai app giả: trả lời bước chạy thử của trình cập nhật theo Info.plist của bundle chứa nó.
int ActAsFixtureApplication() {
  const auto plist = ReadFile(SelfPath().parent_path().parent_path() / "Info.plist");
  const auto behavior = PlistValue(plist, "CrossDeskTestBehavior");
  if (behavior == "exit") return 3;
  if (behavior == "hang") {
    std::this_thread::sleep_for(std::chrono::minutes(10));
    return 0;
  }
  // Đóng stdout rồi chạy tiếp: trình cập nhật thấy EOF ngay mà tiến trình vẫn sống. Chỉ treo 40 giây
  // để một trình cập nhật chờ không hạn chót lộ ra qua thời gian, thay vì treo cả lượt test.
  if (behavior == "silent-hang") {
    close(STDOUT_FILENO);
    close(STDERR_FILENO);
    std::this_thread::sleep_for(std::chrono::seconds(40));
    return 0;
  }
  const auto version = behavior == "wrong" ? std::string("0.0.1") : PlistValue(plist, "CFBundleShortVersionString");
  std::cout << crossdesk::updater::LaunchCheckLine(version) << std::endl;
  return 0;
}

// Chạy công cụ hệ thống, gom stdout và stderr vào tệp log của fixture.
bool Tool(const std::vector<std::string>& arguments, const fs::path& log) {
  posix_spawn_file_actions_t actions;
  posix_spawn_file_actions_init(&actions);
  posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
  posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, log.c_str(), O_WRONLY | O_CREAT | O_APPEND, 0600);
  posix_spawn_file_actions_adddup2(&actions, STDOUT_FILENO, STDERR_FILENO);
  std::vector<std::string> storage(arguments);
  std::vector<char*> argv;
  for (auto& item : storage) argv.push_back(item.data());
  argv.push_back(nullptr);
  pid_t pid = 0;
  const int spawned = posix_spawn(&pid, argv[0], &actions, nullptr, argv.data(), environ);
  posix_spawn_file_actions_destroy(&actions);
  if (spawned != 0) return false;
  int status = 0;
  while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
  return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

std::vector<fs::path> StagingDirectories(const fs::path& parent) {
  std::vector<fs::path> found;
  for (const auto& entry : fs::directory_iterator(parent)) {
    const auto name = entry.path().filename().string();
    if (name.rfind(kStagingPrefix, 0) == 0) found.push_back(entry.path());
  }
  return found;
}

// Một tiến trình chạy từ executable của bundle, như CrossDesk của một phiên khác vừa được mở.
class RunningApp {
 public:
  explicit RunningApp(const fs::path& bundle) {
    std::string program = (bundle / "Contents" / "MacOS" / bundle.stem()).string();
    std::string argument = "--fixture-wait";
    char* argv[] = {program.data(), argument.data(), nullptr};
    if (posix_spawn(&pid_, program.c_str(), nullptr, nullptr, argv, environ) != 0) {
      pid_ = -1;
      return;
    }
    const auto deadline = Clock::now() + std::chrono::seconds(10);
    while (!(running_ = BundleRunning(bundle)) && Clock::now() < deadline)
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
  }
  ~RunningApp() {
    if (pid_ <= 0) return;
    kill(pid_, SIGKILL);
    int status = 0;
    while (waitpid(pid_, &status, 0) < 0 && errno == EINTR) {}
  }
  RunningApp(const RunningApp&) = delete;
  RunningApp& operator=(const RunningApp&) = delete;
  bool running() const { return running_; }

 private:
  pid_t pid_ = -1;
  bool running_ = false;
};

// Một tiến trình con giữ một thứ (khoá, tệp đang mở) tới khi được thả. body chạy trong tiến trình con
// và gọi hold(true) khi đã giữ được, hold(false) khi không; hold(true) chờ tới lúc Release().
// Release() để nó nhả đàng hoàng; Crash() giết nó bằng SIGKILL, như khi trình cập nhật chết.
class ChildHolder {
 public:
  using Hold = std::function<void(bool)>;
  explicit ChildHolder(const std::function<void(const Hold&)>& body) {
    int ready[2];
    int release[2];
    if (pipe(ready) != 0) return;
    if (pipe(release) != 0) {
      close(ready[0]);
      close(ready[1]);
      return;
    }
    pid_ = fork();
    if (pid_ == 0) {
      close(ready[0]);
      close(release[1]);
      body([&](bool held) {
        const char state = held ? '1' : '0';
        (void)!write(ready[1], &state, 1);
        char ignored = 0;
        if (held) (void)!read(release[0], &ignored, 1);
      });
      _exit(0);
    }
    close(ready[1]);
    close(release[0]);
    release_ = release[1];
    char state = 0;
    if (pid_ > 0 && read(ready[0], &state, 1) == 1) held_ = state == '1';
    close(ready[0]);
  }
  ~ChildHolder() { Release(); }
  ChildHolder(const ChildHolder&) = delete;
  ChildHolder& operator=(const ChildHolder&) = delete;
  bool held() const { return held_; }
  void Release() { Stop(false); }
  void Crash() { Stop(true); }

 private:
  void Stop(bool crash) {
    if (release_ >= 0) {
      if (crash && pid_ > 0) kill(pid_, SIGKILL);
      close(release_);
      release_ = -1;
    }
    if (pid_ > 0) {
      int status = 0;
      while (waitpid(pid_, &status, 0) < 0 && errno == EINTR) {}
      pid_ = -1;
    }
  }
  pid_t pid_ = -1;
  int release_ = -1;
  bool held_ = false;
};

// Một tiến trình khác giữ SwapLock của bundle, như một lần cập nhật đang chạy.
class LockHolder : public ChildHolder {
 public:
  explicit LockHolder(const fs::path& bundle, std::chrono::milliseconds wait = std::chrono::milliseconds(0))
      : ChildHolder([&](const Hold& hold) {
          try {
            SwapLock lock(bundle, wait);
            hold(true);
          } catch (const std::exception&) {
            hold(false);
          }
        }) {}
};

// Một tiến trình khác mở tệp rồi khoá nó, như một người dùng khác trên máy muốn chặn mọi lần mở
// CrossDesk. kFlock và kReadLock chỉ cần quyền đọc tệp; kWriteLock mở tệp để ghi.
enum class Grab { kFlock, kReadLock, kWriteLock };
class FileGrabber : public ChildHolder {
 public:
  FileGrabber(const fs::path& file, Grab kind)
      : ChildHolder([&](const Hold& hold) {
          const int fd = open(file.c_str(), (kind == Grab::kWriteLock ? O_RDWR : O_RDONLY) | O_NONBLOCK);
          bool held = fd >= 0;
          if (held && kind == Grab::kFlock) {
            held = flock(fd, LOCK_EX | LOCK_NB) == 0;
          } else if (held) {
            struct flock request {};
            request.l_type = kind == Grab::kReadLock ? F_RDLCK : F_WRLCK;
            request.l_whence = SEEK_SET;
            held = fcntl(fd, F_SETLK, &request) == 0;
          }
          hold(held);
        }) {}
};

// Hỏi từ một tiến trình khác, như lần mở CrossDesk của người dùng khác hỏi MaintenanceActive.
bool OtherProcessSeesLock(const fs::path& bundle) {
  const pid_t child = fork();
  if (child == 0) _exit(SwapLockHeld(bundle) ? 0 : 1);
  if (child < 0) return false;
  int status = 0;
  while (waitpid(child, &status, 0) < 0 && errno == EINTR) {}
  return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

struct AppSpec {
  std::string name = "CrossDesk.app";
  std::string version = kOldVersion;
  std::string identifier = kIdentifier;
  std::string behavior = "ok";
  bool tamper = false;  // Sửa một resource sau khi ký: chữ ký không còn hợp lệ.
  // Symlink trỏ ra ngoài bundle: codesign --verify thường vẫn đạt, chỉ --strict từ chối.
  bool outside_link = false;
};

class Fixture {
 public:
  Fixture() {
    auto pattern = (fs::temp_directory_path() / "crossdesk-bundle-install-XXXXXX").string();
    if (!mkdtemp(pattern.data())) throw std::runtime_error("Cannot create the fixture folder");
    work_ = fs::canonical(pattern);
    log_ = work_ / "tools.log";
    self_ = SelfPath();
  }
  ~Fixture() {
    // Thư mục bị chmod hay chflags trong test phải mở lại trước khi xoá.
    Tool({"/bin/chmod", "-R", "u+w", work_.string()}, "/dev/null");
    Tool({"/usr/bin/chflags", "-R", "nouchg", work_.string()}, "/dev/null");
    std::error_code ignored;
    fs::remove_all(work_, ignored);
  }
  Fixture(const Fixture&) = delete;
  Fixture& operator=(const Fixture&) = delete;

  const fs::path& work() const { return work_; }
  const fs::path& log() const { return log_; }

  // Dựng <parent>/<name> đã ký ad-hoc.
  fs::path MakeApp(const fs::path& parent, const AppSpec& spec) {
    const auto app = parent / spec.name;
    const auto executable = app / "Contents" / "MacOS" / fs::path(spec.name).stem();
    fs::create_directories(executable.parent_path());
    fs::copy_file(self_, executable, fs::copy_options::overwrite_existing);
    WriteFile(app / "Contents" / "Info.plist",
              "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
              "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
              "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n<plist version=\"1.0\"><dict>\n"
              "<key>CFBundleExecutable</key><string>" + fs::path(spec.name).stem().string() + "</string>\n"
              "<key>CFBundleIdentifier</key><string>" + spec.identifier + "</string>\n"
              "<key>CFBundlePackageType</key><string>APPL</string>\n"
              "<key>CFBundleShortVersionString</key><string>" + spec.version + "</string>\n"
              "<key>CFBundleVersion</key><string>" + spec.version + "</string>\n"
              "<key>CrossDeskTestBehavior</key><string>" + spec.behavior + "</string>\n"
              "</dict></plist>\n");
    WriteFile(app / "Contents" / "Resources" / "marker.txt", spec.version + "\n");
    if (spec.outside_link) fs::create_symlink("/etc/hosts", app / "Contents" / "Resources" / "outside");
    if (!Tool({"/usr/bin/codesign", "-s", "-", "-f", app.string()}, log_))
      throw std::runtime_error("codesign failed for the fixture app; see " + log_.string());
    if (spec.tamper) WriteFile(app / "Contents" / "Resources" / "marker.txt", "tampered\n");
    return app;
  }

  // Product archive như gói thật: pkgbuild --root rồi productbuild --package.
  fs::path MakePackage(const std::string& label, const AppSpec& spec) {
    const auto root = work_ / "roots" / label;
    fs::create_directories(root);
    MakeApp(root, spec);
    const auto component = work_ / "components" / (label + ".pkg");
    const auto product = work_ / "packages" / (label + ".pkg");
    fs::create_directories(component.parent_path());
    fs::create_directories(product.parent_path());
    if (!Tool({"/usr/bin/pkgbuild", "--root", root.string(), "--identifier", "cn.crossdesk.fixture." + label,
               "--version", "1", "--install-location", "/Applications", component.string()},
              log_) ||
        !Tool({"/usr/bin/productbuild", "--package", component.string(), product.string()}, log_))
      throw std::runtime_error("pkgbuild failed for " + label + "; see " + log_.string());
    return product;
  }

  // Bản đang cài: một thư mục "Applications" mới với bản sao của template.
  fs::path Install(const fs::path& template_app) {
    const auto parent = work_ / ("apps-" + std::to_string(++installs_));
    fs::create_directories(parent);
    const auto bundle = parent / template_app.filename();
    if (!Tool({"/usr/bin/ditto", template_app.string(), bundle.string()}, log_))
      throw std::runtime_error("ditto failed for the installed fixture");
    return bundle;
  }

 private:
  fs::path work_;
  fs::path log_;
  fs::path self_;
  int installs_ = 0;
};

ExpectedPackage Expected(const fs::path& package, const std::string& version = kNewVersion) {
  return {version, FileSha256(package), static_cast<std::uint64_t>(fs::file_size(package))};
}

BundleChecks TeamChecks(const std::string& team = kTeam) {
  BundleChecks checks;
  checks.expected_team = kTeam;
  checks.team_of = [team](const fs::path&) { return team; };
  return checks;
}

// Một lần cập nhật đầy đủ như user_install.cpp: Prepare rồi Commit. Trả về lỗi nếu có.
std::optional<BundleFailure> Update(const fs::path& package, const ExpectedPackage& expected,
                                    const fs::path& bundle, const BundleChecks& checks,
                                    std::optional<StagedBundle>* committed = nullptr) {
  try {
    const auto staged = PrepareBundle(package, expected, bundle, checks);
    CommitBundle(staged, checks);
    if (committed) *committed = staged;
    return std::nullopt;
  } catch (const BundleInstallError& error) {
    return error.failure();
  }
}

bool SignatureValid(const fs::path& bundle, const fs::path& log) {
  return Tool({"/usr/bin/codesign", "--verify", "--strict", bundle.string()}, log);
}

// Bất biến sau mọi lần cập nhật hỏng: bản cũ còn nguyên, ký hợp lệ, không sót thư mục tạm hay khoá.
void ExpectUntouched(const fs::path& bundle, const fs::path& log, const std::string& name) {
  Expect(BundleVersion(bundle) == kOldVersion, name + ": the previous version stays installed");
  Expect(SignatureValid(bundle, log), name + ": the installed bundle keeps a valid signature");
  Expect(StagingDirectories(bundle.parent_path()).empty(), name + ": no staging folder is left behind");
  Expect(SwapLockFiles(bundle).empty() && !SwapLockHeld(bundle), name + ": the swap lock is released");
}

struct Packages {
  fs::path old_app;       // Template của bản đang cài.
  fs::path good;          // Bản mới hợp lệ.
  fs::path tampered;      // Chữ ký hỏng.
  fs::path outside_link;  // Chữ ký chỉ hợp lệ khi kiểm không --strict.
  fs::path other_id;      // Signing identifier khác.
  fs::path wrong;         // Chạy được nhưng in phiên bản khác.
  fs::path exits;         // Thoát với mã lỗi.
  fs::path hangs;         // Treo.
  fs::path silent_hang;   // Đóng stdout rồi treo.
  fs::path no_app;        // Không có CrossDesk.app.
  fs::path not_package;   // Không phải gói .pkg.
};

Packages BuildPackages(Fixture& fixture) {
  Packages result;
  const auto templates = fixture.work() / "templates";
  fs::create_directories(templates);
  result.old_app = fixture.MakeApp(templates, {});
  AppSpec next;
  next.version = kNewVersion;
  result.good = fixture.MakePackage("good", next);
  auto spec = next;
  spec.tamper = true;
  result.tampered = fixture.MakePackage("tampered", spec);
  spec = next;
  spec.outside_link = true;
  result.outside_link = fixture.MakePackage("outside-link", spec);
  spec = next;
  spec.identifier = "cn.crossdesk.app.other";
  result.other_id = fixture.MakePackage("other-id", spec);
  spec = next;
  spec.behavior = "wrong";
  result.wrong = fixture.MakePackage("wrong", spec);
  spec.behavior = "exit";
  result.exits = fixture.MakePackage("exits", spec);
  spec.behavior = "hang";
  result.hangs = fixture.MakePackage("hangs", spec);
  spec.behavior = "silent-hang";
  result.silent_hang = fixture.MakePackage("silent-hang", spec);
  spec = next;
  spec.name = "Other.app";
  result.no_app = fixture.MakePackage("no-app", spec);
  result.not_package = fixture.work() / "packages" / "not-a-package.pkg";
  WriteFile(result.not_package, "xar! this is not a package\n");
  return result;
}

void TestSha256() {
  Fixture fixture;
  WriteFile(fixture.work() / "abc", "abc");
  WriteFile(fixture.work() / "empty", "");
  Expect(FileSha256(fixture.work() / "abc") ==
             "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
         "FileSha256 matches the FIPS 180-2 vector for \"abc\"");
  Expect(FileSha256(fixture.work() / "empty") ==
             "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
         "FileSha256 of an empty file");
}

// Trình cập nhật kiểm bundle sau khi cài theo CFBundleVersion. Fork ghi CFBundleVersion dạng
// <PATCH*1000+BUILD>, nên so thẳng với chuỗi phiên bản (như upstream v1.7.12) thì mọi lần cập
// nhật đều bị coi là hỏng cài đặt.
void TestMacBundleVersion() {
  const std::pair<const char*, const char*> cases[] = {
      {"1.7.12-1-20261216", "1.7.12001"},  {"v1.7.12-1-20261216", "1.7.12001"},
      {"1.7.11-1-20261215", "1.7.11001"},  {"v1.7.7-3-20261126", "1.7.7003"},
      {"v1.7.12-001-20261216", "1.7.12001"}, {"1.7.12-999-x", "1.7.12999"},
      {"01.07.012-2", "1.7.12002"},        {"1.7.12-1000-20261216", "1.7.12-1000-20261216"},
      {"v1.7.12", "1.7.12"},               {"1.7.12-rc1", "1.7.12-rc1"},
      {"", ""},
  };
  for (const auto& [version, expected] : cases)
    Expect(MacBundleVersion(version) == expected,
           std::string("MacBundleVersion(\"") + version + "\") is " + expected);
}

void TestSuccessAndRollback(Fixture& fixture, const Packages& packages) {
  {
    const auto bundle = fixture.Install(packages.old_app);
    std::optional<StagedBundle> staged;
    Expect(!Update(packages.good, Expected(packages.good), bundle, TeamChecks(), &staged),
           "a valid update installs");
    Expect(BundleVersion(bundle) == kNewVersion, "the new version is in place after commit");
    Expect(staged && BundleVersion(staged->incoming) == kOldVersion,
           "the previous version is kept until the new one confirms startup");
    Expect(SignatureValid(bundle, fixture.log()), "the swapped-in bundle keeps a valid signature");
    if (staged) DiscardBackup(*staged);
    Expect(StagingDirectories(bundle.parent_path()).empty(), "DiscardBackup removes the kept version");
  }
  {
    const auto bundle = fixture.Install(packages.old_app);
    std::optional<StagedBundle> staged;
    Update(packages.good, Expected(packages.good), bundle, TeamChecks(), &staged);
    if (staged) RollBackBundle(*staged);
    ExpectUntouched(bundle, fixture.log(), "RollBackBundle after an unconfirmed start");
  }
  {
    const auto bundle = fixture.Install(packages.old_app);
    auto expected = Expected(packages.good);
    for (auto& c : expected.sha256) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    std::optional<StagedBundle> staged;
    Expect(!Update(packages.good, expected, bundle, TeamChecks(), &staged),
           "an upper-case SHA-256 from the feed is accepted");
    if (staged) DiscardBackup(*staged);
  }
  {
    // Khoá giữ từ trước lúc đổi chỗ tới hết bước chạy thử, và tiến trình khác thấy nó: lần mở
    // CrossDesk thường nào trong khoảng đó đều tự thoát thay vì chạy bản đang bị thay.
    const auto bundle = fixture.Install(packages.old_app);
    auto checks = TeamChecks();
    bool seen_during_check = false;
    checks.launch_check = [&seen_during_check](const fs::path& path, const std::string& version) {
      seen_during_check = OtherProcessSeesLock(path);
      return RunLaunchCheck(path, version);
    };
    std::optional<StagedBundle> staged;
    Expect(!Update(packages.good, Expected(packages.good), bundle, checks, &staged), "a locked update installs");
    Expect(seen_during_check, "another process sees the swap lock during the launch check");
    Expect(!SwapLockHeld(bundle) && SwapLockFiles(bundle).empty(),
           "the swap lock is released and its file removed after the commit");
    if (staged) {
      {
        // Bản mới đang chạy mà chưa xác nhận: không đưa bản cũ về dưới chân nó.
        RunningApp app(bundle);
        Expect(app.running() && !RestorePreviousVersion(*staged) && BundleVersion(bundle) == kNewVersion,
               "RestorePreviousVersion leaves a running new version in place");
      }
      Expect(RestorePreviousVersion(*staged), "RestorePreviousVersion rolls back once the new version exits");
      ExpectUntouched(bundle, fixture.log(), "RestorePreviousVersion");
    }
  }
  {
    // Huỷ sau khi chuẩn bị (người dùng bấm Later): bản mới bị bỏ, bản cũ không bị đụng tới.
    const auto bundle = fixture.Install(packages.old_app);
    const auto staged = PrepareBundle(packages.good, Expected(packages.good), bundle, TeamChecks());
    Expect(BundleVersion(bundle) == kOldVersion, "PrepareBundle does not touch the installed bundle");
    DiscardBackup(staged);
    ExpectUntouched(bundle, fixture.log(), "cancel after prepare");
  }
}

// Mỗi lỗi: tên, cách gây lỗi, lỗi mong đợi. Dùng chung cho test từng đường lỗi và vòng hoán vị.
using FaultRun = std::function<std::optional<BundleFailure>(Fixture&, const Packages&, const fs::path&)>;

struct Fault {
  std::string name;
  FaultRun run;
  std::optional<BundleFailure> expected;
};

// Cập nhật bằng gói do package_of chọn, envelope do expected_of dựng và kiểm tra do checks_of dựng.
template <typename PackageOf, typename ExpectedOf, typename ChecksOf>
FaultRun Plain(PackageOf package_of, ExpectedOf expected_of, ChecksOf checks_of) {
  return [=](Fixture&, const Packages& packages, const fs::path& bundle) {
    const auto& package = package_of(packages);
    return Update(package, expected_of(package), bundle, checks_of());
  };
}

// Chmod hay chflags một mục của bản đang cài rồi cập nhật; mở lại trước khi kiểm bất biến.
FaultRun Locked(std::vector<std::string> lock, std::vector<std::string> unlock, std::string relative) {
  return [=](Fixture& fixture, const Packages& packages, const fs::path& bundle) {
    const auto target = relative.empty() ? bundle.parent_path() : bundle / relative;
    auto with_target = [&](std::vector<std::string> command) {
      command.push_back(target.string());
      return command;
    };
    Tool(with_target(lock), fixture.log());
    const auto result = Update(packages.good, Expected(packages.good), bundle, TeamChecks());
    Tool(with_target(unlock), fixture.log());
    return result;
  };
}

// Hạn chạy thử 2 giây, để các ca bản mới treo không phải chờ đủ 30 giây.
BundleChecks ShortLaunchCheck() {
  auto checks = TeamChecks();
  checks.launch_check = [](const fs::path& bundle, const std::string& version) {
    return RunLaunchCheck(bundle, version, std::chrono::seconds(2));
  };
  return checks;
}

// Các lỗi của gói tải về: feed đã ký, cấu trúc gói, chữ ký, Team ID và signing identifier.
std::vector<Fault> VerificationFaults() {
  using F = BundleFailure;
  const auto good = [](const Packages& p) -> const fs::path& { return p.good; };
  const auto expected = [](const fs::path& package) { return Expected(package); };
  const auto team = [] { return TeamChecks(); };
  return {
      {"valid update", Plain(good, expected, team), std::nullopt},
      {"size differs from the signed feed",
       Plain(good, [](const fs::path& p) { auto e = Expected(p); ++e.size; return e; }, team),
       F::kPackageMismatch},
      {"SHA-256 differs from the signed feed",
       Plain(good, [](const fs::path& p) {
               auto e = Expected(p);
               e.sha256[7] = e.sha256[7] == '0' ? '1' : '0';
               return e;
             }, team),
       F::kPackageMismatch},
      {"download is not a package",
       Plain([](const Packages& p) -> const fs::path& { return p.not_package; }, expected, team),
       F::kPackageLayout},
      {"package without CrossDesk.app",
       Plain([](const Packages& p) -> const fs::path& { return p.no_app; }, expected, team), F::kPackageLayout},
      {"code signature broken after signing",
       Plain([](const Packages& p) -> const fs::path& { return p.tampered; }, expected, team),
       F::kSignatureInvalid},
      {"symbolic link pointing outside the bundle (only --strict rejects it)",
       Plain([](const Packages& p) -> const fs::path& { return p.outside_link; }, expected, team),
       F::kSignatureInvalid},
      {"new app has no Developer ID team (real SignedTeam on ad-hoc code)",
       Plain(good, expected, [] { BundleChecks c; c.expected_team = kTeam; return c; }), F::kTeamMissing},
      {"running app has no Team ID",
       Plain(good, expected, [] { auto c = TeamChecks(); c.expected_team.clear(); return c; }), F::kTeamMissing},
      {"new app signed by another team", Plain(good, expected, [] { return TeamChecks(kOtherTeam); }),
       F::kTeamMismatch},
      {"new app has another signing identifier",
       Plain([](const Packages& p) -> const fs::path& { return p.other_id; }, expected, team),
       F::kIdentifierMismatch},
  };
}

// Các lỗi sau khi gói đã qua kiểm tra: thư mục cài, chạy thử bản mới, khoá đổi chỗ và CrossDesk mở lại.
std::vector<Fault> InstallFaults() {
  using F = BundleFailure;
  const auto good = [](const Packages& p) -> const fs::path& { return p.good; };
  const auto expected = [](const fs::path& package) { return Expected(package); };
  const auto team = [] { return TeamChecks(); };
  return {
      {"install folder not writable", Locked({"/bin/chmod", "0555"}, {"/bin/chmod", "0755"}, ""),
       F::kNotWritable},
      {"folder inside the bundle not writable",
       Locked({"/bin/chmod", "0555"}, {"/bin/chmod", "0755"}, "Contents/Resources"), F::kNotWritable},
      {"immutable file inside the bundle",
       Locked({"/usr/bin/chflags", "uchg"}, {"/usr/bin/chflags", "nouchg"}, "Contents/Info.plist"),
       F::kNotWritable},
      {"new app reports another version",
       Plain([](const Packages& p) -> const fs::path& { return p.wrong; }, expected, team), F::kLaunchFailed},
      {"new app exits with an error",
       Plain([](const Packages& p) -> const fs::path& { return p.exits; }, expected, team), F::kLaunchFailed},
      {"new app hangs",
       Plain([](const Packages& p) -> const fs::path& { return p.hangs; }, expected, ShortLaunchCheck),
       F::kLaunchFailed},
      {"new app closes its output and hangs",
       Plain([](const Packages& p) -> const fs::path& { return p.silent_hang; }, expected, ShortLaunchCheck),
       F::kLaunchFailed},
      {"another update holds the swap lock",
       [](Fixture&, const Packages& packages, const fs::path& bundle) {
         LockHolder holder(bundle);
         Expect(holder.held(), "the other update holds the swap lock");
         return Update(packages.good, Expected(packages.good), bundle, TeamChecks());
       },
       F::kSwapFailed},
      {"CrossDesk starts again after the exit wait, before the swap",
       [](Fixture&, const Packages& packages, const fs::path& bundle) {
         RunningApp app(bundle);
         Expect(app.running(), "the installed fixture app is running");
         return Update(packages.good, Expected(packages.good), bundle, TeamChecks());
       },
       F::kSwapFailed},
      {"launch check throws",
       Plain(good, expected,
             [] {
               auto c = TeamChecks();
               c.launch_check = [](const fs::path&, const std::string&) -> bool {
                 throw std::runtime_error("probe crashed");
               };
               return c;
             }),
       F::kLaunchFailed},
  };
}

std::vector<Fault> Faults() {
  auto faults = VerificationFaults();
  for (auto& fault : InstallFaults()) faults.push_back(std::move(fault));
  return faults;
}

std::string FailureName(const std::optional<BundleFailure>& failure) {
  if (!failure) return "none";
  return std::to_string(static_cast<int>(*failure));
}

void CheckOutcome(Fixture& fixture, const Fault& fault, const fs::path& bundle,
                  const std::optional<BundleFailure>& got, const std::string& label) {
  Expect(got == fault.expected, label + ": expected failure " + FailureName(fault.expected) + ", got " +
                                    FailureName(got));
  if (fault.expected) {
    ExpectUntouched(bundle, fixture.log(), label);
  } else {
    Expect(BundleVersion(bundle) == kNewVersion, label + ": the new version is installed");
  }
}

void TestEachFailurePath(Fixture& fixture, const Packages& packages) {
  for (const auto& fault : Faults()) {
    const auto bundle = fixture.Install(packages.old_app);
    const auto started = Clock::now();
    const auto got = fault.run(fixture, packages, bundle);
    CheckOutcome(fixture, fault, bundle, got, fault.name);
    if (fault.name.find("hangs") != std::string::npos)
      Expect(Clock::now() - started < std::chrono::seconds(20), fault.name + ": stopped at the deadline");
    // Khi một đột biến để lọt cập nhật, thư mục tạm có thể giữ mục bị khoá: dọn không được thì bỏ qua.
    std::error_code ignored;
    for (const auto& staging : StagingDirectories(bundle.parent_path())) fs::remove_all(staging, ignored);
  }
}

void TestLaunchCheck(Fixture& fixture, const Packages& packages) {
  const auto app = fixture.work() / "roots" / "good" / "CrossDesk.app";
  Expect(RunLaunchCheck(app, kNewVersion), "RunLaunchCheck accepts the version the app prints");
  Expect(RunLaunchCheck(app, std::string("v") + kNewVersion), "RunLaunchCheck ignores a leading v");
  Expect(!RunLaunchCheck(app, "2.0.1"), "RunLaunchCheck rejects another version");
  Expect(!RunLaunchCheck(fixture.work() / "missing" / "CrossDesk.app", kNewVersion),
         "RunLaunchCheck fails when the executable is missing");
  (void)packages;
}

void TestBundleRunning(Fixture& fixture) {
  const auto app = fixture.work() / "roots" / "hangs" / "CrossDesk.app";
  const auto executable = app / "Contents" / "MacOS" / "CrossDesk";
  Expect(!BundleRunning(app), "BundleRunning is false before the app starts");
  pid_t pid = 0;
  std::string argument = crossdesk::updater::kUpdateLaunchCheckArgument;
  std::string program = executable.string();
  char* argv[] = {program.data(), argument.data(), nullptr};
  if (posix_spawn(&pid, program.c_str(), nullptr, nullptr, argv, environ) != 0) {
    Expect(false, "cannot start the hanging fixture app");
    return;
  }
  bool seen = false;
  for (int i = 0; i < 50 && !seen; ++i) {
    seen = BundleRunning(app);
    if (!seen) std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }
  Expect(seen, "BundleRunning sees a process started from the bundle");
  kill(pid, SIGKILL);
  int status = 0;
  waitpid(pid, &status, 0);
  Expect(!BundleRunning(app), "BundleRunning is false after the app exits");
}

bool SwapFails(const fs::path& first, const fs::path& second) {
  try {
    SwapDirectories(first, second);
  } catch (const BundleInstallError& error) {
    return error.failure() == BundleFailure::kSwapFailed;
  }
  return false;
}

void TestSwap(Fixture& fixture) {
  const auto parent = fixture.work() / "swap";
  const auto first = parent / "staging" / "CrossDesk.app";
  const auto second = parent / "CrossDesk.app";
  WriteFile(first / "marker", "first");
  WriteFile(second / "marker", "second");
  Expect(SupportsAtomicSwap(parent), "the fixture volume (APFS) swaps folders atomically");
  SwapDirectories(first, second);
  Expect(ReadFile(second / "marker") == "first" && ReadFile(first / "marker") == "second",
         "the atomic swap exchanges the folders");
  SwapDirectories(first, second);
  Expect(ReadFile(second / "marker") == "second", "the atomic swap exchanges the folders back");
  Expect(SwapFails(parent / "staging" / "Missing.app", second) && ReadFile(second / "marker") == "second",
         "a failed swap reports kSwapFailed and moves nothing");
}

// Volume không đổi chỗ nguyên tử được (FAT trong ảnh đĩa; HFS+ và exFAT cũng vậy): không cập nhật
// tại chỗ, và nếu vẫn bị gọi thì không dời gì, nên đường cài không bao giờ vắng app.
void TestVolumeWithoutAtomicSwap(Fixture& fixture) {
  const auto image = fixture.work() / "fat.dmg";
  const auto mount = fixture.work() / "fat";
  fs::create_directories(mount);
  if (!Tool({"/usr/bin/hdiutil", "create", "-quiet", "-size", "8m", "-fs", "MS-DOS", "-volname", "FIXTURE",
             "-layout", "NONE", image.string()}, fixture.log()) ||
      !Tool({"/usr/bin/hdiutil", "attach", "-quiet", "-nobrowse", "-noverify", "-mountpoint", mount.string(),
             image.string()}, fixture.log())) {
    Expect(false, "cannot mount the FAT fixture image; see " + fixture.log().string());
    return;
  }
  struct Detach {
    fs::path mount;
    fs::path log;
    ~Detach() { Tool({"/usr/bin/hdiutil", "detach", "-quiet", "-force", mount.string()}, log); }
  } detach{mount, fixture.log()};
  const auto bundle = mount / "CrossDesk.app";
  const auto incoming = mount / "staging" / "CrossDesk.app";
  WriteFile(bundle / "marker", "installed");
  WriteFile(incoming / "marker", "new");
  Expect(!SupportsAtomicSwap(mount), "a FAT volume does not offer atomic folder swaps");
  const auto blocker = InstallBlocker(bundle);
  Expect(blocker.rfind(mount.string(), 0) == 0 && blocker.find("atomic") != std::string::npos,
         "InstallBlocker refuses a volume without atomic swaps (got '" + blocker + "')");
  Expect(SwapFails(incoming, bundle) && ReadFile(bundle / "marker") == "installed" &&
             ReadFile(incoming / "marker") == "new",
         "a swap on a FAT volume fails and moves neither folder");
}

bool SwapLockRefused(const fs::path& bundle, std::chrono::milliseconds wait) {
  try {
    SwapLock lock(bundle, wait);
  } catch (const BundleInstallError& error) {
    return error.failure() == BundleFailure::kSwapFailed;
  }
  return false;
}

// Tệp khoá người khác đặt sẵn: tệp ai cũng ghi được và FIFO không được tính là khoá.
void TestPlantedLockFiles(const fs::path& bundle) {
  const auto prefix = bundle.parent_path() / ("." + bundle.filename().string() + ".update-lock.");
  {
    // Tệp khoá mà nhóm hay người khác ghi được thì ai cũng khoá ghi được: không tính.
    const auto planted = prefix.string() + "planted";
    WriteFile(planted, "");
    chmod(planted.c_str(), 0666);
    FileGrabber grabber(planted, Grab::kWriteLock);
    Expect(grabber.held() && !SwapLockHeld(bundle),
           "a write lock on a lock file other users can write does not block launches");
    SwapLock lock(bundle);
    Expect(SwapLockHeld(bundle), "an update is not blocked by a lock file other users can write");
    fs::remove(planted);
  }
  // Một FIFO đặt sẵn ở tên khoá không được làm lần mở app bị treo, cũng không được coi là khoá.
  const auto fifo = prefix.string() + "fifo";
  Expect(mkfifo(fifo.c_str(), 0644) == 0, "create a FIFO among the lock files");
  Expect(!SwapLockHeld(bundle), "a FIFO among the lock files is not a held lock and does not hang");
  Expect(!SwapLockRefused(bundle, std::chrono::milliseconds(200)), "an update is not blocked by a FIFO");
  fs::remove(fifo);
}

// Tệp khoá do updater chết để lại: không chặn gì, kể cả khi người khác giữ flock hay khoá đọc trên
// nó, và lần cập nhật sau xoá nó.
void TestLeftoverLockFiles(const fs::path& bundle) {
  const auto prefix = bundle.parent_path() / ("." + bundle.filename().string() + ".update-lock.");
  {
    LockHolder holder(bundle);
    Expect(holder.held() && SwapLockHeld(bundle), "a lock held by another updater blocks launches");
    holder.Crash();
    Expect(SwapLockFiles(bundle).size() == 1 && !SwapLockHeld(bundle),
           "an updater that dies releases its lock; the file it leaves blocks nothing");
  }
  const auto files = SwapLockFiles(bundle);
  const auto leftover = files.empty() ? prefix.string() + "missing" : files.front().string();
  // Mọi người dùng mở được tệp sót lại để đọc. flock hay khoá đọc của họ không được chặn lần mở
  // CrossDesk nào, cũng không được chặn lần cập nhật sau.
  for (const auto kind : {Grab::kFlock, Grab::kReadLock}) {
    const std::string label = kind == Grab::kFlock ? "flock" : "fcntl read lock";
    FileGrabber grabber(leftover, kind);
    Expect(grabber.held(), "another user takes a " + label + " on the leftover lock file");
    Expect(!SwapLockHeld(bundle) && !OtherProcessSeesLock(bundle),
           "a " + label + " on a leftover lock file does not block launches");
  }
  {
    FileGrabber grabber(leftover, Grab::kFlock);
    SwapLock lock(bundle);
    Expect(SwapLockHeld(bundle) && SwapLockFiles(bundle) == std::vector<fs::path>{lock.path()},
           "a new update removes the leftover lock file, even while another user holds it open");
  }
  Expect(SwapLockFiles(bundle).empty(), "the new update's lock file is removed on release");
}

// Bốn tiến trình cập nhật cùng lấy khoá: mỗi lúc chỉ một bên giữ, và không sót tệp nào.
void TestSwapLockRace(const fs::path& bundle) {
  // Bên giữ khoá tạo một tệp đánh dấu bằng O_EXCL; bên thứ hai cùng giữ sẽ gặp EEXIST.
  const auto marker = bundle.parent_path() / "inside";
  std::vector<pid_t> children;
  for (int i = 0; i < 4; ++i) {
    const pid_t child = fork();
    if (child == 0) {
      // _exit bỏ qua destructor, nên khoá phải được nhả (và tệp của nó bị xoá) trước khi thoát.
      int code = 3;
      try {
        SwapLock lock(bundle, std::chrono::seconds(10));
        const int fd = open(marker.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
        code = fd < 0 ? 2 : 0;
        if (fd >= 0) {
          close(fd);
          std::this_thread::sleep_for(std::chrono::milliseconds(40));
          unlink(marker.c_str());
        }
      } catch (const std::exception&) {
      }
      _exit(code);
    }
    if (child > 0) children.push_back(child);
  }
  int exclusive = 0;
  for (const pid_t child : children) {
    int status = 0;
    while (waitpid(child, &status, 0) < 0 && errno == EINTR) {}
    if (WIFEXITED(status) && WEXITSTATUS(status) == 0) ++exclusive;
  }
  Expect(children.size() == 4 && exclusive == 4,
         "concurrent updates in four processes each hold the swap lock alone (" + std::to_string(exclusive) + "/4)");
  Expect(SwapLockFiles(bundle).empty(), "concurrent updates leave no lock file behind");
}

void TestSwapLock(Fixture& fixture) {
  const auto bundle = fixture.work() / "lock" / "CrossDesk.app";
  fs::create_directories(bundle);
  Expect(!SwapLockHeld(bundle) && SwapLockFiles(bundle).empty(), "no swap lock before an update");
  const auto executable = bundle / "Contents" / "MacOS" / "CrossDesk";
  Expect(!SwapInProgress(executable), "no swap in progress before an update");
  {
    SwapLock lock(bundle);
    Expect(lock.path().parent_path() == bundle.parent_path() && SwapLockFiles(bundle).size() == 1,
           "the swap lock sits next to the bundle");
    Expect(SwapLockHeld(bundle) && OtherProcessSeesLock(bundle), "a held swap lock is seen by every process");
    // Đường MaintenanceActive dùng: từ executable bên trong bundle, như lúc CrossDesk khởi động.
    Expect(SwapInProgress(executable), "a launch from inside the bundle sees the swap in progress");
    Expect(!SwapInProgress(bundle / "Contents" / "Helpers" / "CrossDesk") &&
               !SwapInProgress(bundle.parent_path() / "CrossDesk"),
           "a path outside Contents/MacOS of a bundle never reports a swap");
    Expect(SwapLockRefused(bundle, std::chrono::milliseconds(200)), "a second update cannot take a held swap lock");
    LockHolder other(bundle, std::chrono::milliseconds(300));
    Expect(!other.held(), "an update in another process cannot take a held swap lock");
    Expect(SwapLockHeld(bundle) && OtherProcessSeesLock(bundle) && SwapLockFiles(bundle).size() == 1,
           "the lock stays held, and the refused update leaves no file behind");
  }
  Expect(!SwapLockHeld(bundle) && SwapLockFiles(bundle).empty(), "releasing the swap lock removes its file");
  {
    // Tiến trình con sinh bằng fork không thừa kế khoá fcntl: nó phải hỏi tệp, không hỏi bảng khoá
    // trong bộ nhớ chép từ cha. Xoá tệp khoá đi thì nó không còn thấy gì.
    SwapLock lock(bundle);
    fs::remove(lock.path());
    Expect(SwapLockHeld(bundle) && !OtherProcessSeesLock(bundle),
           "a forked child asks the lock files, not the lock table it copied from its parent");
  }
  {
    // Người dùng khác phải đọc được tệp khoá để lần mở CrossDesk của họ thấy nó, kể cả khi người
    // cập nhật có umask 077.
    const mode_t previous = umask(077);
    SwapLock lock(bundle);
    umask(previous);
    struct stat info {};
    Expect(stat(lock.path().c_str(), &info) == 0 && (info.st_mode & 0777) == 0644,
           "the swap lock file is readable by every user even under umask 077");
  }
  TestLeftoverLockFiles(bundle);
  TestPlantedLockFiles(bundle);
  TestSwapLockRace(bundle);
}

void TestStaleStaging(Fixture& fixture) {
  const auto parent = fixture.work() / "stale";
  const auto bundle = parent / "CrossDesk.app";
  fs::create_directories(bundle);
  const auto old_time = fs::file_time_type::clock::now() - std::chrono::hours(3);
  const auto stale = parent / (std::string(kStagingPrefix) + "old");
  const auto fresh = parent / (std::string(kStagingPrefix) + "new");
  const auto other = parent / "unrelated-old";
  const auto file = parent / (std::string(kStagingPrefix) + "file");
  for (const auto& directory : {stale, fresh, other}) fs::create_directories(directory / "CrossDesk.app");
  WriteFile(file, "not a folder");
  for (const auto& path : {stale, other, file}) fs::last_write_time(path, old_time);
  RemoveStaleStaging(bundle, std::chrono::hours(1));
  Expect(!fs::exists(stale), "a staging folder older than the limit is removed");
  Expect(fs::exists(fresh), "a recent staging folder (another update in progress) is kept");
  Expect(fs::exists(other) && fs::exists(file), "only staging folders are removed");
  Expect(fs::exists(bundle), "the installed bundle is never removed by the cleanup");
}

// Vòng hoán vị có seed: lỗi ngẫu nhiên, có thể kèm thư mục tạm cũ, kết thúc ngẫu nhiên bằng giữ
// hoặc đưa bản cũ về. Bất biến: bundle luôn là bản cũ hoặc bản mới đầy đủ và không sót thư mục tạm.
void TestSeededPermutations(Fixture& fixture, const Packages& packages, unsigned seed, int rounds) {
  std::mt19937 random(seed);
  const auto faults = Faults();
  for (int round = 0; round < rounds; ++round) {
    const auto& fault = faults[random() % faults.size()];
    const auto label = "seed " + std::to_string(seed) + " round " + std::to_string(round) + " (" + fault.name + ")";
    const auto bundle = fixture.Install(packages.old_app);
    const auto stale = bundle.parent_path() / (std::string(kStagingPrefix) + "stale");
    if (random() % 2) {
      fs::create_directories(stale / "CrossDesk.app");
      fs::last_write_time(stale, fs::file_time_type::clock::now() - std::chrono::hours(2));
    }
    const auto got = fault.run(fixture, packages, bundle);
    Expect(got == fault.expected, label + ": expected failure " + FailureName(fault.expected) + ", got " +
                                      FailureName(got));
    if (got) {
      // Lỗi ở bước kiểm tra sớm (không ghi được, thiếu Team ID) dừng trước khi dọn thư mục cũ;
      // bất biến chỉ áp cho thư mục do chính lần cập nhật này tạo.
      std::error_code ignored;
      fs::remove_all(stale, ignored);
      ExpectUntouched(bundle, fixture.log(), label);
      continue;
    }
    Expect(!fs::exists(stale), label + ": a staging folder left by an earlier update is cleaned up");
    Expect(BundleVersion(bundle) == kNewVersion && SignatureValid(bundle, fixture.log()),
           label + ": the new version is installed and valid");
    const auto staging = StagingDirectories(bundle.parent_path());
    Expect(staging.size() == 1, label + ": exactly one staging folder keeps the previous version");
    if (staging.size() != 1) continue;
    StagedBundle staged{bundle, staging.front(), staging.front() / bundle.filename(), kNewVersion};
    if (random() % 2) {
      Expect(RestorePreviousVersion(staged), label + ": the previous version is restored");
      ExpectUntouched(bundle, fixture.log(), label + " then rolled back");
    } else {
      DiscardBackup(staged);
      Expect(BundleVersion(bundle) == kNewVersion && StagingDirectories(bundle.parent_path()).empty(),
             label + " then confirmed: only the new version remains");
    }
  }
}

int RunTests(unsigned seed, int rounds) {
  TestSha256();
  TestMacBundleVersion();
  Fixture fixture;
  const auto packages = BuildPackages(fixture);
  TestSuccessAndRollback(fixture, packages);
  TestEachFailurePath(fixture, packages);
  TestLaunchCheck(fixture, packages);
  TestBundleRunning(fixture);
  TestSwap(fixture);
  TestVolumeWithoutAtomicSwap(fixture);
  TestSwapLock(fixture);
  TestStaleStaging(fixture);
  TestSeededPermutations(fixture, packages, seed, rounds);
  if (g_failures != 0) {
    std::cerr << g_failures << " checks failed (seed " << seed << ", fixture log kept at "
              << fixture.log() << " until exit)\n";
    return 1;
  }
  std::cout << "macos_bundle_install_test passed (seed " << seed << ", " << rounds << " rounds)\n";
  return 0;
}

// Smoke từ bản phát hành trước lên gói mới. Không in Team ID: chỉ in nó có và có khớp hay không.
int RunSmoke(const fs::path& previous, const fs::path& package, const std::string& version,
             const std::string& sha256) {
  Fixture fixture;
  const auto parent = fixture.work() / "Applications";
  fs::create_directories(parent);
  const auto bundle = parent / "CrossDesk.app";
  if (!Tool({"/usr/bin/ditto", "--noqtn", previous.string(), bundle.string()}, fixture.log())) {
    std::cerr << "smoke: cannot copy the previous release\n";
    return 1;
  }
  const auto team = SignedTeam(bundle);
  std::cout << "smoke: previous version " << BundleVersion(bundle) << " build " << BundleBuild(bundle)
            << ", Developer ID team " << (team.empty() ? "missing" : "present") << '\n';
  if (team.empty()) return 1;
  // Hai bản phát hành liền nhau thường trùng phiên bản ngắn (1.7.10), nên nhận diện bản đang ở
  // chỗ bằng CFBundleVersion cùng SHA-256 của tệp thực thi chính.
  const auto old_fingerprint = BundleFingerprint(bundle);
  BundleChecks checks;
  checks.expected_team = team;
  ExpectedPackage expected{version, sha256.empty() ? FileSha256(package) : sha256,
                           static_cast<std::uint64_t>(fs::file_size(package))};
  const auto step = [&](const std::string& name, const std::function<void()>& action) {
    try {
      action();
      std::cout << "smoke: " << name << " ok\n";
      return true;
    } catch (const std::exception& error) {
      std::cerr << "smoke: " << name << " failed: " << error.what() << '\n';
      return false;
    }
  };
  StagedBundle staged;
  bool ok = step("prepare", [&] { staged = PrepareBundle(package, expected, bundle, checks); }) &&
            step("commit and launch check", [&] { CommitBundle(staged, checks); });
  ok = ok && BundleFingerprint(bundle) != old_fingerprint && SignedTeam(bundle) == team &&
       SignatureValid(bundle, fixture.log());
  std::cout << "smoke: installed after update " << BundleVersion(bundle) << " build " << BundleBuild(bundle) << '\n';
  // Quay lui qua đúng đường FinishWithoutPrivileges dùng: lấy khoá đổi chỗ, kiểm bản mới không chạy.
  ok = ok && step("rollback rehearsal", [&] {
         if (!RestorePreviousVersion(staged)) throw std::runtime_error("the new version is still running");
       }) &&
       BundleFingerprint(bundle) == old_fingerprint && SignatureValid(bundle, fixture.log());
  std::cout << "smoke: installed after rollback " << BundleVersion(bundle) << " build " << BundleBuild(bundle)
            << '\n';
  ok = ok && step("second update", [&] {
         staged = PrepareBundle(package, expected, bundle, checks);
         CommitBundle(staged, checks);
         DiscardBackup(staged);
       });
  ok = ok && StagingDirectories(parent).empty() && SwapLockFiles(bundle).empty() &&
       BundleFingerprint(bundle) != old_fingerprint && SignedTeam(bundle) == team;
  std::cout << "smoke: final " << BundleVersion(bundle) << " build " << BundleBuild(bundle) << ", team "
            << (SignedTeam(bundle) == team ? "matches" : "differs") << '\n';
  std::cout << (ok ? "SMOKE OK" : "SMOKE FAILED") << std::endl;
  return ok ? 0 : 1;
}
}  // namespace

int main(int argc, char* argv[]) {
  if (argc == 2 && std::strcmp(argv[1], crossdesk::updater::kUpdateLaunchCheckArgument) == 0)
    return ActAsFixtureApplication();
  // Vai CrossDesk đang mở trong một phiên khác: chạy tới khi bị giết.
  if (argc == 2 && std::strcmp(argv[1], "--fixture-wait") == 0) {
    std::this_thread::sleep_for(std::chrono::minutes(10));
    return 0;
  }
  try {
    if (argc >= 5 && std::strcmp(argv[1], "--smoke") == 0) {
      std::string sha256;
      if (argc == 7 && std::strcmp(argv[5], "--sha256") == 0) sha256 = argv[6];
      return RunSmoke(argv[2], argv[3], argv[4], sha256);
    }
    unsigned seed = std::random_device{}();
    int rounds = 24;
    for (int i = 1; i + 1 < argc; i += 2) {
      if (std::strcmp(argv[i], "--seed") == 0) seed = static_cast<unsigned>(std::stoul(argv[i + 1]));
      if (std::strcmp(argv[i], "--rounds") == 0) rounds = std::stoi(argv[i + 1]);
    }
    return RunTests(seed, rounds);
  } catch (const std::exception& error) {
    std::cerr << "macos_bundle_install_test crashed: " << error.what() << '\n';
    return 1;
  }
}
