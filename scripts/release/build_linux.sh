#!/usr/bin/env bash
# Build hai gói .deb Linux amd64 trên máy Linux từ xa qua SSH rồi chép kết quả về bằng scp.
# Máy từ xa chỉ cần git, python3, bwrap (bubblewrap) và user namespace không đặc quyền.
# Usage: build_linux.sh <version> <commit> <dist-dir>
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
# shellcheck source=scripts/release/lib.sh
source "$SCRIPT_DIR/lib.sh"

[[ $# -eq 3 ]] || die "Usage: $0 <version> <commit> <dist-dir>"
VERSION="$1"
COMMIT="$2"
DIST_DIR="$3"
MODE="${CROSSDESK_RELEASE_MODE:-dry-run}"
RELEASE_NOTES="$DIST_DIR/INSTALLED_RELEASE_NOTES.md"
[[ -s "$RELEASE_NOTES" ]] || die "Missing $RELEASE_NOTES; run the build through release.sh"

HOST="${CROSSDESK_RELEASE_LINUX_SSH:-}"
[[ -n "$HOST" ]] || die "Set CROSSDESK_RELEASE_LINUX_SSH (for example user@linux-host)"
PORT="${CROSSDESK_RELEASE_LINUX_SSH_PORT:-22}"
# Đường dẫn tương đối được tính từ thư mục home của user SSH.
REMOTE_ROOT="${CROSSDESK_RELEASE_LINUX_DIR:-build/crossdesk}"
REMOTE_ROOT="${REMOTE_ROOT#\~/}"
[[ "$REMOTE_ROOT" =~ ^[A-Za-z0-9._/-]+$ ]] || die "Unsupported CROSSDESK_RELEASE_LINUX_DIR: $REMOTE_ROOT"
SKIP_APT_SIMULATE=0
[[ "${CROSSDESK_RELEASE_SKIP_APT_SIMULATE:-0}" == 1 ]] && SKIP_APT_SIMULATE=1

SSH_OPTS=(-o BatchMode=yes -o ServerAliveInterval=30 -o ServerAliveCountMax=20)
require_cmd ssh scp

log "Uploading Linux build scripts to $HOST:$REMOTE_ROOT/tools"
ssh -n "${SSH_OPTS[@]}" -p "$PORT" "$HOST" "mkdir -p '$REMOTE_ROOT/tools/linux'"
scp -q "${SSH_OPTS[@]}" -P "$PORT" "$SCRIPT_DIR/lib.sh" "$HOST:$REMOTE_ROOT/tools/lib.sh"
scp -q "${SSH_OPTS[@]}" -P "$PORT" \
    "$SCRIPT_DIR/linux/remote_build.sh" \
    "$SCRIPT_DIR/linux/build_in_rootfs.sh" \
    "$SCRIPT_DIR/linux/fetch_image_rootfs.py" \
    "$HOST:$REMOTE_ROOT/tools/linux/"
# Mục Changes nhúng vào hộp thoại Release Notes; remote_build.sh đưa nó vào rootfs build rồi xoá khi
# kết thúc. Tên riêng cho mỗi lần chạy để lần chạy khác trên cùng thư mục build (sẽ bị khoá từ chối)
# không ghi đè notes mà bản build đang chạy chưa đọc tới.
REMOTE_NOTES="release-notes-$(date +%Y%m%d%H%M%S)-$$.md"
scp -q "${SSH_OPTS[@]}" -P "$PORT" "$RELEASE_NOTES" "$HOST:$REMOTE_ROOT/tools/linux/$REMOTE_NOTES"

log "Running Linux build on $HOST"
# Máy Linux dùng chung với việc khác nên build chạy ở mức ưu tiên thấp nhất.
ssh "${SSH_OPTS[@]}" -p "$PORT" "$HOST" \
    "CROSSDESK_RELEASE_SKIP_APT_SIMULATE=$SKIP_APT_SIMULATE nice -n 19 bash '$REMOTE_ROOT/tools/linux/remote_build.sh' '$REMOTE_ROOT' '$VERSION' '$COMMIT' '$REMOTE_NOTES'" \
    </dev/null

STAGING="$(mktemp -d "${TMPDIR:-/tmp}/crossdesk-release-linux.XXXXXX")"
trap 'rm -rf "$STAGING"' EXIT
log "Copying Linux artifacts back"
scp -q "${SSH_OPTS[@]}" -P "$PORT" -r "$HOST:$REMOTE_ROOT/out/$VERSION" "$STAGING/"

mkdir -p "$DIST_DIR/gate/linux" "$DIST_DIR/gate/build-identity"
rm -f "$DIST_DIR/gate/linux/"*
# Gói được build trong rootfs riêng với HOME=/root, nhưng mã nguồn và cache vẫn nằm dưới home của
# user SSH, nên gate cũng tìm home và tên tài khoản đó trong các gói. Tệp chỉ nằm trong dist.
ssh "${SSH_OPTS[@]}" -p "$PORT" "$HOST" 'printf "home=%s\naccount=%s\n" "$HOME" "$(id -un)"' \
    </dev/null >"$DIST_DIR/gate/build-identity/linux.txt"
cp "$STAGING/$VERSION/"apt-simulate-*.txt "$DIST_DIR/gate/linux/" 2>/dev/null || true
# Kết quả kiểm kết nối signaling do build_in_rootfs.sh ghi ra; check_conformance.py đọc lại tệp này.
mkdir -p "$DIST_DIR/gate/signaling"
SIGNALING_REPORT="$DIST_DIR/gate/signaling/linux.json"
rm -rf "$SIGNALING_REPORT" "$DIST_DIR/gate/signaling/linux.log" "$DIST_DIR/gate/signaling/linux-profile"
[[ -f "$STAGING/$VERSION/signaling-linux.json" ]] &&
    cp "$STAGING/$VERSION/signaling-linux.json" "$SIGNALING_REPORT"
[[ -f "$STAGING/$VERSION/signaling-check.log" ]] &&
    cp "$STAGING/$VERSION/signaling-check.log" "$DIST_DIR/gate/signaling/linux.log"
# Khi trượt, hồ sơ tạm của probe (thư mục log_directory trong báo cáo) được giữ lại ở đây.
[[ -d "$STAGING/$VERSION/signaling-profile" ]] &&
    cp -R "$STAGING/$VERSION/signaling-profile" "$DIST_DIR/gate/signaling/linux-profile"
if signaling_check_passed "$SIGNALING_REPORT"; then
    log "Linux signaling check passed"
else
    [[ "$MODE" == "publish" ]] &&
        die "The Linux app cannot reach the signaling server; see gate/signaling/linux.json"
    log "WARNING: the Linux app cannot reach the signaling server; see gate/signaling/linux.json"
fi
while IFS= read -r asset; do
    [[ -s "$STAGING/$VERSION/$asset" ]] || die "Linux build did not produce $asset"
    cp "$STAGING/$VERSION/$asset" "$DIST_DIR/"
    log "Linux package ready: $DIST_DIR/$asset ($(file_size "$DIST_DIR/$asset") bytes)"
done < <(platform_assets linux "$VERSION")
