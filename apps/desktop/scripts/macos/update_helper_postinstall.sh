#!/bin/bash
# Cài LaunchDaemon giúp các lần cập nhật sau không phải hỏi mật khẩu quản trị, cùng trình gỡ cài.
# Gói .pkg chạy script này bằng root (postinstall gọi nó). Helper chỉ được cài khi ứng dụng
# và helper đều mang chữ ký Developer ID hợp lệ của cùng một team; bản build ad-hoc hay ký
# bởi team khác thì gỡ helper cũ, và trình cập nhật quay về cách hỏi mật khẩu như trước.
# Script không bao giờ làm hỏng lượt cài ứng dụng: lỗi chỉ được ghi ra stderr.
set -u
export LC_ALL=C
export PATH=/usr/bin:/bin:/usr/sbin:/sbin

LABEL=cn.crossdesk.app.update-helper
APP=/Applications/CrossDesk.app
# Vị trí SMJobBless chuẩn trong bundle. Trình dọn dẹp như Mole thấy tệp này thì coi LaunchDaemon
# cùng label là của CrossDesk, không xóa plist như với helper mồ côi.
HELPER_SOURCE="$APP/Contents/Library/LaunchServices/$LABEL"
PLIST_SOURCE="$APP/Contents/Resources/$LABEL.plist"
HELPER_DIR=/Library/PrivilegedHelperTools
DAEMON_DIR=/Library/LaunchDaemons
HELPER="$HELPER_DIR/$LABEL"
PLIST="$DAEMON_DIR/$LABEL.plist"
UNINSTALLER="$HELPER_DIR/cn.crossdesk.app.uninstall"
# installer giải nén phần Scripts của gói đã ký vào thư mục chỉ root ghi được, nên manifest
# SHA-256 và trình gỡ cài ở đây là nguồn tin cậy. Bundle trong /Applications thì không: tài
# khoản admin có thể thay nó mà không cần mật khẩu trong lúc script đang chạy.
SCRIPTS_DIR="$(cd "$(dirname "$0")" && pwd -P)"
MANIFEST="$SCRIPTS_DIR/update_helper.sha256"
UNINSTALLER_SOURCE="$SCRIPTS_DIR/uninstall"
STAGED_HELPER=""
STAGED_PLIST=""
STAGED_UNINSTALLER=""

# Chỉ cài trên ổ hệ thống đang chạy, đúng vị trí cố định mà helper phục vụ.
[[ "${3:-}" == / && "${2%/}" == /Applications ]] || exit 0
[[ "$EUID" -eq 0 ]] || exit 0

cleanup() {
    [[ -z "$STAGED_HELPER" ]] || rm -f "$STAGED_HELPER"
    [[ -z "$STAGED_PLIST" ]] || rm -f "$STAGED_PLIST"
    [[ -z "$STAGED_UNINSTALLER" ]] || rm -f "$STAGED_UNINSTALLER"
}
trap cleanup EXIT

# Helper đang chạy nghĩa là chính nó đang cài gói này qua installer. Không được bootout lúc đó
# vì launchd sẽ giết luôn installer; tiến trình mới sẽ dùng binary mới ở lần khởi động sau.
helper_running() {
    launchctl print "system/$LABEL" 2>/dev/null | grep -Eq '^[[:space:]]*state = running$'
}

remove_helper() {
    rm -f "$PLIST" "$HELPER"
    if launchctl print "system/$LABEL" >/dev/null 2>&1 && ! helper_running; then
        launchctl bootout "system/$LABEL" 2>/dev/null || true
    fi
}

# Thư mục đích phải thuộc root, không phải symlink và không cho nhóm hay người khác ghi.
safe_directory() {
    local directory="$1" owner="" mode=""
    if [[ ! -e "$directory" && ! -L "$directory" ]]; then
        mkdir -m 755 "$directory" && chown root:wheel "$directory" || return 1
    fi
    [[ -d "$directory" && ! -L "$directory" ]] || return 1
    read -r owner mode < <(stat -f '%u %Lp' "$directory") || return 1
    [[ "$owner" == 0 && "$mode" =~ ^[0-7]{3}$ ]] && (( (8#$mode & 8#022) == 0 ))
}

# SHA-256 của một tệp theo manifest mà bước đóng gói ghi ra sau khi ký ứng dụng.
expected_digest() {
    local name="$1" digest="" entry=""
    [[ -f "$MANIFEST" && ! -L "$MANIFEST" ]] || return 1
    while read -r digest entry; do
        if [[ "$entry" == "$name" && "$digest" =~ ^[0-9a-f]{64}$ ]]; then
            echo "$digest"
            return 0
        fi
    done < "$MANIFEST"
    return 1
}

# Chép nguồn vào tệp tạm có sẵn trong thư mục đích rồi so SHA-256 của chính bản chép với
# manifest. Mọi bước kiểm sau đó chạy trên bản chép, nên đổi nguồn giữa chừng không có tác dụng.
copy_checked() {
    local source="$1" temporary="$2" mode="$3" expected="$4" actual=""
    cp "$source" "$temporary" && chown root:wheel "$temporary" && chmod "$mode" "$temporary" || return 1
    actual="$(shasum -a 256 < "$temporary" | cut -d ' ' -f 1)" || return 1
    [[ "$actual" == "$expected" ]]
}

# Trình gỡ cài chạy bằng sudo, nên chỉ chép bản trong phần Scripts của gói vào thư mục của root.
# Script này cài nó dù helper có được cài hay không, vì nó còn gỡ ứng dụng và LaunchAgent.
install_uninstaller() {
    if [[ ! -f "$UNINSTALLER_SOURCE" || -L "$UNINSTALLER_SOURCE" ]] || ! safe_directory "$HELPER_DIR" ||
       ! STAGED_UNINSTALLER="$(mktemp "$UNINSTALLER.XXXXXX")" ||
       ! cp "$UNINSTALLER_SOURCE" "$STAGED_UNINSTALLER" ||
       ! chown root:wheel "$STAGED_UNINSTALLER" || ! chmod 755 "$STAGED_UNINSTALLER" ||
       ! mv -f "$STAGED_UNINSTALLER" "$UNINSTALLER"; then
        echo "CrossDesk uninstaller could not be installed." >&2
        return 0
    fi
    STAGED_UNINSTALLER=""
}

developer_id_requirement() {
    printf 'anchor apple generic and identifier "%s" and certificate leaf[subject.OU] = "%s" and certificate 1[field.1.2.840.113635.100.6.2.6] exists and certificate leaf[field.1.2.840.113635.100.6.1.13] exists' \
        "$1" "$2"
}

# Kiểm chữ ký Developer ID của đúng team và hardened runtime, không dùng --deep.
verify_code() {
    local target="$1" identifier="$2" team="$3"
    codesign --verify --strict -R="$(developer_id_requirement "$identifier" "$team")" \
        "$target" >/dev/null 2>&1 || return 1
    codesign --display --verbose=2 "$target" 2>&1 | grep -Eq '^CodeDirectory .*flags=.*runtime'
}

main() {
    local team="" helper_digest="" plist_digest=""
    install_uninstaller
    if [[ ! -d "$APP" || -L "$APP" || ! -f "$HELPER_SOURCE" || ! -f "$PLIST_SOURCE" ]]; then
        remove_helper
        return 0
    fi
    if ! helper_digest="$(expected_digest "$LABEL")" ||
       ! plist_digest="$(expected_digest "$LABEL.plist")"; then
        echo "CrossDesk update helper skipped: the package has no helper manifest." >&2
        remove_helper
        return 0
    fi
    if ! safe_directory "$HELPER_DIR" || ! safe_directory "$DAEMON_DIR"; then
        echo "CrossDesk update helper skipped: unsafe system folders." >&2
        return 0
    fi
    if ! STAGED_HELPER="$(mktemp "$HELPER.XXXXXX")" || ! STAGED_PLIST="$(mktemp "$PLIST.XXXXXX")"; then
        echo "CrossDesk update helper could not be installed." >&2
        return 0
    fi
    if ! copy_checked "$HELPER_SOURCE" "$STAGED_HELPER" 755 "$helper_digest" ||
       ! copy_checked "$PLIST_SOURCE" "$STAGED_PLIST" 644 "$plist_digest"; then
        echo "CrossDesk update helper skipped: the application does not match the package." >&2
        remove_helper
        return 0
    fi
    # Team lấy từ bản helper đã khớp manifest, tức đúng binary đã ký lúc đóng gói, rồi ứng dụng
    # trong /Applications cũng phải mang chữ ký của team đó.
    team="$(codesign --display --verbose=2 "$STAGED_HELPER" 2>&1 | sed -n 's/^TeamIdentifier=//p')"
    if [[ ! "$team" =~ ^[A-Z0-9]{10}$ ]] ||
       ! verify_code "$STAGED_HELPER" "$LABEL" "$team" ||
       ! verify_code "$APP" cn.crossdesk.app "$team"; then
        echo "CrossDesk update helper skipped: the application is not signed for distribution." >&2
        remove_helper
        return 0
    fi
    # Đổi tên trong cùng thư mục, để launchd không bao giờ thấy tệp dở dang hay chưa kiểm.
    if ! mv -f "$STAGED_HELPER" "$HELPER" || ! mv -f "$STAGED_PLIST" "$PLIST"; then
        echo "CrossDesk update helper could not be installed." >&2
        remove_helper
        return 0
    fi
    if launchctl print "system/$LABEL" >/dev/null 2>&1; then
        # Nạp lại để launchd đọc plist mới, trừ khi chính helper đang chạy lượt cài này.
        helper_running && return 0
        launchctl bootout "system/$LABEL" 2>/dev/null || true
    fi
    # Ngay sau bootout, launchd có thể chưa dọn xong job cũ nên thử lại vài lần.
    local _
    for _ in 1 2 3; do
        launchctl bootstrap system "$PLIST" 2>/dev/null && return 0
        sleep 1
    done
    echo "CrossDesk update helper will start after the next restart." >&2
    return 0
}

main "$@"
exit 0
