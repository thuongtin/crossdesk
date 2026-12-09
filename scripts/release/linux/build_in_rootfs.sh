#!/usr/bin/env bash
# Chạy bên trong rootfs của image build Linux (bwrap, uid 0 giả lập trong user
# namespace). Các bước bám sát job build-linux (amd64) trong .github/workflows/build.yml.
# Usage: build_in_rootfs.sh <version> <update-public-key> <release-notes.md>
set -euo pipefail

[[ $# -eq 3 ]] || { echo "Usage: $0 <version> <update-public-key> <release-notes.md>" >&2; exit 1; }
VERSION="$1"
PUBLIC_KEY="$2"
# Mục Changes của release notes, nhúng vào hộp thoại Release Notes của app.
RELEASE_NOTES="$3"
[[ -s "$RELEASE_NOTES" ]] || { echo "Missing release notes file: $RELEASE_NOTES" >&2; exit 1; }
OUT_DIR=/out
PACKAGES=(crossdesk crossdesk-virtual-desktop-xfce)

step() {
    printf '[linux %s] %s\n' "$(date +%H:%M:%S)" "$*" >&2
}

cd /workspace

step "Verifying build image"
# Giống bước "Verify Linux build image" của CI: Rust phải khớp đuôi -rust<phiên bản> trong tag của image
# ghim (remote_build.sh truyền tag vào), không theo mặc định của verify-build-image.sh, vì upstream nâng
# mặc định đó (v1.7.9-1: 1.95.0) trước khi fork đổi sang image mới.
[[ "${CROSSDESK_BUILD_IMAGE_TAG:-}" == *-rust?* ]] ||
    { echo "CROSSDESK_BUILD_IMAGE_TAG does not name a Rust version: ${CROSSDESK_BUILD_IMAGE_TAG:-<unset>}" >&2; exit 1; }
EXPECTED_ARCH=amd64 EXPECTED_RUST_VERSION="${CROSSDESK_BUILD_IMAGE_TAG##*-rust}" \
    bash docker/linux-build/verify-build-image.sh

# Giống bước "Ensure Linux desktop build dependencies" của CI: image ghim
# digest chưa có các gói dev này nên cài bổ sung một lần vào rootfs. Trong user
# namespace không chuyển sang user _apt được nên đặt APT::Sandbox::User=root.
# Hai danh sách phải chứa đủ module và gói của CI; gate linux-ci-mirror kiểm điều này.
DESKTOP_MODULES=(dbus-1 'libsystemd >= 245' fribidi libdrm fuse fuse3 wayland-client xkbcommon atspi-2)
PIPEWIRE_HEADERS=(
    /opt/crossdesk-pipewire-sdk/include/pipewire-0.3/pipewire/pipewire.h
    /opt/crossdesk-pipewire-sdk/include/spa-0.2/spa/param/video/format-utils.h
)
has_pipewire_headers() {
    local header
    for header in "${PIPEWIRE_HEADERS[@]}"; do
        [[ -f "$header" ]] || return 1
    done
}
if ! pkg-config --exists "${DESKTOP_MODULES[@]}"; then
    step "Installing the desktop development packages the build image lacks"
    export DEBIAN_FRONTEND=noninteractive
    apt-get -o APT::Sandbox::User=root -qq update
    apt-get -o APT::Sandbox::User=root install -y --no-install-recommends \
        libdbus-1-dev libsystemd-dev libfribidi-dev libdrm-dev libfuse-dev libfuse3-dev \
        libwayland-dev libxkbcommon-dev libatspi2.0-dev
    rm -rf /var/lib/apt/lists/*
fi
if ! has_pipewire_headers; then
    step "Installing the PipeWire SDK"
    install-crossdesk-pipewire-sdk
fi
pkg-config --exists "${DESKTOP_MODULES[@]}" ||
    { echo "Build image is missing development files for: ${DESKTOP_MODULES[*]}" >&2; exit 1; }
has_pipewire_headers || { echo "Build image is missing the PipeWire SDK headers" >&2; exit 1; }

APP_VERSION="${VERSION#v}"
step "Building CrossDesk $APP_VERSION for Linux amd64"
export CROSSDESK_UPDATE_PUBLIC_KEY="$PUBLIC_KEY"
# Ref cũ hơn option CROSSDESK_RELEASE_NOTES (dry-run với --ref) không nhận tham số này, xmake sẽ từ
# chối cấu hình; khi đó build không nhúng notes và gate báo thiếu.
NOTES_ARGS=()
if grep -qs 'option("CROSSDESK_RELEASE_NOTES")' apps/desktop/xmake/options.lua; then
    NOTES_ARGS=(--CROSSDESK_RELEASE_NOTES="$RELEASE_NOTES")
else
    step "WARNING: this commit has no CROSSDESK_RELEASE_NOTES option; the build embeds no release notes"
fi
# Chế độ verbose giúp Xmake 3.1.1 cài phụ thuộc tuần tự, giống CI upstream.
xmake f -v --CROSSDESK_VERSION="$APP_VERSION" --CROSSDESK_UPDATE_PUBLIC_KEY="$PUBLIC_KEY" \
    ${NOTES_ARGS[@]+"${NOTES_ARGS[@]}"} \
    --USE_CUDA=true --USE_WAYLAND=true --cc=gcc-10 --cxx=g++-10 --root -y
xmake b -vy --root crossdesk

step "Packaging .deb files"
bash ./apps/desktop/scripts/linux/pkg_amd64.sh "$VERSION"

for package in "${PACKAGES[@]}"; do
    file="/workspace/${package}-linux-amd64-${VERSION}.deb"
    [[ -s "$file" ]] || { echo "Missing or empty Linux package: $file" >&2; exit 1; }
    verify_dir="$(mktemp -d "/tmp/${package}-glibc.XXXXXX")"
    dpkg-deb --extract "$file" "$verify_dir"
    step "Checking glibc 2.31 baseline for $package"
    bash docker/linux-build/verify-glibc-baseline.sh "$verify_dir" 2.31
    rm -rf "$verify_dir"
done

# App vừa đóng gói phải kết nối được tới signaling server của fork: bắt tay TLS, đăng nhập bằng một
# ID bị từ chối và xin được ID mới (docs/RELEASE.md, mục kiểm kết nối). v1.7.7-6 và v1.7.7-7 qua gate
# cũ trong khi app không kết nối được. Chạy đúng crossdesk-bin và thư viện riêng trong gói, với CA
# của rootfs Ubuntu 20.04. Bước này chỉ ghi báo cáo; build_linux.sh quyết định có dừng hay không.
step "Checking the signaling connection of the packaged app"
rm -f "$OUT_DIR/signaling-linux.json"
# Commit cũ (dry-run với --ref) chưa có chế độ kiểm: chạy app sẽ mở GUI thường. Ghi báo cáo "chưa
# chạy" để gate trượt đúng lý do thay vì khởi động app.
if ! grep -qsF 'kSignalingCheckArgument[] = "--signaling-check"' \
    apps/desktop/src/gui/runtime/signaling_check.h; then
    step "WARNING: this commit has no --signaling-check mode; the signaling check did not run"
    printf '{"format": 1, "platform": "linux", "reached": "none", "ok": false, "skipped": true, "error": "this commit has no --signaling-check mode"}\n' \
        >"$OUT_DIR/signaling-linux.json"
else
    probe_dir="$(mktemp -d /tmp/crossdesk-signaling.XXXXXX)"
    dpkg-deb --extract "/workspace/crossdesk-linux-amd64-${VERSION}.deb" "$probe_dir"
    # /tmp của sandbox mất khi bwrap thoát, nên hồ sơ tạm của probe (log minirtc khi trượt, tên ở
    # log_directory) nằm dưới $OUT_DIR để build_linux.sh chép về cùng báo cáo.
    profile_dir="$OUT_DIR/signaling-profile"
    rm -rf "$profile_dir"
    mkdir -p "$profile_dir"
    env -u LD_PRELOAD -u LD_AUDIT LD_LIBRARY_PATH="$probe_dir/usr/lib/crossdesk" TMPDIR="$profile_dir" \
        timeout --kill-after=10 90 "$probe_dir/usr/lib/crossdesk/crossdesk-bin" \
        --signaling-check "$OUT_DIR/signaling-linux.json" >"$OUT_DIR/signaling-check.log" 2>&1 &&
        step "Signaling check passed" || step "WARNING: the signaling check failed with exit code $?"
    rmdir "$profile_dir" 2>/dev/null || true
    rm -rf "$probe_dir"
fi

# Kiểm tra apt giải được phụ thuộc trên Ubuntu 20.04 như CI. APT::Sandbox::User=root
# vì trong user namespace không chuyển sang user _apt được.
if [[ "${CROSSDESK_RELEASE_SKIP_APT_SIMULATE:-0}" != 1 ]]; then
    step "Simulating apt installation on Ubuntu 20.04"
    apt-get -o APT::Sandbox::User=root -qq update
    for package in "${PACKAGES[@]}"; do
        apt-get -o APT::Sandbox::User=root install --simulate \
            "/workspace/${package}-linux-amd64-${VERSION}.deb" > "$OUT_DIR/apt-simulate-${package}.txt"
    done
    rm -rf /var/lib/apt/lists/*
fi

for package in "${PACKAGES[@]}"; do
    mv "/workspace/${package}-linux-amd64-${VERSION}.deb" "$OUT_DIR/"
done
step "Linux packages ready in $OUT_DIR"
