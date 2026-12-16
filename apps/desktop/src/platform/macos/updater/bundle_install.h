#ifndef _MACOS_BUNDLE_INSTALL_H_
#define _MACOS_BUNDLE_INSTALL_H_

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <stdexcept>
#include <string>
#include <vector>

// Cập nhật macOS không cần quyền quản trị. Khi thư mục cài ghi được bằng quyền của chính người
// dùng, bản mới được dựng cạnh bản đang cài (cùng volume), kiểm SHA-256, chữ ký và Team ID, rồi
// đổi chỗ hai bundle bằng một lần rename nguyên tử. Bản cũ được giữ làm bản dự phòng tới khi bản
// mới xác nhận đã chạy. Đường này không bao giờ mở hộp thoại mật khẩu.
//
// Module chỉ dùng Security, CoreFoundation, CommonCrypto và công cụ hệ thống, không phụ thuộc
// update_core hay OpenSSL, để test biên dịch thẳng bằng clang được.
namespace crossdesk::updater::macos {
namespace fs = std::filesystem;

enum class BundleFailure {
  kNotWritable,
  kPackageMismatch,
  kPackageLayout,
  kSignatureInvalid,
  kTeamMissing,
  kTeamMismatch,
  kIdentifierMismatch,
  kLaunchFailed,
  kSwapFailed,
};

class BundleInstallError : public std::runtime_error {
 public:
  BundleInstallError(BundleFailure failure, const std::string& message)
      : std::runtime_error(message), failure_(failure) {}
  BundleFailure failure() const { return failure_; }

 private:
  BundleFailure failure_;
};

// Giá trị lấy từ feed đã ký. sha256 là hex chữ thường.
struct ExpectedPackage {
  std::string version;
  std::string sha256;
  std::uint64_t size = 0;
};

struct BundleChecks {
  // Team ID của ứng dụng đang chạy, đọc lúc chạy từ chữ ký của chính nó. Rỗng nghĩa là bản
  // đang chạy chưa ký Developer ID, khi đó không cập nhật.
  std::string expected_team;
  // Mặc định là SignedTeam và RunLaunchCheck. Test thay bằng hàm giả để thử team lệch và bản mới
  // không chạy được với fixture ký ad-hoc.
  std::function<std::string(const fs::path&)> team_of;
  std::function<bool(const fs::path&, const std::string&)> launch_check;
};

struct StagedBundle {
  fs::path bundle;    // Đường cài, ví dụ /Applications/CrossDesk.app.
  fs::path root;      // Thư mục tạm ẩn cạnh bundle, cùng volume, chỉ chủ sở hữu đọc được.
  fs::path incoming;  // root/<tên bundle>: bản mới trước khi đổi chỗ, bản cũ sau khi đổi chỗ.
  std::string version;
};

// Tiền tố của thư mục tạm cạnh bundle. Finder không hiện thư mục bắt đầu bằng dấu chấm.
inline constexpr char kStagingPrefix[] = ".crossdesk-update-";

// CFBundleVersion mà pkg_arm64.sh ghi cho một phiên bản: v<MAJOR>.<MINOR>.<PATCH>-<BUILD>[-<hậu tố>]
// thành <MAJOR>.<MINOR>.<PATCH*1000+BUILD> (1.7.12-1-20261216 thành 1.7.12001), phiên bản khác dạng
// chỉ bỏ tiền tố "v". Kiểm bundle đã cài phải so theo chuỗi này, không so với chuỗi phiên bản gốc.
std::string MacBundleVersion(const std::string& version);

// Chuỗi rỗng khi đổi chỗ bundle được bằng quyền hiện tại; ngược lại là đường dẫn đầu tiên chặn
// việc đó (thư mục cha hay thư mục con không ghi được, cờ immutable, sticky bit, hoặc volume không
// đổi chỗ hai thư mục nguyên tử được, như HFS+, FAT hay exFAT).
std::string InstallBlocker(const fs::path& bundle);
// Volume chứa directory có hỗ trợ renamex_np(RENAME_SWAP) hay không (APFS có).
bool SupportsAtomicSwap(const fs::path& directory);
std::string FileSha256(const fs::path& file);
// Team ID trong chữ ký Developer ID còn hợp lệ của bundle, rỗng với bản chưa ký hay ký ad-hoc.
std::string SignedTeam(const fs::path& bundle);
// Signing identifier của bundle, kể cả bản ký ad-hoc; rỗng khi không đọc được chữ ký.
std::string SigningIdentifier(const fs::path& bundle);
// Chạy bản mới với --update-launch-check, chờ tối đa timeout, so phiên bản in ra.
bool RunLaunchCheck(const fs::path& bundle, const std::string& version,
                    std::chrono::milliseconds timeout = std::chrono::seconds(30));
// Đổi chỗ hai thư mục bằng một lần renamex_np(RENAME_SWAP). Không có đường dự phòng: hỏng thì
// chưa có gì bị dời, và đường cài không bao giờ vắng app, kể cả khi máy tắt giữa chừng.
void SwapDirectories(const fs::path& first, const fs::path& second);

// Khoá báo rằng một lần cập nhật không cần quyền đang thay bundle. Mỗi lần cập nhật giữ một tệp
// riêng cạnh bundle (.<tên bundle>.update-lock.<pid>.<số>) bằng khoá ghi fcntl trên toàn tệp; tệp chỉ
// mang tên đó khi đã khoá xong và bị xoá trước khi nhả. Mọi người dùng trên máy thấy các tệp này;
// MaintenanceActive đọc chúng, và lần mở CrossDesk thường nào thấy một khoá đang giữ đều tự thoát.
// Khoá tự nhả khi tiến trình chết. Chỉ khoá ghi fcntl mới tính: nó đòi quyền ghi tệp (0644), nên
// người dùng không ghi được thư mục cha không giả được khoá để chặn mọi lần mở app.
class SwapLock {
 public:
  // Chờ tối đa wait khi một lần cập nhật khác đang giữ khoá; hết hạn thì ném kSwapFailed.
  explicit SwapLock(const fs::path& bundle, std::chrono::milliseconds wait = std::chrono::seconds(2));
  ~SwapLock();
  SwapLock(const SwapLock&) = delete;
  SwapLock& operator=(const SwapLock&) = delete;
  const fs::path& path() const { return path_; }

 private:
  void Acquire(const fs::path& bundle, std::chrono::steady_clock::time_point deadline);
  void Forget();
  std::string key_;
  fs::path path_;
  int fd_ = -1;
};
// Các tệp khoá của bundle trong thư mục cha, đang giữ hay còn sót lại.
std::vector<fs::path> SwapLockFiles(const fs::path& bundle);
// Có lần cập nhật nào đang giữ khoá của bundle hay không. Tệp còn sót lại từ một tiến trình đã
// chết, hay tệp chỉ bị flock hoặc khoá đọc, đều là không.
bool SwapLockHeld(const fs::path& bundle);
// Có lần cập nhật nào đang thay bundle chứa executable này (.../X.app/Contents/MacOS/X) không.
// MaintenanceActive hỏi hàm này, nên lần mở CrossDesk thường của mọi người dùng trên máy đều tự
// thoát trong lúc đổi chỗ. Đường dẫn không nằm trong một bundle thì luôn là không.
bool SwapInProgress(const fs::path& executable);

// Kiểm quyền ghi, sao chép và kiểm gói, bung payload, kiểm chữ ký và Team ID. Bản đang cài chưa
// bị đụng tới. Lỗi nào cũng xoá sạch thư mục tạm rồi ném BundleInstallError.
StagedBundle PrepareBundle(const fs::path& package, const ExpectedPackage& expected,
                           const fs::path& bundle, const BundleChecks& checks);
// Giữ SwapLock, kiểm lần cuối rằng không tiến trình nào chạy từ bundle, đổi chỗ rồi chạy thử bản
// mới. Hỏng trước khi đổi chỗ thì xoá thư mục tạm, bản đang cài còn nguyên. Bản mới không chạy
// được thì đổi lại, xoá bản mới và ném lỗi.
void CommitBundle(const StagedBundle& staged, const BundleChecks& checks);
// Đưa bản cũ về chỗ sau một lần CommitBundle thành công, rồi xoá thư mục tạm. Không lấy khoá.
void RollBackBundle(const StagedBundle& staged);
// RollBackBundle trong SwapLock, sau khi chắc không tiến trình nào chạy từ bundle. Trả false và
// không đụng gì khi bản mới đang chạy.
bool RestorePreviousVersion(const StagedBundle& staged);
// Bản mới đã chạy: xoá bản cũ đang giữ trong thư mục tạm.
void DiscardBackup(const StagedBundle& staged);
// Xoá thư mục tạm cũ hơn max_age do lần cập nhật trước bỏ lại.
void RemoveStaleStaging(const fs::path& bundle, std::chrono::seconds max_age = std::chrono::hours(1));
// Có tiến trình nào đang chạy từ executable chính của bundle hay không.
bool BundleRunning(const fs::path& bundle);
}  // namespace crossdesk::updater::macos

#endif
