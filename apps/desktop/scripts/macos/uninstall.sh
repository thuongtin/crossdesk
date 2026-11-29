#!/bin/bash
# Gỡ CrossDesk khỏi máy Mac: thoát CrossDesk đang chạy, rồi xoá ứng dụng, helper cập nhật chạy
# bằng root cùng plist của nó, và LaunchAgent khởi động cùng hệ thống của từng người dùng. Cài
# đặt và dữ liệu cá nhân trong thư mục người dùng được giữ lại. Chạy bằng:
#   sudo /Applications/CrossDesk.app/Contents/Resources/uninstall.sh
# Toàn bộ thân script nằm trong các hàm để bash đọc hết trước khi xoá chính bundle chứa nó.
set -u
export LC_ALL=C
export PATH=/usr/bin:/bin:/usr/sbin:/sbin

# PID của mọi tiến trình chạy từ bên trong bundle, kể cả bản mở bằng Finder hay Dock.
application_pids() {
    local bundle="$1" pid="" command=""
    ps -axww -o pid=,comm= | while read -r pid command; do
        if [[ "$command" == "$bundle"/Contents/MacOS/* ]]; then echo "$pid"; fi
    done
}

# Gửi một tín hiệu tới mọi tiến trình trong bundle rồi chờ tối đa số giây cho trước để chúng
# thoát hẳn. LaunchAgent của CrossDesk chỉ có RunAtLoad, nên launchd không mở lại tiến trình.
signal_application() {
    local bundle="$1" signal="$2" seconds="$3" pid=""
    while read -r pid; do
        [[ -z "$pid" ]] || kill "-$signal" "$pid" 2>/dev/null || true
    done <<< "$(application_pids "$bundle")"
    while (( seconds-- > 0 )); do
        sleep 1
        [[ -n "$(application_pids "$bundle")" ]] || return 0
    done
    return 1
}

# Trên macOS, CrossDesk không thoát khi nhận SIGTERM: handler SIGTERM của SDL chỉ ghi nhận yêu
# cầu thoát để SDL_PumpEvents xử lý, mà vòng lặp AppKit do Slint giữ không gọi hàm này. Vẫn gửi
# SIGTERM trước để tiến trình nào xử lý được thì thoát gọn; sau 10 giây mới buộc thoát bằng SIGKILL.
stop_application() {
    local bundle="$1"
    [[ -n "$(application_pids "$bundle")" ]] || return 0
    echo "Quitting CrossDesk..."
    signal_application "$bundle" TERM 10 && return 0
    echo "CrossDesk did not quit; forcing it to quit."
    signal_application "$bundle" KILL 5
}

main() {
    local label=cn.crossdesk.app.update-helper bundle=/Applications/CrossDesk.app
    local account="" uid=""
    if [[ "$EUID" -ne 0 ]]; then
        echo "Run with sudo: sudo $0" >&2
        return 1
    fi
    # Dừng trước khi xoá bất cứ thứ gì, để thất bại ở đây không để lại bản gỡ dở dang.
    if ! stop_application "$bundle"; then
        echo "CrossDesk is still running. Quit it, then run this script again." >&2
        return 1
    fi
    launchctl bootout "system/$label" 2>/dev/null || true
    rm -f "/Library/LaunchDaemons/$label.plist" "/Library/PrivilegedHelperTools/$label"
    while read -r account uid; do
        [[ "$uid" =~ ^[0-9]+$ && "$uid" -ge 500 && "$account" != nobody ]] || continue
        launchctl bootout "gui/$uid/CrossDesk" 2>/dev/null || true
        # Xoá bằng chính danh tính của người dùng để root không đi theo symlink trong thư mục của họ.
        sudo -n -H -u "#$uid" -- /bin/sh -c 'rm -f "$HOME/Library/LaunchAgents/CrossDesk.plist"' \
            2>/dev/null || true
    done < <(dscl . -list /Users UniqueID)
    rm -rf "$bundle"
    pkgutil --forget cn.crossdesk.app >/dev/null 2>&1 || true
    echo "CrossDesk has been removed. Settings in each user's home folder were kept."
}

main "$@"
exit $?
