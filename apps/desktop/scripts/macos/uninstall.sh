#!/bin/bash
# Gỡ CrossDesk khỏi máy Mac: thoát CrossDesk đang chạy, rồi xoá ứng dụng, helper cập nhật chạy
# bằng root cùng plist của nó, LaunchAgent khởi động cùng hệ thống của từng người dùng, driver micrô
# ảo trong thư mục HAL và cuối cùng là chính script này. Cài đặt và dữ liệu cá nhân trong thư mục
# người dùng được giữ lại.
# Gói .pkg cài script ra vị trí chỉ root ghi được (không nằm trong bundle mà tài khoản admin sửa
# được không cần mật khẩu), nên vẫn chạy được sau khi ứng dụng đã bị chuyển vào Thùng rác:
#   sudo /Library/PrivilegedHelperTools/cn.crossdesk.app.uninstall
# Toàn bộ thân script nằm trong các hàm để bash đọc hết trước khi xoá chính tệp chứa nó.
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
    local uninstaller=/Library/PrivilegedHelperTools/cn.crossdesk.app.uninstall
    local microphone=/Library/Audio/Plug-Ins/HAL/CrossDeskMicrophone.driver microphone_removed=0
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
    # Quyền App Management của macOS có thể chặn cả root xoá một ứng dụng đã ký; khi đó dừng ở
    # đây, giữ biên nhận gói và chính script này để người dùng chạy lại sau khi cấp quyền.
    if ! rm -rf "$bundle" || [[ -e "$bundle" || -L "$bundle" ]]; then
        echo "CrossDesk could not be removed from the Applications folder. Allow your terminal app" \
            "in System Settings > Privacy & Security > App Management, or move CrossDesk to the" \
            "Trash, then run this script again." >&2
        return 1
    fi
    pkgutil --forget cn.crossdesk.app >/dev/null 2>&1 || true
    # Gói micrô ảo là một component riêng (cn.crossdesk.microphone.driver) cài vào thư mục HAL cố
    # định. coreaudiod giữ driver đã nạp tới khi khởi động lại, nên chỉ xoá tệp và báo cho người
    # dùng, không tự khởi động lại coreaudiod (làm vậy cắt âm thanh của mọi ứng dụng đang phát).
    # Xoá không được thì cũng dừng như với ứng dụng ở trên: giữ biên nhận driver và script này để
    # người dùng chạy lại, vì ứng dụng đã bị xoá nên lần chạy sau chỉ còn bước này. rm trượt thì
    # driver vẫn còn đó, nên chỉ cần kiểm tra lại đường dẫn.
    if [[ -e "$microphone" || -L "$microphone" ]]; then
        rm -rf "$microphone"
        if [[ -e "$microphone" || -L "$microphone" ]]; then
            echo "CrossDesk Microphone could not be removed from $microphone." \
                "Resolve the error above, then run this script again." >&2
            return 1
        fi
        microphone_removed=1
    fi
    pkgutil --forget cn.crossdesk.microphone.driver >/dev/null 2>&1 || true
    rm -f "$uninstaller"
    echo "CrossDesk has been removed. Settings in each user's home folder were kept."
    if (( microphone_removed )); then
        echo "The CrossDesk Microphone device disappears after the next restart" \
            "(or after: sudo killall coreaudiod, which briefly interrupts all audio)."
    fi
}

main "$@"
exit $?
