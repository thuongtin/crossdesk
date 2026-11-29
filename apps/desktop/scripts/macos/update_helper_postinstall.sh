#!/bin/bash
# Cài LaunchDaemon giúp các lần cập nhật sau không phải hỏi mật khẩu quản trị.
# Gói .pkg chạy script này bằng root (postinstall gọi nó). Helper chỉ được cài khi ứng dụng
# và helper đều mang chữ ký Developer ID hợp lệ của cùng một team; bản build ad-hoc hay ký
# bởi team khác thì gỡ helper cũ, và trình cập nhật quay về cách hỏi mật khẩu như trước.
# Script không bao giờ làm hỏng lượt cài ứng dụng: lỗi chỉ được ghi ra stderr.
set -u
export LC_ALL=C
export PATH=/usr/bin:/bin:/usr/sbin:/sbin

LABEL=cn.crossdesk.app.update-helper
APP=/Applications/CrossDesk.app
HELPER_SOURCE="$APP/Contents/MacOS/crossdesk_update_helper"
PLIST_SOURCE="$APP/Contents/Resources/$LABEL.plist"
HELPER_DIR=/Library/PrivilegedHelperTools
DAEMON_DIR=/Library/LaunchDaemons
HELPER="$HELPER_DIR/$LABEL"
PLIST="$DAEMON_DIR/$LABEL.plist"

# Chỉ cài trên ổ hệ thống đang chạy, đúng vị trí cố định mà helper phục vụ.
[[ "${3:-}" == / && "${2%/}" == /Applications ]] || exit 0
[[ "$EUID" -eq 0 ]] || exit 0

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

# Chép sang tệp tạm trong thư mục đích rồi đổi tên, để launchd không bao giờ thấy tệp dở dang.
install_file() {
    local source="$1" destination="$2" mode="$3" temporary=""
    temporary="$(mktemp "$destination.XXXXXX")" || return 1
    if cp "$source" "$temporary" && chown root:wheel "$temporary" &&
       chmod "$mode" "$temporary" && mv -f "$temporary" "$destination"; then
        return 0
    fi
    rm -f "$temporary"
    return 1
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
    local team=""
    if [[ ! -d "$APP" || -L "$APP" || ! -f "$HELPER_SOURCE" || ! -f "$PLIST_SOURCE" ]]; then
        remove_helper
        return 0
    fi
    team="$(codesign --display --verbose=2 "$APP" 2>&1 | sed -n 's/^TeamIdentifier=//p')"
    if [[ ! "$team" =~ ^[A-Z0-9]{10}$ ]] ||
       ! verify_code "$APP" cn.crossdesk.app "$team" ||
       ! verify_code "$HELPER_SOURCE" "$LABEL" "$team"; then
        echo "CrossDesk update helper skipped: the application is not signed for distribution." >&2
        remove_helper
        return 0
    fi
    if ! plutil -lint "$PLIST_SOURCE" >/dev/null 2>&1 ||
       ! safe_directory "$HELPER_DIR" || ! safe_directory "$DAEMON_DIR"; then
        echo "CrossDesk update helper skipped: unsafe system folders." >&2
        return 0
    fi
    if ! install_file "$HELPER_SOURCE" "$HELPER" 755 || ! install_file "$PLIST_SOURCE" "$PLIST" 644; then
        echo "CrossDesk update helper could not be installed." >&2
        remove_helper
        return 0
    fi
    # Kiểm lại bản đã chép vào thư mục chỉ root ghi được, phòng nguồn bị đổi giữa chừng.
    if ! verify_code "$HELPER" "$LABEL" "$team"; then
        echo "CrossDesk update helper failed verification after installation." >&2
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
