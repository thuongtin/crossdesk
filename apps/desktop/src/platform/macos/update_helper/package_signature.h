#ifndef _MACOS_PACKAGE_SIGNATURE_H_
#define _MACOS_PACKAGE_SIGNATURE_H_

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>

namespace crossdesk::updater::macos {
// Đọc output của `pkgutil --check-signature` (LC_ALL=C) và trả về fingerprint SHA-256 viết
// thường của chứng chỉ lá. Ném lỗi khi gói không được ký để phát hành bởi Developer ID
// Installer của đúng team.
std::string ParseInstallerSignature(const std::string& output, const std::string& team);

// Kiểm chứng chỉ lá dạng DER: đúng một OU bằng team và có extension Developer ID Installer.
void VerifyInstallerCertificate(const std::uint8_t* der, std::size_t length,
                                const std::string& team);

// Kiểm gói bằng ba lớp: pkgutil đánh giá chữ ký và chuỗi tin cậy, mọi chữ ký trong xar
// phải dùng đúng chứng chỉ lá mà pkgutil đã đánh giá, và chứng chỉ đó thuộc đúng team.
// Gói phải nằm trong thư mục mà chỉ root ghi được để không đổi được giữa các bước kiểm.
void VerifyPackageSignature(const std::filesystem::path& package, const std::string& team);
}  // namespace crossdesk::updater::macos

#endif
