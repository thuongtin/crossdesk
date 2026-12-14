#!/usr/bin/env bash
# Build bộ cài Windows x64 trên máy Windows từ xa qua SSH rồi chép kết quả về bằng scp.
# Usage: build_windows.sh <version> <commit> <dist-dir>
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

HOST="${CROSSDESK_RELEASE_WINDOWS_SSH:-}"
[[ -n "$HOST" ]] || die "Set CROSSDESK_RELEASE_WINDOWS_SSH (for example user@windows-host)"
PORT="${CROSSDESK_RELEASE_WINDOWS_SSH_PORT:-22}"
# Thư mục gốc trên Windows, dùng dấu gạch chéo ngược cho PowerShell và gạch chéo xuôi cho scp.
REMOTE_ROOT="${CROSSDESK_RELEASE_WINDOWS_DIR:-C:\\build\\crossdesk}"
REMOTE_ROOT_SCP="${REMOTE_ROOT//\\//}"

SSH_OPTS=(-o BatchMode=yes -o ServerAliveInterval=30 -o ServerAliveCountMax=20)
require_cmd ssh scp python3
# Tên notes riêng cho mỗi lần chạy để lần chạy khác trên cùng thư mục build không ghi đè notes mà bản
# build đang chạy chưa đọc tới; xoá trên máy Windows khi script kết thúc.
REMOTE_NOTES="release-notes-$(date +%Y%m%d%H%M%S)-$$.md"
STAGING=""
cleanup() {
    ssh "${SSH_OPTS[@]}" -p "$PORT" "$HOST" \
        "powershell -NoProfile -Command \"Remove-Item -Force -ErrorAction SilentlyContinue '$REMOTE_ROOT\\tools\\$REMOTE_NOTES'\"" \
        </dev/null || true
    [[ -z "$STAGING" ]] || rm -rf "$STAGING"
}
trap cleanup EXIT

log "Uploading Windows build script to $HOST:$REMOTE_ROOT"
ssh -n "${SSH_OPTS[@]}" -p "$PORT" "$HOST" \
    "powershell -NoProfile -Command \"New-Item -ItemType Directory -Force -Path '$REMOTE_ROOT\\tools' | Out-Null\""
scp "${SSH_OPTS[@]}" -P "$PORT" "$SCRIPT_DIR/windows/build.ps1" "$HOST:$REMOTE_ROOT_SCP/tools/build.ps1"
# Mục Changes nhúng vào hộp thoại Release Notes của bản build này.
scp "${SSH_OPTS[@]}" -P "$PORT" "$RELEASE_NOTES" "$HOST:$REMOTE_ROOT_SCP/tools/$REMOTE_NOTES"

log "Running Windows build on $HOST"
# Bản publish phải chạy được bước kiểm kết nối signaling; build.ps1 dừng ngay từ đầu nếu phiên SSH
# không elevated, thay vì build xong mới trượt.
REQUIRE_SIGNALING=""
[[ "$MODE" == "publish" ]] && REQUIRE_SIGNALING=" -RequireSignalingCheck"
ssh -n "${SSH_OPTS[@]}" -p "$PORT" "$HOST" \
    "powershell -NoProfile -ExecutionPolicy Bypass -File \"$REMOTE_ROOT\\tools\\build.ps1\" -Root \"$REMOTE_ROOT\" -RepoUrl \"$FORK_URL\" -Commit $COMMIT -Version $VERSION -PublicKey $FORK_UPDATE_PUBLIC_KEY -ReleaseNotes \"$REMOTE_ROOT\\tools\\$REMOTE_NOTES\"$REQUIRE_SIGNALING"

STAGING="$(mktemp -d "${TMPDIR:-/tmp}/crossdesk-release-windows.XXXXXX")"
log "Copying Windows artifacts back"
scp "${SSH_OPTS[@]}" -P "$PORT" -r "$HOST:$REMOTE_ROOT_SCP/out/$VERSION" "$STAGING/"

INSTALLER="$(asset_name windows "$VERSION")"
[[ -s "$STAGING/$VERSION/$INSTALLER" ]] || die "Windows build did not produce $INSTALLER"
# Bản sao gate gồm cả thư mục con usbmmidd_v2 nên phải xoá và chép cả cây.
rm -rf "$DIST_DIR/gate/windows"
mkdir -p "$DIST_DIR/gate/windows" "$DIST_DIR/gate/build-identity"
cp -R "$STAGING/$VERSION/gate/." "$DIST_DIR/gate/windows/"
cp "$STAGING/$VERSION/windows-signing.txt" "$DIST_DIR/gate/windows-signing.txt"
cp "$STAGING/$VERSION/$INSTALLER" "$DIST_DIR/"
# Danh tính của máy Windows (home và tên tài khoản) chỉ nằm trong dist; gate đọc lại tệp này.
WINDOWS_IDENTITY="$DIST_DIR/gate/build-identity/windows.txt"
[[ -s "$STAGING/$VERSION/build-identity.txt" ]] ||
    die "Windows build did not write build-identity.txt; rebuild with the current release scripts"
cp "$STAGING/$VERSION/build-identity.txt" "$WINDOWS_IDENTITY"
if ! python3 -I "$SCRIPT_DIR/build_path_leaks.py" --identity "$WINDOWS_IDENTITY" \
    "$DIST_DIR/gate/windows" "$DIST_DIR/$INSTALLER"; then
    [[ "$MODE" == "publish" ]] && die "Windows artifacts carry build machine paths; see docs/RELEASE.md"
    log "WARNING: Windows artifacts carry build machine paths"
fi
# Kết quả kiểm kết nối signaling do build.ps1 ghi ra; check_conformance.py đọc lại tệp này.
mkdir -p "$DIST_DIR/gate/signaling"
SIGNALING_REPORT="$DIST_DIR/gate/signaling/windows.json"
rm -f "$SIGNALING_REPORT" "$DIST_DIR/gate/signaling/windows.log"
[[ -f "$STAGING/$VERSION/signaling-windows.json" ]] &&
    cp "$STAGING/$VERSION/signaling-windows.json" "$SIGNALING_REPORT"
[[ -f "$STAGING/$VERSION/signaling-check.log" ]] &&
    cp "$STAGING/$VERSION/signaling-check.log" "$DIST_DIR/gate/signaling/windows.log"
if signaling_check_passed "$SIGNALING_REPORT"; then
    log "Windows signaling check passed"
else
    [[ "$MODE" == "publish" ]] &&
        die "The Windows app cannot reach the signaling server; see gate/signaling/windows.json"
    log "WARNING: the Windows app cannot reach the signaling server; see gate/signaling/windows.json"
fi
# Kết quả smoke phát hành (hai bản app nối với nhau qua IP LAN) do build.ps1 ghi ra; check_conformance.py
# kiểm lại số khung, kích thước, input, clipboard và phiên bản.
mkdir -p "$DIST_DIR/gate/release-smoke"
RELEASE_SMOKE_REPORT="$DIST_DIR/gate/release-smoke/windows.json"
rm -f "$RELEASE_SMOKE_REPORT" "$DIST_DIR/gate/release-smoke/windows.log"
[[ -f "$STAGING/$VERSION/release-smoke-windows.json" ]] &&
    cp "$STAGING/$VERSION/release-smoke-windows.json" "$RELEASE_SMOKE_REPORT"
[[ -f "$STAGING/$VERSION/release-smoke.log" ]] &&
    cp "$STAGING/$VERSION/release-smoke.log" "$DIST_DIR/gate/release-smoke/windows.log"
if release_smoke_passed "$RELEASE_SMOKE_REPORT"; then
    log "Windows release smoke passed"
else
    [[ "$MODE" == "publish" ]] &&
        die "Two copies of the Windows app failed the release smoke; see gate/release-smoke/windows.log"
    log "WARNING: two copies of the Windows app failed the release smoke; see gate/release-smoke/windows.log"
fi
log "Windows installer ready: $DIST_DIR/$INSTALLER ($(file_size "$DIST_DIR/$INSTALLER") bytes)"
