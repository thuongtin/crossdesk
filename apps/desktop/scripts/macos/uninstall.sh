#!/bin/bash
# Gỡ CrossDesk khỏi máy Mac: ứng dụng, helper cập nhật chạy bằng root cùng plist của nó, và
# LaunchAgent khởi động cùng hệ thống của từng người dùng. Cài đặt và dữ liệu cá nhân trong
# thư mục người dùng được giữ lại. Chạy bằng:
#   sudo /Applications/CrossDesk.app/Contents/Resources/uninstall.sh
# Toàn bộ thân script nằm trong main để bash đọc hết trước khi xoá chính bundle chứa nó.
set -u
export LC_ALL=C
export PATH=/usr/bin:/bin:/usr/sbin:/sbin

main() {
    local label=cn.crossdesk.app.update-helper
    local account="" uid=""
    if [[ "$EUID" -ne 0 ]]; then
        echo "Run with sudo: sudo $0" >&2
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
    rm -rf /Applications/CrossDesk.app
    pkgutil --forget cn.crossdesk.app >/dev/null 2>&1 || true
    echo "CrossDesk has been removed. Settings in each user's home folder were kept."
}

main "$@"
exit $?
