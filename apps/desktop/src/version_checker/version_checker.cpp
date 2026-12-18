/*
 * @Author: DI JUNKUN
 * @Date: 2025-11-11
 * Copyright (c) 2025 by DI JUNKUN, All Rights Reserved.
 */

#include "version_checker.h"

#include <nlohmann/json.hpp>

#include "network/https_request.h"
#include "rd_log.h"
#include "updater/update_source.h"
#ifndef __OHOS__
#include "updater/update_core.h"
#include "updater/update_platform.h"
#endif

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace crossdesk {

namespace {

using namespace std::chrono_literals;

size_t AppendManifest(char* data, size_t size, size_t count, void* context) {
  auto& body = *static_cast<std::string*>(context);
  constexpr size_t kMaxManifestBytes = 1024 * 1024;
  if (size != 1 || count > kMaxManifestBytes - body.size()) return 0;
  try {
    body.append(data, count);
    return count;
  } catch (...) {
    return 0;
  }
}

bool CanRetryVersionRequest(CURLcode code, long status) {
  if (code == CURLE_HTTP_RETURNED_ERROR) {
    return status == 408 || status == 500 || status == 502 ||
           status == 503 || status == 504;
  }
  return code == CURLE_COULDNT_RESOLVE_HOST || code == CURLE_COULDNT_RESOLVE_PROXY ||
         code == CURLE_COULDNT_CONNECT || code == CURLE_OPERATION_TIMEDOUT ||
         code == CURLE_SSL_CONNECT_ERROR || code == CURLE_SEND_ERROR ||
         code == CURLE_RECV_ERROR || code == CURLE_GOT_NOTHING ||
         code == CURLE_PARTIAL_FILE || code == CURLE_HTTP2 ||
         code == CURLE_HTTP2_STREAM;
}

void LogRequestFailure(CURL* request, int attempt, CURLcode code, long status,
                       size_t received) {
  long connect_status = 0;
  curl_easy_getinfo(request, CURLINFO_HTTP_CONNECTCODE, &connect_status);
  // Elapsed times from the start of the request. A stalled TLS handshake
  // and a stalled body both return CURLE_OPERATION_TIMEDOUT.
  auto elapsed_ms = [request](CURLINFO milestone) {
    curl_off_t us = 0;
    curl_easy_getinfo(request, milestone, &us);
    return us / 1000;
  };
  LOG_WARN("Failed to fetch fork update manifest: attempt={}, curl={} ({}), CONNECT={}, "
           "HTTP={}, bytes={}, tcp_ms={}, tls_ms={}, total_ms={}",
           attempt, static_cast<int>(code), curl_easy_strerror(code), connect_status,
           status, received, elapsed_ms(CURLINFO_CONNECT_TIME_T),
           elapsed_ms(CURLINFO_APPCONNECT_TIME_T), elapsed_ms(CURLINFO_TOTAL_TIME_T));
}

#if defined(__linux__) && !defined(__OHOS__)
bool PathExists(const std::string& path) {
  if (path.empty()) {
    return false;
  }

  std::error_code ec;
  return std::filesystem::exists(path, ec);
}

std::string GetEnvPathIfExists(const char* key) {
  const char* value = std::getenv(key);
  if (!value) {
    return "";
  }

  const std::string path = value;
  return PathExists(path) ? path : "";
}

std::string FindFirstExistingPath(
    const std::vector<std::string>& candidates) {
  for (const auto& candidate : candidates) {
    if (PathExists(candidate)) {
      return candidate;
    }
  }
  return "";
}

bool ConfigureLinuxCaCerts(CURL* request) {
  const std::string ca_file = [&]() {
    const std::string env_path = GetEnvPathIfExists("SSL_CERT_FILE");
    if (!env_path.empty()) {
      return env_path;
    }

    return FindFirstExistingPath({
        "/etc/ssl/certs/ca-certificates.crt",
        "/etc/pki/tls/certs/ca-bundle.crt",
        "/etc/ssl/cert.pem",
        "/etc/pki/ca-trust/extracted/pem/tls-ca-bundle.pem",
    });
  }();

  const std::string ca_dir = [&]() {
    const std::string env_path = GetEnvPathIfExists("SSL_CERT_DIR");
    if (!env_path.empty()) {
      return env_path;
    }

    return FindFirstExistingPath({
        "/etc/ssl/certs",
        "/etc/pki/tls/certs",
        "/etc/openssl/certs",
    });
  }();

  return (ca_file.empty() ||
          curl_easy_setopt(request, CURLOPT_CAINFO, ca_file.c_str()) == CURLE_OK) &&
         (ca_dir.empty() ||
          curl_easy_setopt(request, CURLOPT_CAPATH, ca_dir.c_str()) == CURLE_OK);
}
#endif

#ifndef __OHOS__
// Mục gói thường cùng kiến trúc, dùng để tải thủ công khi PlatformKey không nhận ra gói cài.
// Chỉ Linux cần: PlatformKey trên Windows và macOS không phụ thuộc vào dấu gói bên cạnh tệp chạy,
// còn trên Linux nó bỏ qua cờ portable và trả về rỗng khi thiếu dấu `package-name`, kể cả bản
// portable.
std::string ManualUpdatePlatform() {
#if defined(__linux__) && defined(__aarch64__)
  return "linux-arm64";
#elif defined(__linux__) && defined(__x86_64__)
  return "linux-amd64";
#else
  return {};
#endif
}
#endif

}  // namespace

#ifndef __OHOS__
std::optional<VersionInfo> ParseSignedUpdateManifest(
    const nlohmann::json& manifest, const std::string& platform,
    const std::string& public_key) {
  try {
    const auto& download = manifest.at("downloads").at(platform);
    const auto envelope = download.at("update").dump();
    const auto artifact = updater::VerifyReleaseEnvelope(envelope, public_key, platform);
    // Order by the signed version, never by unsigned top-level patch metadata.
    auto info = ParseVersionInfo(download);
    if (!info || info->version != artifact.version) return std::nullopt;
    const auto notes = ParseVersionInfo(manifest);
    if (notes && notes->version == artifact.version) {
      info->release_name = notes->release_name;
      info->release_notes = notes->release_notes;
    }
    info->patch = -1;
    info->download_url = artifact.url;
    info->update_envelope = envelope;
    return info;
  } catch (const std::exception&) {
    return std::nullopt;
  }
}
#endif

std::optional<VersionInfo> ParsePlatformUpdateManifest(
    const nlohmann::json& manifest, const std::vector<std::string>& platforms) {
  try {
    const auto& downloads = manifest.at("downloads");
    for (const auto& platform : platforms) {
      if (platform.empty()) continue;
      const auto entry = downloads.find(platform);
      if (entry == downloads.end()) continue;
      auto info = ParseVersionInfo(*entry);
      if (!info) return std::nullopt;
      // Ghi chú phát hành ở cấp cao nhất chỉ dùng khi chúng nói về đúng phiên bản này.
      const auto notes = ParseVersionInfo(manifest);
      if (notes && notes->version == info->version) {
        info->release_name = notes->release_name;
        info->release_notes = notes->release_notes;
      }
      return info;
    }
  } catch (const std::exception&) {
  }
  return std::nullopt;
}

#ifndef __OHOS__
std::optional<VersionInfo> ParseDesktopUpdateManifest(
    const nlohmann::json& manifest, const std::string& platform,
    const std::string& public_key, const std::string& manual_platform) {
  if (!public_key.empty() && !platform.empty())
    return ParseSignedUpdateManifest(manifest, platform, public_key);
  // Không có khoá công khai thì không xác minh được chữ ký; không nhận ra gói cài (ví dụ bản Linux
  // tự biên dịch thiếu dấu `package-name`) thì không có nơi để cài. Cả hai trường hợp đều không tự
  // cài: vẫn báo phiên bản mới của nền tảng này, nhưng chỉ mở trang Releases để tải thủ công.
  auto info = ParsePlatformUpdateManifest(manifest, {platform, manual_platform});
  if (info) info->download_url = updater::kReleasePage;
  return info;
}
#endif

namespace {

// Đọc manifest của fork theo đúng loại bản đang chạy, dùng chung cho đường trực tiếp và đường proxy.
UpdateCheckResult ParseForkManifest(const std::string& body) {
  try {
    const auto manifest = nlohmann::json::parse(body);
#if defined(__OHOS__)
    // Bản HarmonyOS chỉ mở trang release, nên chỉ báo khi tag mới thật sự có gói HarmonyOS.
    // Phiên bản cấp cao nhất có thể thuộc bản phát hành chỉ có gói macOS, Windows hay Linux.
    auto info = ParsePlatformUpdateManifest(manifest, {kHarmonyUpdatePlatform});
    if (info) info->download_url = updater::kReleasePage;
#elif CROSSDESK_PORTABLE
    // Bản portable không tự cài đặt mà chỉ mở trang release, nên chỉ báo khi tag mới thật sự có
    // gói cho hệ điều hành và kiến trúc này. Bản fork chỉ phát hành gói cài đặt, vì vậy khi chưa
    // có mục portable thì dùng mục gói cài đặt của cùng nền tảng. Bản Linux portable chạy ngoài
    // gói `.deb` không có dấu `package-name`, nên cuối cùng dùng mục gói thường cùng kiến trúc.
    const auto executable = updater::ExecutablePath();
    auto info = ParsePlatformUpdateManifest(
        manifest, {updater::PlatformKey(executable, true), updater::PlatformKey(executable),
                   ManualUpdatePlatform()});
    if (info) info->download_url = updater::kReleasePage;
#else
    const auto platform = updater::PlatformKey(updater::ExecutablePath());
    auto info = ParseDesktopUpdateManifest(manifest, platform, updater::PublicKey(),
                                           ManualUpdatePlatform());
#endif
    if (info) {
      LOG_INFO("Fetched fork update manifest: latest_version={}", info->version);
      return std::move(*info);
    }
    LOG_WARN("Fork update manifest contains no valid release for this installation");
  } catch (const std::exception& e) {
    LOG_WARN("Failed to parse fork update manifest: {}", e.what());
  }
  return UpdateCheckError::Failed;
}

}  // namespace

UpdateCheckResult CheckUpdateViaProxy(const HttpProxyRoute& proxy) {
  if (!proxy.valid || !InitializeCurl()) return UpdateCheckError::Failed;
  using Clock = std::chrono::steady_clock;
  const auto url = std::string(updater::kManifestOrigin) + updater::kManifestPath;
  // Give a stalled connection one fresh attempt within the original budget.
  // Both attempts use the same route, including an explicitly selected proxy.
  const auto deadline = Clock::now() + 15s;
  for (int attempt = 1; attempt <= 2; ++attempt) {
    const auto remaining =
        std::chrono::duration_cast<std::chrono::seconds>(deadline - Clock::now());
    if (remaining < 1s) break;
    const auto timeout = attempt == 1 ? 8s : remaining;
    // Discard any incomplete body before retrying on a new connection.
    std::string body;
    // Manifest nằm thẳng trên máy chủ của updater::kManifestOrigin nên, dù đi trực tiếp hay qua
    // proxy, không theo chuyển hướng sang máy chủ khác.
    auto request = MakeHttpsRequest(proxy, url, false, static_cast<long>(timeout.count()));
    auto* c = request.get();
    if (!c || curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, AppendManifest) != CURLE_OK ||
        curl_easy_setopt(c, CURLOPT_WRITEDATA, &body) != CURLE_OK) {
      LOG_WARN("Cannot configure fork update manifest request");
      return UpdateCheckError::Failed;
    }
#if defined(__linux__) && !defined(__OHOS__)
    if (!ConfigureLinuxCaCerts(c)) return UpdateCheckError::CertificateVerification;
#endif

    const auto code = curl_easy_perform(c);
    long status = 0;
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status);
    if (code == CURLE_OK && status == 200) return ParseForkManifest(body);

    LogRequestFailure(c, attempt, code, status, body.size());
    if (code == CURLE_PEER_FAILED_VERIFICATION || code == CURLE_SSL_CACERT_BADFILE) {
      return UpdateCheckError::CertificateVerification;
    }
    curl_off_t retry_after = 0;
    curl_easy_getinfo(c, CURLINFO_RETRY_AFTER, &retry_after);
    if (attempt == 2 || retry_after > 0 || !CanRetryVersionRequest(code, status)) break;
    std::this_thread::sleep_for(250ms);
  }
  return UpdateCheckError::Failed;
}

UpdateCheckResult CheckUpdate() { return CheckUpdateViaProxy({}); }

}  // namespace crossdesk
