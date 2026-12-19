#!/usr/bin/env bash
# Build, ký và kiểm APK Android arm64-v8a ngay trên máy Mac đang chạy release.
# Usage: build_android.sh <version> <commit> <dist-dir>
#
# - Keystore và mật khẩu nằm ngoài repo, chỉ được truyền bằng đường dẫn tệp. Mọi bản phát hành phải dùng
#   lại đúng keystore này: Android từ chối cài đè APK ký bằng khoá khác (docs/RELEASE.md, mục 2.6).
# - Toàn bộ việc biên dịch chạy ngoài thư mục home. OpenSSL, glib và các chuỗi __FILE__ của thư viện C++
#   nhúng đường dẫn tuyệt đối lúc build vào libcrossdesk_android.so, nên clone, cache xmake, package và
#   cả đường dẫn tới SDK đều phải là đường dẫn trung tính.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
# shellcheck source=scripts/release/lib.sh
source "$SCRIPT_DIR/lib.sh"

[[ $# -eq 3 ]] || die "Usage: $0 <version> <commit> <dist-dir>"
VERSION="$1"
COMMIT="$2"
mkdir -p "$3"
DIST_DIR="$(cd "$3" && pwd)"
BUILD_ROOT="${CROSSDESK_RELEASE_ANDROID_DIR:-/Users/Shared/crossdesk-android}"
SRC_DIR="$BUILD_ROOT/src"
KEYSTORE="${CROSSDESK_ANDROID_KEYSTORE:-$HOME/.private_keys/crossdesk-android-release.p12}"
PASSWORD_FILE="${CROSSDESK_ANDROID_KEYSTORE_PASSWORD_FILE:-$HOME/.private_keys/crossdesk-android-release.password}"
KEY_ALIAS="${CROSSDESK_ANDROID_KEY_ALIAS:-crossdesk-release}"

[[ "$(uname -s)" == "Darwin" ]] || die "The Android build runs on the release Mac"
validate_version "$VERSION" "${CROSSDESK_RELEASE_MODE:-dry-run}"
[[ "$COMMIT" =~ ^[0-9a-f]{40}$ ]] || die "Commit must be a full SHA"
require_cmd git xmake python3 unzip shasum
load_android_tools

# Các bước dưới đây dừng trước khi build lâu nếu phiên bản hay khoá ký không dùng được.
VERSION_VALUES="$(python3 -I "$SCRIPT_DIR/android_version.py" "$VERSION")"
read -r VERSION_NAME VERSION_CODE <<<"$VERSION_VALUES"
for secret in "$KEYSTORE" "$PASSWORD_FILE"; do
    [[ -f "$secret" && ! -L "$secret" && -O "$secret" ]] ||
        die "Android signing file is missing: $(basename "$secret"); see docs/RELEASE.md, section 2.6"
    [[ "$(stat -f '%Lp' "$secret")" == "600" ]] || die "$(basename "$secret") must have mode 600"
done
KEY_CERT_SHA256="$("$JAVA_HOME/bin/keytool" -exportcert -keystore "$KEYSTORE" -alias "$KEY_ALIAS" \
    -storepass:file "$PASSWORD_FILE" </dev/null | shasum -a 256 | awk '{print $1}')"
[[ "$KEY_CERT_SHA256" == "$FORK_ANDROID_CERT_SHA256" ]] ||
    die "The Android keystore does not hold the fork release key; installed apps would refuse the update"

[[ "$BUILD_ROOT/" != "$HOME"/* ]] ||
    die "CROSSDESK_RELEASE_ANDROID_DIR must be outside the home folder: the native library embeds its path"
# /Users/Shared cho mọi tài khoản ghi, nên thư mục build phải thuộc tài khoản này và không ai khác vào được.
mkdir -p "$BUILD_ROOT"
[[ -d "$BUILD_ROOT" && ! -L "$BUILD_ROOT" && -O "$BUILD_ROOT" ]] ||
    die "$BUILD_ROOT must be a directory owned by the build account"
chmod 700 "$BUILD_ROOT"
mkdir -p "$BUILD_ROOT/xmake" "$BUILD_ROOT/packages"
ln -sfn "$ANDROID_HOME" "$BUILD_ROOT/sdk"

log "Preparing $SRC_DIR at $COMMIT"
prepare_clone "$SRC_DIR" "$COMMIT"
# prepare_clone xoá mọi tệp không được theo dõi; package native nằm ngoài clone để lần sau dùng lại.
mkdir -p "$SRC_DIR/apps/android/.native"
ln -s "$BUILD_ROOT/packages" "$SRC_DIR/apps/android/.native/packages"

# Môi trường sạch: công cụ của Homebrew trên PATH làm các package host của xmake (python, meson) dò nhầm
# thư viện của Homebrew. CROSSDESK_* cũng không được lọt vào, vì Gradle đọc CROSSDESK_SOURCE_TAG.
log "Building the unsigned APK $VERSION_NAME ($VERSION_CODE)"
(
    cd "$SRC_DIR/apps/android"
    env -i HOME="$HOME" USER="$(id -un)" LOGNAME="$(id -un)" LANG=en_US.UTF-8 \
        PATH=/usr/bin:/bin:/usr/sbin:/sbin TMPDIR="${TMPDIR:-/tmp}" JAVA_HOME="$JAVA_HOME" \
        ANDROID_HOME="$BUILD_ROOT/sdk" XMAKE_BIN="$(command -v xmake)" XMAKE_GLOBALDIR="$BUILD_ROOT/xmake" \
        ./gradlew --no-daemon --console=plain -PcrossdeskVersionName="$VERSION_NAME" \
        -PcrossdeskVersionCode="$VERSION_CODE" :app:assembleRelease </dev/null
)

WORK="$(mktemp -d "${TMPDIR:-/tmp}/crossdesk-android.XXXXXX")"
trap 'rm -rf "$WORK"' EXIT
# Kiểm máy chủ mặc định và kênh cập nhật trước khi ký: ref còn mặc định của upstream thì không được có APK
# mang chữ ký của fork, kể cả khi dry-run.
UNSIGNED_APK="$SRC_DIR/apps/android/app/build/outputs/apk/release/app-release-unsigned.apk"
python3 -I -B "$SCRIPT_DIR/check_conformance.py" --unsigned-apk "$UNSIGNED_APK" ||
    die "The unsigned APK does not use the fork's server and update feed; nothing was signed"

log "Aligning and signing"
"$ANDROID_BUILD_TOOLS/zipalign" -P 16 -f 4 "$UNSIGNED_APK" "$WORK/aligned.apk"
"$ANDROID_BUILD_TOOLS/apksigner" sign --ks "$KEYSTORE" --ks-type PKCS12 --ks-key-alias "$KEY_ALIAS" \
    --ks-pass "file:$PASSWORD_FILE" --v4-signing-enabled false --out "$WORK/signed.apk" "$WORK/aligned.apk" </dev/null

log "Verifying the signed APK"
"$ANDROID_BUILD_TOOLS/zipalign" -c -P 16 4 "$WORK/signed.apk"
[[ "$(apk_signers "$WORK/signed.apk")" == "$FORK_ANDROID_CERT_SHA256" ]] ||
    die "The signed APK does not carry exactly the fork release certificate"
python3 -B "$SRC_DIR/apps/android/test/verify_apk.py" "$WORK/signed.apk" --aapt2 "$ANDROID_BUILD_TOOLS/aapt2" \
    --version-name "$VERSION_NAME" --version-code "$VERSION_CODE"

# Không tệp nào trong APK được mang thư mục home hay tên tài khoản của máy build; release.sh kiểm lại
# bằng danh tính ghi ở đây.
mkdir -p "$DIST_DIR/gate/build-identity"
printf 'home=%s\naccount=%s\n' "$HOME" "$(id -un)" >"$DIST_DIR/gate/build-identity/android.txt"
unzip -q "$WORK/signed.apk" -d "$WORK/unpacked"
python3 -I "$SCRIPT_DIR/build_path_leaks.py" "$WORK/unpacked" ||
    die "The APK carries build machine paths; see docs/RELEASE.md"

ASSET="$(asset_name android "$VERSION")"
mv "$WORK/signed.apk" "$DIST_DIR/$ASSET"
log "Built $ASSET: versionName=$VERSION_NAME versionCode=$VERSION_CODE sha256=$(sha256_of "$DIST_DIR/$ASSET")"
