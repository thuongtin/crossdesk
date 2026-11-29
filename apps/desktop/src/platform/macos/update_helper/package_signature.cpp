#include "platform/macos/update_helper/package_signature.h"

#include "platform/macos/updater/privileged_helper.h"
#include "updater/update_core.h"

#include <fcntl.h>
#include <openssl/objects.h>
#include <openssl/x509.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

// libxar bị Apple đánh dấu deprecated nhưng vẫn là thư viện hệ thống đọc định dạng .pkg.
// Ở đây chỉ dùng nó để đọc chứng chỉ trong mục lục đã được pkgutil kiểm.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <xar/xar.h>

#include <cerrno>
#include <memory>
#include <stdexcept>
#include <vector>

namespace crossdesk::updater::macos {
namespace {
constexpr std::size_t kMaxPkgutilOutput = 64 * 1024;
constexpr const char* kDistributionStatus =
    "Status: signed by a developer certificate issued by Apple for distribution";
constexpr const char* kInstallerPrefix = "Developer ID Installer: ";
// Extension đánh dấu chứng chỉ Developer ID Installer, theo tài liệu công khai của Apple.
constexpr const char* kInstallerCertificateOid = "1.2.840.113635.100.6.1.14";

std::string Trim(const std::string& value) {
  const auto first = value.find_first_not_of(" \t\r");
  if (first == std::string::npos) return {};
  const auto last = value.find_last_not_of(" \t\r");
  return value.substr(first, last - first + 1);
}

bool StartsWith(const std::string& value, const std::string& prefix) {
  return value.compare(0, prefix.size(), prefix) == 0;
}

bool IsHexDigit(char c) {
  return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

// Một dòng fingerprint gồm các cặp hex cách nhau đúng một dấu cách.
bool IsFingerprintLine(const std::string& line) {
  if (line.empty() || (line.size() + 1) % 3 != 0) return false;
  for (std::size_t i = 0; i < line.size(); ++i) {
    if (i % 3 == 2 ? line[i] != ' ' : !IsHexDigit(line[i])) return false;
  }
  return true;
}

std::string CheckSignatureOutput(const std::filesystem::path& package) {
  int output[2];
  if (pipe(output)) throw std::runtime_error("Cannot inspect update package signature");
  posix_spawn_file_actions_t actions;
  posix_spawnattr_t attributes;
  posix_spawn_file_actions_init(&actions);
  posix_spawnattr_init(&attributes);
  // Chỉ chuyển cho pkgutil stdin, stdout và stderr; mọi descriptor khác của helper bị đóng.
  posix_spawnattr_setflags(&attributes, POSIX_SPAWN_CLOEXEC_DEFAULT);
  posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
  posix_spawn_file_actions_adddup2(&actions, output[1], STDOUT_FILENO);
  posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
  std::string program = "/usr/sbin/pkgutil";
  std::string option = "--check-signature";
  std::string path = package.string();
  std::string locale = "LC_ALL=C";
  std::string search = "PATH=/usr/bin:/bin:/usr/sbin:/sbin";
  char* argv[] = {program.data(), option.data(), path.data(), nullptr};
  char* envp[] = {locale.data(), search.data(), nullptr};
  pid_t pid = -1;
  const int spawned = posix_spawn(&pid, program.c_str(), &actions, &attributes, argv, envp);
  posix_spawn_file_actions_destroy(&actions);
  posix_spawnattr_destroy(&attributes);
  close(output[1]);
  if (spawned != 0) {
    close(output[0]);
    throw std::runtime_error("Cannot run the package signature check");
  }
  std::string text;
  bool oversized = false;
  char buffer[4096];
  while (true) {
    const ssize_t count = read(output[0], buffer, sizeof(buffer));
    if (count < 0 && errno == EINTR) continue;
    if (count <= 0) break;
    if (text.size() + static_cast<std::size_t>(count) > kMaxPkgutilOutput) {
      oversized = true;
      kill(pid, SIGKILL);
      break;
    }
    text.append(buffer, static_cast<std::size_t>(count));
  }
  close(output[0]);
  int status = 0;
  while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
  if (oversized || !WIFEXITED(status) || WEXITSTATUS(status) != 0)
    throw std::runtime_error("Update package signature check failed");
  return text;
}
}  // namespace

std::string ParseInstallerSignature(const std::string& output, const std::string& team) {
  if (!IsTeamIdentifier(team)) throw std::runtime_error("Invalid team identifier");
  std::vector<std::string> lines;
  std::size_t start = 0;
  while (start <= output.size()) {
    const auto end = output.find('\n', start);
    lines.push_back(Trim(output.substr(start, end == std::string::npos ? std::string::npos
                                                                         : end - start)));
    if (end == std::string::npos) break;
    start = end + 1;
  }
  int statuses = 0;
  bool distribution = false;
  int leaves = 0;
  std::size_t leaf = 0;
  for (std::size_t i = 0; i < lines.size(); ++i) {
    if (StartsWith(lines[i], "Status:")) {
      ++statuses;
      distribution = lines[i] == kDistributionStatus;
    }
    if (StartsWith(lines[i], "1. ")) {
      ++leaves;
      leaf = i;
    }
  }
  if (statuses != 1 || !distribution)
    throw std::runtime_error("Update package is not signed for distribution");
  if (leaves != 1) throw std::runtime_error("Unexpected update package certificate chain");
  const auto name = lines[leaf].substr(3);
  const std::string suffix = " (" + team + ")";
  if (name.size() <= std::string(kInstallerPrefix).size() + suffix.size() ||
      !StartsWith(name, kInstallerPrefix) ||
      name.compare(name.size() - suffix.size(), suffix.size(), suffix) != 0)
    throw std::runtime_error("Update package was not signed by this application's team");
  for (std::size_t i = leaf + 1; i < lines.size(); ++i) {
    if (StartsWith(lines[i], "2. ") || StartsWith(lines[i], "---")) break;
    if (lines[i] != "SHA256 Fingerprint:") continue;
    std::string fingerprint;
    for (std::size_t j = i + 1; j < lines.size() && IsFingerprintLine(lines[j]); ++j) {
      for (const char c : lines[j]) {
        if (c != ' ') fingerprint += static_cast<char>(c >= 'A' && c <= 'F' ? c - 'A' + 'a' : c);
      }
    }
    if (fingerprint.size() != 64) break;
    return fingerprint;
  }
  throw std::runtime_error("Missing update package certificate fingerprint");
}

void VerifyInstallerCertificate(const std::uint8_t* der, std::size_t length,
                                const std::string& team) {
  if (!der || !length || length > 64 * 1024)
    throw std::runtime_error("Invalid update package certificate");
  const unsigned char* cursor = der;
  std::unique_ptr<X509, decltype(&X509_free)> certificate(
      d2i_X509(nullptr, &cursor, static_cast<long>(length)), X509_free);
  if (!certificate || cursor != der + length)
    throw std::runtime_error("Invalid update package certificate");
  const X509_NAME* subject = X509_get_subject_name(certificate.get());
  int units = 0;
  bool matches = false;
  for (int index = X509_NAME_get_index_by_NID(subject, NID_organizationalUnitName, -1);
       index >= 0; index = X509_NAME_get_index_by_NID(subject, NID_organizationalUnitName, index)) {
    ++units;
    unsigned char* text = nullptr;
    const int size = ASN1_STRING_to_UTF8(
        &text, X509_NAME_ENTRY_get_data(X509_NAME_get_entry(subject, index)));
    if (size >= 0) {
      matches = std::string(reinterpret_cast<const char*>(text), static_cast<std::size_t>(size)) == team;
      OPENSSL_free(text);
    }
  }
  if (units != 1 || !matches)
    throw std::runtime_error("Update package certificate belongs to another team");
  std::unique_ptr<ASN1_OBJECT, decltype(&ASN1_OBJECT_free)> installer(
      OBJ_txt2obj(kInstallerCertificateOid, 1), ASN1_OBJECT_free);
  if (!installer || X509_get_ext_by_OBJ(certificate.get(), installer.get(), -1) < 0)
    throw std::runtime_error("Update package certificate is not a Developer ID Installer certificate");
}

void VerifyPackageSignature(const std::filesystem::path& package, const std::string& team) {
  const auto fingerprint = ParseInstallerSignature(CheckSignatureOutput(package), team);
  xar_t archive = xar_open(package.c_str(), READ);
  if (!archive) throw std::runtime_error("Cannot read update package signature");
  struct Closer {
    xar_t value;
    ~Closer() { xar_close(value); }
  } closer{archive};
  int signatures = 0;
  for (xar_signature_t signature = xar_signature_first(archive); signature;
       signature = xar_signature_next(signature)) {
    const std::uint8_t* data = nullptr;
    std::uint32_t length = 0;
    if (xar_signature_get_x509certificate_count(signature) < 1 ||
        xar_signature_get_x509certificate_data(signature, 0, &data, &length) != 0 || !data ||
        !length)
      throw std::runtime_error("Unreadable update package signature");
    // Mọi chữ ký trong gói phải dùng đúng chứng chỉ lá mà pkgutil vừa đánh giá.
    if (Sha256(std::string(reinterpret_cast<const char*>(data), length)) != fingerprint)
      throw std::runtime_error("Update package signatures use different certificates");
    VerifyInstallerCertificate(data, length, team);
    ++signatures;
  }
  if (!signatures) throw std::runtime_error("Update package is not signed");
}
}  // namespace crossdesk::updater::macos

#pragma clang diagnostic pop
