#include "platform/macos/updater/user_install.h"

#include "platform/macos/updater/bundle_install.h"
#include "platform/macos/updater/privileged_helper.h"
#include "updater/update_core.h"
#include "updater/update_platform.h"

#include <os/log.h>

#include <nlohmann/json.hpp>

#include <chrono>
#include <thread>

namespace crossdesk::updater::macos {
namespace {
// Ghi lại thư mục tạm đang giữ bản cũ để bước kết thúc xoá hoặc đưa nó về.
constexpr char kSwapRecord[] = "bundle-swap.json";

fs::path BundleOf(const fs::path& application) {
  // .../CrossDesk.app/Contents/MacOS/CrossDesk
  return application.parent_path().parent_path().parent_path();
}

void Log(const std::string& message) {
  static const os_log_t updater_log = os_log_create("cn.crossdesk.app.updater", "user-install");
  os_log_error(updater_log, "%{public}s", message.c_str());
}

// Giống helper root: báo sẵn sàng bằng một thư mục rỗng, chờ trình điều phối giữ xong khoá phiên
// của người dùng rồi mới đụng vào bản đang cài.
void PublishReadyAndWait(const fs::path& job) {
  if (!fs::create_directory(job / "ready"))
    throw std::runtime_error("Update readiness was already published");
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(120);
  while (!fs::exists(job / "coordinator-ready")) {
    if (fs::exists(job / "cancel")) throw std::runtime_error("Update cancelled before application exit");
    if (std::chrono::steady_clock::now() >= deadline)
      throw std::runtime_error("Application did not confirm update installation");
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }
  if (!fs::exists(job / "commit")) throw std::runtime_error("Application did not commit the update");
}
}  // namespace

int InstallWithoutPrivileges(const fs::path& job) {
  const auto request = nlohmann::json::parse(ReadText(job / "request.json"));
  const auto application = fs::u8path(request.at("application").get<std::string>());
  if (!SupportedInstallation(application)) throw std::runtime_error("Invalid installation destination");
  const auto bundle = BundleOf(application);
  if (const auto blocker = InstallBlocker(bundle); !blocker.empty()) {
    Log("install location is not writable without administrator rights: " + blocker);
    throw UpdateBlocked(kInstallLocationLocked,
                        "The update helper is not available and CrossDesk cannot replace " + blocker +
                            " without administrator rights");
  }
  const auto artifact = VerifyEnvelope(request.at("envelope").get<std::string>(), PublicKey(),
                                       PlatformKey(application), BuildVersion());
  BundleChecks checks;
  checks.expected_team = CurrentTeamIdentifier();
  // Ghi lại trước khi đụng vào bundle để biết bản cũ còn nguyên hay không nếu cài hỏng.
  const auto previous = InstalledBundleVersion(bundle);
  const auto staged = PrepareBundle(job / artifact.filename,
                                    {artifact.version, artifact.sha256, artifact.size}, bundle, checks);
  bool committing = false;
  try {
    PublishReadyAndWait(job);
    // Phiên của người dùng khác có thể vẫn chạy bản đang cài; không thay bundle dưới chân nó.
    // CommitBundle giữ SwapLock và kiểm lại lần cuối, nên lần mở nào chen vào sau bước này cũng
    // không chạy bản đang bị thay.
    WaitForApplicationExit(application);
    committing = true;
    CommitBundle(staged, checks);
  } catch (const std::exception& error) {
    Log(std::string("user-level update failed: ") + error.what());
    // Trước CommitBundle thì bỏ bản mới ở đây. CommitBundle tự dọn khi hỏng trước lúc đổi chỗ, và
    // tự đưa bản cũ về khi bản mới không chạy.
    if (!committing) DiscardBackup(staged);
    // Ứng dụng chưa thoát: trình điều phối chưa chờ kết quả cài, báo lỗi như cũ.
    if (!fs::exists(job / "coordinator-ready")) throw;
    // Ứng dụng đã thoát: chỉ mở lại khi chắc bản cũ còn nguyên và còn chữ ký hợp lệ.
    if (!committing) return static_cast<int>(InstallResult::kNotStarted);
    return static_cast<int>(VerifiedBundle(bundle, previous) ? InstallResult::kVerifiedAfterFailure
                                                             : InstallResult::kRepairRequired);
  }
  try {
    WriteText(job / kSwapRecord, nlohmann::json{{"bundle", PathUtf8(staged.bundle)},
                                                {"root", PathUtf8(staged.root)},
                                                {"version", staged.version}}.dump());
  } catch (const std::exception& error) {
    // Bản mới đã vào chỗ và chạy thử được; thiếu bản ghi chỉ làm bản cũ nằm lại tới lần dọn sau.
    Log("cannot record the kept previous version at " + staged.root.string() + ": " + error.what());
  }
  return static_cast<int>(InstallResult::kInstalled);
}

bool FinishWithoutPrivileges(const fs::path& job, bool started) {
  if (!fs::exists(job / kSwapRecord)) return false;
  const auto record = nlohmann::json::parse(ReadText(job / kSwapRecord));
  StagedBundle staged;
  staged.bundle = fs::u8path(record.at("bundle").get<std::string>());
  staged.root = fs::u8path(record.at("root").get<std::string>());
  staged.incoming = staged.root / staged.bundle.filename();
  staged.version = record.at("version").get<std::string>();
  // Chỉ nhận thư mục tạm nằm cạnh bundle với đúng tiền tố, do chính lần cập nhật này tạo.
  if (staged.root.parent_path() != staged.bundle.parent_path() ||
      staged.root.filename().string().rfind(kStagingPrefix, 0) != 0)
    throw std::runtime_error("Invalid update swap record");
  fs::remove(job / kSwapRecord);
  if (started) {
    DiscardBackup(staged);
    return false;
  }
  // Bản mới vẫn đang chạy dù chưa xác nhận: không thay bundle dưới chân nó, giữ bản cũ để dọn sau.
  if (!RestorePreviousVersion(staged)) {
    Log("the new version is running but did not confirm startup; keeping " + staged.root.string());
    return false;
  }
  Log("the new version did not start; the previous version was restored");
  return true;
}
}  // namespace crossdesk::updater::macos
