/*
 * @Author: DI JUNKUN
 * @Date: 2025-11-11
 * Copyright (c) 2025 by DI JUNKUN, All Rights Reserved.
 */

#ifndef _VERSION_CHECKER_H_
#define _VERSION_CHECKER_H_

#include <nlohmann/json_fwd.hpp>
#include <app_version.h>
#include <variant>
#include "network/https_proxy.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "updater/update_source.h"

namespace crossdesk {

// Máy chủ manifest cập nhật của fork, hiện cạnh thông báo lỗi chứng chỉ khi kiểm tra cập nhật.
inline constexpr char kUpdateServerHost[] = "raw.githubusercontent.com";
static_assert(std::string_view(updater::kManifestOrigin).substr(8) == kUpdateServerHost);
enum class UpdateCheckError { Failed, CertificateVerification };
using UpdateCheckResult = std::variant<UpdateCheckError, VersionInfo>;

// Khoá nền tảng của gói HarmonyOS trong `downloads`, giống đường kiểm phiên bản của bản di động.
inline constexpr char kHarmonyUpdatePlatform[] = "harmony-arm64";

std::optional<VersionInfo> ParseVersionInfo(const nlohmann::json& json);
std::optional<VersionInfo> ParseSignedUpdateManifest(
    const nlohmann::json& manifest, const std::string& platform,
    const std::string& public_key);
// Phiên bản mới nhất của nền tảng đầu tiên có mặt trong `downloads`, theo thứ tự ưu tiên của
// `platforms`. Không có nền tảng nào thì không có bản cập nhật, kể cả khi phiên bản cấp cao nhất
// mới hơn: phiên bản đó có thể thuộc một bản phát hành chỉ có gói của nền tảng khác.
std::optional<VersionInfo> ParsePlatformUpdateManifest(
    const nlohmann::json& manifest, const std::vector<std::string>& platforms);
// Bản cài đặt có khoá công khai và nhận ra gói cài (`platform` khác rỗng) chỉ nhận mục đã ký.
// Ngược lại chỉ báo phiên bản của `platform`, nếu không có thì của `manual_platform`, để tải thủ
// công; kết quả không kèm phong bì cập nhật nên không thể tự cài.
std::optional<VersionInfo> ParseDesktopUpdateManifest(
    const nlohmann::json& manifest, const std::string& platform,
    const std::string& public_key, const std::string& manual_platform = {});
UpdateCheckResult CheckUpdate();
// Kiểm tra qua proxy mạng đầy đủ khi người dùng bật; `proxy.url` rỗng thì kết nối trực tiếp.
UpdateCheckResult CheckUpdateViaProxy(const HttpProxyRoute& proxy);

}  // namespace crossdesk

#endif
