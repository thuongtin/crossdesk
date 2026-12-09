#!/usr/bin/env bash
set -euo pipefail

if [[ $# -lt 2 || $# -gt 3 ]]; then
    echo "Usage: $0 <app-bundle> <expected-architecture> [expected-sdk-version]" >&2
    exit 2
fi

APP_BUNDLE="$1"
EXPECTED_ARCH="$2"
EXPECTED_SDK_VERSION="${3:-}"
APP_EXECUTABLE="$APP_BUNDLE/Contents/MacOS/CrossDesk"
FRAMEWORKS_DIR="$APP_BUNDLE/Contents/Frameworks"
INFO_PLIST="$APP_BUNDLE/Contents/Info.plist"

if [[ ! -x "$APP_EXECUTABLE" ]]; then
    echo "Missing app executable: $APP_EXECUTABLE" >&2
    exit 1
fi

if ! lipo "$APP_EXECUTABLE" -verify_arch "$EXPECTED_ARCH" >/dev/null 2>&1; then
    echo "Unexpected app architecture; expected $EXPECTED_ARCH" >&2
    lipo -archs "$APP_EXECUTABLE" >&2 || true
    exit 1
fi

if ! otool -l "$APP_EXECUTABLE" | awk '
    $1 == "cmd" { in_rpath = ($2 == "LC_RPATH"); next }
    in_rpath && $1 == "path" && $2 == "@executable_path/../Frameworks" { found = 1 }
    END { exit(found ? 0 : 1) }'; then
    echo "Missing app rpath: @executable_path/../Frameworks" >&2
    exit 1
fi

verify_dependencies() {
    local macho="$1"
    local dependency=""
    local relative_path=""

    while IFS= read -r dependency; do
        case "$dependency" in
            /System/Library/*|/usr/lib/*)
                ;;
            @rpath/*)
                relative_path="${dependency#@rpath/}"
                if [[ ! -f "$FRAMEWORKS_DIR/$relative_path" ]]; then
                    echo "Unbundled dependency in $macho: $dependency" >&2
                    return 1
                fi
                ;;
            @executable_path/../Frameworks/*)
                relative_path="${dependency#@executable_path/../Frameworks/}"
                if [[ ! -f "$FRAMEWORKS_DIR/$relative_path" ]]; then
                    echo "Unbundled dependency in $macho: $dependency" >&2
                    return 1
                fi
                ;;
            @loader_path/*)
                relative_path="${dependency#@loader_path/}"
                if [[ ! -f "$(dirname "$macho")/$relative_path" ]]; then
                    echo "Unbundled dependency in $macho: $dependency" >&2
                    return 1
                fi
                ;;
            *)
                echo "External non-system dependency in $macho: $dependency" >&2
                return 1
                ;;
        esac
    done < <(otool -L "$macho" | tail -n +2 | awk '{ print $1 }')
}

MICROPHONE_PACKAGE="$APP_BUNDLE/Contents/Resources/CrossDeskMicrophone.pkg"
if ! pkgutil --payload-files "$MICROPHONE_PACKAGE" | awk '
    /CrossDeskMicrophone[.]driver\/Contents\/MacOS\/CrossDeskMicrophone$/ { found = 1 }
    END { exit(found ? 0 : 1) }'; then
    echo "The built-in CrossDesk Microphone is missing from the application" >&2
    exit 1
fi

verify_dependencies "$APP_EXECUTABLE"
UPDATER="$APP_BUNDLE/Contents/MacOS/crossdesk_updater"
if [[ ! -x "$UPDATER" ]] || ! lipo "$UPDATER" -verify_arch "$EXPECTED_ARCH" >/dev/null 2>&1; then
    echo "Missing updater or incorrect updater architecture" >&2
    exit 1
fi
# The updater runs outside the bundle during installation, and the update helper
# runs as root from /Library/PrivilegedHelperTools, so neither may rely on
# private frameworks that are being replaced.
verify_system_dependencies() {
    local macho="$1"
    local dependency=""
    while IFS= read -r dependency; do
        case "$dependency" in
            /System/Library/*|/usr/lib/*) ;;
            *) echo "Non-system dynamic dependency in $macho: $dependency" >&2; return 1 ;;
        esac
    done < <(otool -L "$macho" | tail -n +2 | awk '{ print $1 }')
}
verify_system_dependencies "$UPDATER"

HELPER_LABEL="cn.crossdesk.app.update-helper"
# Helper phải nằm ở Contents/Library/LaunchServices/<label>: trình dọn dẹp dựa vào đúng tệp này
# để biết LaunchDaemon có ứng dụng chủ. Bản cũ trong Contents/MacOS khiến Mole xóa plist của helper.
HELPER="$APP_BUNDLE/Contents/Library/LaunchServices/$HELPER_LABEL"
if [[ -e "$APP_BUNDLE/Contents/MacOS/crossdesk_update_helper" ]]; then
    echo "The update helper must not be in Contents/MacOS; expected $HELPER" >&2
    exit 1
fi
HELPER_PLIST="$APP_BUNDLE/Contents/Resources/$HELPER_LABEL.plist"
if [[ ! -x "$HELPER" ]] || ! lipo "$HELPER" -verify_arch "$EXPECTED_ARCH" >/dev/null 2>&1; then
    echo "Missing update helper or incorrect update helper architecture" >&2
    exit 1
fi
verify_system_dependencies "$HELPER"
if ! plutil -lint "$HELPER_PLIST" >/dev/null ||
   [[ "$(/usr/libexec/PlistBuddy -c 'Print :Label' "$HELPER_PLIST")" != "$HELPER_LABEL" ||
      "$(/usr/libexec/PlistBuddy -c 'Print :Program' "$HELPER_PLIST")" != "/Library/PrivilegedHelperTools/$HELPER_LABEL" ||
      "$(/usr/libexec/PlistBuddy -c "Print :MachServices:$HELPER_LABEL" "$HELPER_PLIST")" != true ]]; then
    echo "Invalid update helper launchd property list: $HELPER_PLIST" >&2
    exit 1
fi
# Trình gỡ cài chạy bằng sudo nên phải nằm ở bản root do gói cài ra, không được nằm trong bundle
# mà tài khoản admin sửa được không cần mật khẩu (xem docs/UPDATER.md).
if [[ -e "$APP_BUNDLE/Contents/Resources/uninstall.sh" ]]; then
    echo "The uninstaller must not be inside the bundle: $APP_BUNDLE/Contents/Resources/uninstall.sh" >&2
    exit 1
fi
# The helper and the updater identify each other by these signing identifiers.
verify_identifier() {
    # Capture first: with pipefail, grep -q closing the pipe early can fail codesign.
    local signature=""
    signature="$(codesign --display --verbose=2 "$1" 2>&1 || true)"
    if ! printf '%s\n' "$signature" | grep -Fxq "Identifier=$2"; then
        echo "Unexpected signing identifier for $1; expected $2" >&2
        return 1
    fi
}
verify_identifier "$UPDATER" cn.crossdesk.app.updater
verify_identifier "$HELPER" "$HELPER_LABEL"

SLINT_LIBRARY="$(find "$FRAMEWORKS_DIR" -maxdepth 1 -type f -name 'libslint_cpp*.dylib' -print -quit 2>/dev/null || true)"
if [[ -z "$SLINT_LIBRARY" ]]; then
    echo "The packaged app does not contain libslint_cpp.dylib" >&2
    exit 1
fi

if ! lipo "$SLINT_LIBRARY" -verify_arch "$EXPECTED_ARCH" >/dev/null 2>&1; then
    echo "Unexpected Slint runtime architecture; expected $EXPECTED_ARCH" >&2
    lipo -archs "$SLINT_LIBRARY" >&2 || true
    exit 1
fi
verify_dependencies "$SLINT_LIBRARY"

PLIST_MIN_VERSION="$(/usr/libexec/PlistBuddy -c 'Print :LSMinimumSystemVersion' "$INFO_PLIST")"
BINARY_MIN_VERSION="$(otool -l "$APP_EXECUTABLE" | awk '
    $1 == "cmd" { build_version = ($2 == "LC_BUILD_VERSION"); version_min = ($2 == "LC_VERSION_MIN_MACOSX"); next }
    build_version && $1 == "minos" { print $2; exit }
    version_min && $1 == "version" { print $2; exit }')"
if [[ -z "$BINARY_MIN_VERSION" || "$PLIST_MIN_VERSION" != "$BINARY_MIN_VERSION" ]]; then
    echo "Minimum macOS version mismatch: plist=$PLIST_MIN_VERSION binary=${BINARY_MIN_VERSION:-unknown}" >&2
    exit 1
fi

if [[ -n "$EXPECTED_SDK_VERSION" ]]; then
    verify_sdk_version() {
        local macho="$1"
        local actual_sdk=""
        actual_sdk="$(otool -l "$macho" | awk '
            $1 == "cmd" { build_version = ($2 == "LC_BUILD_VERSION"); next }
            build_version && $1 == "sdk" { print $2; exit }')"
        if [[ "$actual_sdk" != "$EXPECTED_SDK_VERSION" ]]; then
            echo "Unexpected macOS SDK in $macho: expected $EXPECTED_SDK_VERSION, got ${actual_sdk:-unknown}" >&2
            return 1
        fi
    }

    verify_sdk_version "$APP_EXECUTABLE"
    verify_sdk_version "$SLINT_LIBRARY"
fi

codesign --verify --deep --strict --verbose=2 "$APP_BUNDLE"

# A distribution build must not silently fall back to an ad-hoc/development
# identity, omit a secure timestamp, or leave its updater/runtime unsigned.
APP_SIGNATURE="$(codesign --display --verbose=4 "$APP_BUNDLE" 2>&1)"
if [[ "${CROSSDESK_MACOS_SIGN_IDENTITY:--}" != "-" ||
      "$APP_SIGNATURE" == *"Authority=Developer ID Application: "* ]]; then
    EXPECTED_TEAM="$(printf '%s\n' "$APP_SIGNATURE" | sed -n 's/^TeamIdentifier=//p')"
    verify_distribution_signature() {
        local target="$1"
        local signature=""
        codesign --verify --strict --verbose=2 \
            -R='anchor apple generic and certificate 1[field.1.2.840.113635.100.6.2.6] exists and certificate leaf[field.1.2.840.113635.100.6.1.13] exists' \
            "$target"
        signature="$(codesign --display --verbose=4 "$target" 2>&1)"
        if ! printf '%s\n' "$signature" | grep -q '^CodeDirectory .*flags=.*runtime'; then
            echo "Hardened Runtime is missing: $target" >&2
            return 1
        fi
        if ! printf '%s\n' "$signature" | grep -q '^Timestamp='; then
            echo "Secure signing timestamp is missing: $target" >&2
            return 1
        fi
        if ! printf '%s\n' "$signature" | grep -Fxq "TeamIdentifier=$EXPECTED_TEAM"; then
            echo "Signing team mismatch: $target" >&2
            return 1
        fi
        if [[ "${CROSSDESK_MACOS_SIGN_IDENTITY:--}" != "-" ]] &&
           ! printf '%s\n' "$signature" | grep -Fxq "Authority=$CROSSDESK_MACOS_SIGN_IDENTITY"; then
            echo "Unexpected signing identity: $target" >&2
            return 1
        fi
    }

    verify_distribution_signature "$APP_BUNDLE"
    verify_distribution_signature "$UPDATER"
    verify_distribution_signature "$HELPER"
    while IFS= read -r -d '' library; do
        verify_distribution_signature "$library"
    done < <(find "$FRAMEWORKS_DIR" -type f -name '*.dylib' -print0)

    # Notarization rejects the product when the HAL driver nested in the
    # microphone package is ad-hoc signed, so fail here instead of after upload.
    MICROPHONE_EXPANDED="$(mktemp -d "${TMPDIR:-/tmp}/crossdesk-microphone.XXXXXX")"
    trap 'rm -rf "$MICROPHONE_EXPANDED"' EXIT
    pkgutil --expand-full "$MICROPHONE_PACKAGE" "$MICROPHONE_EXPANDED/package"
    MICROPHONE_DRIVER="$(find "$MICROPHONE_EXPANDED/package" -type d -name 'CrossDeskMicrophone.driver' -print -quit)"
    if [[ -z "$MICROPHONE_DRIVER" ]]; then
        echo "The microphone package has no CrossDeskMicrophone.driver" >&2
        exit 1
    fi
    verify_distribution_signature "$MICROPHONE_DRIVER"
    if [[ -n "${CROSSDESK_MACOS_INSTALLER_IDENTITY:-}" ]] &&
       ! pkgutil --check-signature "$MICROPHONE_PACKAGE" 2>/dev/null | grep -q 'Developer ID Installer: '; then
        echo "The microphone package is not signed with a Developer ID Installer identity" >&2
        exit 1
    fi
fi

echo "Verified $APP_BUNDLE ($EXPECTED_ARCH, macOS $BINARY_MIN_VERSION+)"
