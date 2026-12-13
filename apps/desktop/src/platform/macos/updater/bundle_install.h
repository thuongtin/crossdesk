#ifndef _MACOS_BUNDLE_INSTALL_H_
#define _MACOS_BUNDLE_INSTALL_H_

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <stdexcept>
#include <string>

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

// Chuỗi rỗng khi đổi chỗ bundle được bằng quyền hiện tại; ngược lại là đường dẫn đầu tiên chặn
// việc đó (thư mục cha hay thư mục con không ghi được, cờ immutable, sticky bit).
std::string InstallBlocker(const fs::path& bundle);
std::string FileSha256(const fs::path& file);
// Team ID trong chữ ký Developer ID còn hợp lệ của bundle, rỗng với bản chưa ký hay ký ad-hoc.
std::string SignedTeam(const fs::path& bundle);
// Signing identifier của bundle, kể cả bản ký ad-hoc; rỗng khi không đọc được chữ ký.
std::string SigningIdentifier(const fs::path& bundle);
// Chạy bản mới với --update-launch-check, chờ tối đa timeout, so phiên bản in ra.
bool RunLaunchCheck(const fs::path& bundle, const std::string& version,
                    std::chrono::milliseconds timeout = std::chrono::seconds(30));
// Đổi chỗ hai thư mục. atomic=false dùng ba lần rename, cho volume không hỗ trợ RENAME_SWAP.
void SwapDirectories(const fs::path& first, const fs::path& second, bool atomic = true);

// Kiểm quyền ghi, sao chép và kiểm gói, bung payload, kiểm chữ ký và Team ID. Bản đang cài chưa
// bị đụng tới. Lỗi nào cũng xoá sạch thư mục tạm rồi ném BundleInstallError.
StagedBundle PrepareBundle(const fs::path& package, const ExpectedPackage& expected,
                           const fs::path& bundle, const BundleChecks& checks);
// Đổi chỗ rồi chạy thử bản mới. Bản mới không chạy được thì đổi lại, xoá bản mới và ném lỗi.
void CommitBundle(const StagedBundle& staged, const BundleChecks& checks);
// Đưa bản cũ về chỗ sau một lần CommitBundle thành công, rồi xoá thư mục tạm.
void RollBackBundle(const StagedBundle& staged);
// Bản mới đã chạy: xoá bản cũ đang giữ trong thư mục tạm.
void DiscardBackup(const StagedBundle& staged);
// Xoá thư mục tạm cũ hơn max_age do lần cập nhật trước bỏ lại.
void RemoveStaleStaging(const fs::path& bundle, std::chrono::seconds max_age = std::chrono::hours(1));
// Có tiến trình nào đang chạy từ executable chính của bundle hay không.
bool BundleRunning(const fs::path& bundle);
}  // namespace crossdesk::updater::macos

#endif
