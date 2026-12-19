#!/usr/bin/env bash
# Cài đè APK của fork lên tablet của chủ máy qua adb, rồi kiểm phiên bản và app còn chạy sau khi mở.
# Usage: install_android.sh <version | file.apk>
#
# - Với <version>, script lấy APK trong dist/<version>/, hoặc tải từ GitHub release của fork khi chưa có,
#   và so với SHA256SUMS.txt đi kèm.
# - Thiết bị lấy từ CROSSDESK_ANDROID_DEVICE (biến môi trường hoặc release.env, dạng host:port hoặc serial
#   USB); địa chỉ không nằm trong repo và không được in ra. Gỡ lỗi không dây đổi cổng sau mỗi lần bật lại,
#   nên khi cổng cũ không trả lời, script tìm cổng mới trên đúng host đó.
# - Script KHÔNG BAO GIỜ gỡ app, xoá dữ liệu hay cài bản thấp hơn. Khác khoá ký thì dừng: gỡ app làm mất
#   danh tính thiết bị và các kết nối đã lưu, nên việc đó chỉ chủ máy quyết định.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"
# shellcheck source=scripts/release/lib.sh
source "$SCRIPT_DIR/lib.sh"

[[ $# -eq 1 && "$1" != -* ]] || die "Usage: $0 <version | file.apk>"
DEVICE_MODEL="25079RPDCG"
# Android lấy cổng gỡ lỗi không dây từ khoảng cổng tạm của kernel (/proc/sys/net/ipv4/ip_local_port_range).
WIRELESS_PORT_FIRST=32768
WIRELESS_PORT_LAST=60999
WATCH_SECONDS=10

# Biến môi trường thắng release.env, giống cách người dùng ghi đè một lần chạy.
DEVICE_OVERRIDE="${CROSSDESK_ANDROID_DEVICE:-}"
load_release_config
DEVICE="${DEVICE_OVERRIDE:-${CROSSDESK_ANDROID_DEVICE:-}}"
load_android_tools
require_cmd python3 shasum
ADB="$(command -v adb || true)"
ADB="${ADB:-$ANDROID_HOME/platform-tools/adb}"
[[ -x "$ADB" ]] || die "adb is missing; see docs/RELEASE.md, section 2.6"

WORK="$(mktemp -d "${TMPDIR:-/tmp}/crossdesk-install.XXXXXX")"
trap 'rm -rf "$WORK"' EXIT

# "<package> <versionCode> <versionName>" của một APK.
apk_identity() {
    "$ANDROID_BUILD_TOOLS/aapt2" dump badging "$1" </dev/null |
        sed -n "s/^package: name='\([^']*\)' versionCode='\([0-9]*\)' versionName='\([^']*\)'.*/\1 \2 \3/p"
}

# adb với serial đã chọn. Thông báo lỗi của adb có thể mang địa chỉ thiết bị nên được che trước khi in.
device_adb() {
    local result=0
    "$ADB" -s "$SERIAL" "$@" </dev/null 2>"$WORK/adb-error.txt" || result=$?
    [[ "$result" == 0 ]] || sed "s/$SERIAL/<device>/g" "$WORK/adb-error.txt" >&2
    return "$result"
}

is_connected() {
    [[ "$("$ADB" -s "$1" get-state </dev/null 2>/dev/null || true)" == "device" ]]
}

# In các cổng TCP đang mở của host trong khoảng cổng gỡ lỗi không dây.
open_wireless_ports() {
    python3 -I -c '
import concurrent.futures
import socket
import sys

host, first, last = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])


def is_open(port):
    try:
        with socket.create_connection((host, port), timeout=1.5):
            return True
    except OSError:
        return False


ports = range(first, last + 1)
with concurrent.futures.ThreadPoolExecutor(200) as pool:
    for port, found in zip(ports, pool.map(is_open, ports)):
        if found:
            print(port)
' "$1" "$WIRELESS_PORT_FIRST" "$WIRELESS_PORT_LAST" </dev/null
}

# Đặt SERIAL thành thiết bị đang kết nối.
select_device() {
    local host port candidate model matches=()
    if [[ -z "$DEVICE" ]]; then
        while IFS= read -r candidate; do
            model="$("$ADB" -s "$candidate" shell getprop ro.product.model </dev/null 2>/dev/null | tr -d '\r' || true)"
            [[ "$model" != "$DEVICE_MODEL" ]] || matches+=("$candidate")
        done < <("$ADB" devices </dev/null | awk 'NR > 1 && $2 == "device" { print $1 }')
        [[ ${#matches[@]} -eq 1 ]] ||
            die "Found ${#matches[@]} connected $DEVICE_MODEL devices; set CROSSDESK_ANDROID_DEVICE to choose one"
        SERIAL="${matches[0]}"
        return
    fi
    SERIAL="$DEVICE"
    if is_connected "$SERIAL"; then
        return
    fi
    [[ "$DEVICE" =~ ^([^:]+):([0-9]+)$ ]] || die "The configured device is not connected over USB"
    host="${BASH_REMATCH[1]}"
    "$ADB" connect "$DEVICE" </dev/null >/dev/null 2>&1 || true
    if is_connected "$SERIAL"; then
        return
    fi
    log "The configured port does not answer; looking for the new wireless debugging port on the same host"
    while IFS= read -r port; do
        SERIAL="$host:$port"
        "$ADB" connect "$SERIAL" </dev/null >/dev/null 2>&1 || true
        if is_connected "$SERIAL"; then
            log "Found the device on a new port; 'adb devices' shows it, update CROSSDESK_ANDROID_DEVICE"
            return
        fi
    done < <(open_wireless_ports "$host")
    die "Cannot reach the device; check that it is online and that wireless debugging is on"
}

if [[ "$1" == *.apk ]]; then
    APK="$1"
    [[ -s "$APK" ]] || die "APK is missing or empty: $APK"
else
    VERSION="$1"
    validate_version "$VERSION" dry-run
    ASSET="$(asset_name android "$VERSION")"
    SOURCE_DIR="$REPO_ROOT/dist/$VERSION"
    if [[ ! -s "$SOURCE_DIR/$ASSET" ]]; then
        require_cmd gh
        SOURCE_DIR="$WORK/download"
        log "Downloading $ASSET from $FORK_REPO"
        gh release download "$VERSION" -R "$FORK_REPO" -p "$ASSET" -p SHA256SUMS.txt -D "$SOURCE_DIR" </dev/null
    fi
    APK="$SOURCE_DIR/$ASSET"
    EXPECTED_SHA256="$(awk -v asset="$ASSET" '$2 == asset { print $1 }' "$SOURCE_DIR/SHA256SUMS.txt")"
    [[ -n "$EXPECTED_SHA256" && "$(sha256_of "$APK")" == "$EXPECTED_SHA256" ]] ||
        die "$ASSET does not match SHA256SUMS.txt"
fi

IDENTITY="$(apk_identity "$APK")"
read -r PACKAGE VERSION_CODE VERSION_NAME <<<"$IDENTITY"
[[ "$PACKAGE" == "$ANDROID_PACKAGE" && -n "$VERSION_NAME" ]] || die "$APK is not the CrossDesk Android app"
if [[ -n "${VERSION:-}" ]]; then
    [[ "$VERSION_NAME $VERSION_CODE" == "$(python3 -I "$SCRIPT_DIR/android_version.py" "$VERSION")" ]] ||
        die "$ASSET carries version $VERSION_NAME ($VERSION_CODE), which does not belong to $VERSION"
fi
[[ "$(apk_signers "$APK")" == "$FORK_ANDROID_CERT_SHA256" ]] ||
    die "The APK is not signed by the fork release key; nothing was installed"
APK_SHA256="$(sha256_of "$APK")"

SERIAL=""
select_device
MODEL="$(device_adb shell getprop ro.product.model | tr -d '\r')"
[[ "$MODEL" == "$DEVICE_MODEL" ]] || die "The connected device is '$MODEL', not $DEVICE_MODEL; nothing was installed"

# Chép APK đang cài về rồi trả đường dẫn của bản chép; không in gì khi app chưa được cài.
pull_installed() {
    local target="$1" listed path
    listed="$(device_adb shell pm list packages "$ANDROID_PACKAGE" | tr -d '\r')"
    if ! grep -Fxq "package:$ANDROID_PACKAGE" <<<"$listed"; then
        return 0
    fi
    path="$(device_adb shell pm path "$ANDROID_PACKAGE" | tr -d '\r' | sed -n 's/^package:\(.*\/base\.apk\)$/\1/p')"
    [[ -n "$path" ]] || die "Cannot find the installed APK on the device"
    device_adb pull "$path" "$target" >/dev/null
    printf '%s\n' "$target"
}

INSTALLED="$(pull_installed "$WORK/installed.apk")"
if [[ -n "$INSTALLED" ]]; then
    IDENTITY="$(apk_identity "$INSTALLED")"
    read -r _ INSTALLED_CODE INSTALLED_NAME <<<"$IDENTITY"
    INSTALLED_SIGNERS="$(apk_signers "$INSTALLED")"
    if [[ "$INSTALLED_SIGNERS" != "$FORK_ANDROID_CERT_SHA256" ]]; then
        log "Installed $INSTALLED_NAME is signed by $INSTALLED_SIGNERS"
        log "The new APK is signed by $FORK_ANDROID_CERT_SHA256"
        die "Signer mismatch: Android cannot install over this app. Nothing was changed. Removing the app" \
            "loses its device ID and saved connections, so only the owner may decide to do that by hand"
    fi
    [[ "$INSTALLED_CODE" -le "$VERSION_CODE" ]] ||
        die "The device already has the newer $INSTALLED_NAME ($INSTALLED_CODE); nothing was installed"
    log "Installing $VERSION_NAME ($VERSION_CODE) over $INSTALLED_NAME ($INSTALLED_CODE)"
else
    log "Installing $VERSION_NAME ($VERSION_CODE); the app is not on the device yet"
fi
# HyperOS hiện hộp hỏi cho cài qua adb và tự huỷ sau khoảng 12 giây, kể cả khi màn hình tắt hoặc máy khoá.
log "Keep the device unlocked; if it asks whether to install the app, allow it at once"
device_adb install -r "$APK" >"$WORK/install.txt" || {
    sed "s/$SERIAL/<device>/g" "$WORK/install.txt" >&2
    ! grep -Fq INSTALL_FAILED_USER_RESTRICTED "$WORK/adb-error.txt" "$WORK/install.txt" ||
        die "The install was not allowed on the device's screen; nothing was installed." \
            "Unlock the device, run this command again and allow the install when it asks"
    die "adb install failed; the app on the device was left as it was"
}

INSTALLED="$(pull_installed "$WORK/verify.apk")"
[[ -n "$INSTALLED" && "$(sha256_of "$INSTALLED")" == "$APK_SHA256" ]] ||
    die "The APK on the device is not the one that was installed"

log "Launching the app and watching it for $WATCH_SECONDS seconds"
SINCE="$(device_adb shell date '+%m-%d\ %H:%M:%S.000' | tr -d '\r')"
device_adb shell am start -n "$ANDROID_PACKAGE/.MainActivity" >/dev/null
app_pid() {
    { device_adb shell pidof "$ANDROID_PACKAGE" || true; } | tr -d '\r'
}
FIRST_PID=""
for ((attempt = 0; attempt < WATCH_SECONDS && ${#FIRST_PID} == 0; attempt++)); do
    sleep 1
    FIRST_PID="$(app_pid)"
done
[[ -n "$FIRST_PID" ]] || die "The app did not start"
for ((elapsed = 0; elapsed < WATCH_SECONDS; elapsed++)); do
    sleep 1
    [[ "$(app_pid)" == "$FIRST_PID" ]] || die "The app stopped or restarted within $WATCH_SECONDS seconds"
done
# Crash của tiến trình phụ hay của lần mở đầu không phải lúc nào cũng đổi pid, nên đọc cả crash buffer.
CRASHES="$(device_adb logcat -b crash -d -T "$SINCE")"
if grep -Fq "$ANDROID_PACKAGE" <<<"$CRASHES"; then
    die "The app crashed after launch; read 'adb logcat -b crash'"
fi
log "Installed $ANDROID_PACKAGE $VERSION_NAME ($VERSION_CODE), sha256=$APK_SHA256; the app is running"
