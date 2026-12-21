# Phát hành CrossDesk Postcard (macOS, Windows, Linux, Android)

Tài liệu này mô tả quy trình phát hành lặp lại được cho fork `thuongtin/crossdesk`. Mọi bước
đều chạy bằng `scripts/release/release.sh` từ một máy Mac Apple Silicon; bản Windows và Linux
được build trên máy từ xa qua SSH rồi chép về bằng `scp`, còn APK Android build ngay trên máy Mac.

- Mặc định là **dry-run**: build, ký (nếu đã cấu hình), đóng gói, chạy fork-conformance gate và
  tạo checksum trong `dist/<version>/`. Không tạo tag, release, không sửa feed.
- Chỉ khi truyền `--publish` mới tạo GitHub release trên `thuongtin/crossdesk` và cập nhật feed
  `crossdesk-desktop-update.json` trên nhánh `desktop-updates`.
- Upstream `kunkundi/crossdesk` chỉ để đọc. Script không bao giờ ghi vào upstream; mã nguồn được
  clone từ `https://github.com/thuongtin/crossdesk` (submodule `minirtc` vẫn lấy theo URL ghi trong
  `.gitmodules`, chỉ đọc).

## 1. Thành phần

| File | Việc làm |
| --- | --- |
| `scripts/release/release.sh` | Điểm vào: chọn commit, build song song bốn nền tảng, gate, checksum, publish |
| `scripts/release/build_macos.sh` | Build, ký, notarize và kiểm tra gói `.pkg` ngay trên máy Mac |
| `scripts/release/build_windows.sh` + `windows/build.ps1` | Build bộ cài NSIS trên máy Windows qua SSH |
| `scripts/release/build_linux.sh` + `linux/*` | Build hai gói `.deb` trong bubblewrap trên máy Linux qua SSH |
| `scripts/release/build_android.sh` | Build, ký và kiểm APK arm64-v8a ngay trên máy Mac (xem mục 2.6) |
| `scripts/release/android_version.py` | Đổi tag thành `versionName` và `versionCode` của APK (xem mục 3) |
| `scripts/release/install_android.sh` | Cài đè APK lên tablet của chủ máy qua adb (xem bước 6 của mục 4) |
| `scripts/release/test_android_release.py` | Unit test cho phần Android: phiên bản, gate APK, mục feed và script cài với adb giả |
| `scripts/release/installed_release_notes.py` | Tách mục `## Changes` của release notes để nhúng vào hộp thoại Release Notes của app |
| `scripts/release/test_installed_release_notes.py` | Unit test của `installed_release_notes.py` (xem bước 3 của mục 4) |
| `scripts/release/check_conformance.py` | Fork-conformance gate trên file thực thi trong từng gói |
| `scripts/release/build_path_leaks.py` | Tìm thư mục home và tên tài khoản của máy build trong artifact (xem [Đường dẫn của máy build](#đường-dẫn-của-máy-build)) |
| `scripts/release/test_build_path_leaks.py` | Unit test của `build_path_leaks.py` |
| `apps/desktop/xmake/build_paths.lua` | Option `CROSSDESK_REMAP_BUILD_PATHS`: đổi thư mục home của máy build thành `~` lúc biên dịch |
| `scripts/release/make_release_feed.py` | Ký payload Ed25519 và sinh feed mới, không push |
| `scripts/release/publish.sh` | Tạo release, đọc lại asset, công bố, rồi mới cập nhật feed |
| `scripts/release/release.env.example` | Mẫu cấu hình máy build và tên identity ký |

Asset của một release `v<VERSION>`:

| Nền tảng | Asset | Khoá trong feed |
| --- | --- | --- |
| macOS 13+ arm64 | `crossdesk-macos-arm64-v<VERSION>.pkg` | `macos-arm64` |
| Windows x64 | `crossdesk-win-x64-v<VERSION>.exe` | `windows-x64` |
| Linux amd64 | `crossdesk-linux-amd64-v<VERSION>.deb` | `linux-amd64` |
| Linux amd64 (desktop ảo XFCE) | `crossdesk-virtual-desktop-xfce-linux-amd64-v<VERSION>.deb` | `linux-amd64-virtual-desktop-xfce` |
| Android 8.0+ arm64-v8a | `crossdesk-android-arm64-v<VERSION>.apk` | `android-arm64` |
| Checksum | `SHA256SUMS.txt` | |

Tên asset và khoá feed phải khớp `ExpectedFilename()` và `PlatformKey()` trong
`apps/desktop/src/updater/update_core.cpp`, nên Linux dùng `amd64` (không phải `x64`). Tên APK và khoá
`android-arm64` phải khớp `apps/android/app/src/main/java/cn/crossdesk/mobile/AppUpdatePackage.java`.

## 2. Chuẩn bị một lần

### 2.1. Máy Mac chạy release

- Xcode (có `xcrun`, `productbuild`, `notarytool`, `stapler`), Homebrew, `xmake`, `gh` đã
  `gh auth login` với quyền ghi vào `thuongtin/crossdesk`.
- `pkg-config` trên `PATH` (`brew install pkgconf`). Runner macOS của GitHub có sẵn, máy Mac
  thường thì không; thiếu nó thì meson của gói libsoup không tìm thấy glib và build dừng.
- OpenSSL 3 trở lên đứng trước trên `PATH` (`brew install openssl@3`). `/usr/bin/openssl` của
  macOS là LibreSSL, không có `pkeyutl -rawin` nên không ký feed được.
- Hai identity cùng Team ID trong một keychain thuộc search list của user (keychain đăng nhập
  hoặc keychain riêng):
  - "Developer ID Application" để ký app (`security find-identity -v -p codesigning`).
  - "Developer ID Installer" để ký gói `.pkg` (`security find-identity -v -p basic`). Thiếu
    identity này thì `--publish` dừng, dry-run chỉ build gói chưa ký.
- **Không ghi họ tên hay Team ID vào file commit nào** (script, tài liệu, CI, PR, commit message).
  Đặt `CROSSDESK_MACOS_SIGN_IDENTITY=auto` và `CROSSDESK_MACOS_INSTALLER_IDENTITY=auto` trong
  `release.env` để `build_macos.sh` tự lấy tên lúc chạy; nhiều identity cùng loại thì nó dừng và
  khi đó mới ghi tên đầy đủ vào `release.env` (file ngoài repo). Họ tên và Team ID được thay bằng
  `<redacted>` trong log; `gate/macos-signing.txt` chỉ ghi kết quả kiểm.
- Keychain riêng có thể khoá lại sau mỗi lần khởi động máy. Chủ máy tự mở bằng
  `security unlock-keychain <keychain>`; script không hỏi hay gõ mật khẩu. Trước khi ký,
  `build_macos.sh` kiểm trạng thái khoá mà không bật hộp thoại (trong phiên GUI, codesign trên
  keychain đang khoá sẽ bật hộp thoại xin mở khoá thay vì báo `errSecInternalComponent`), rồi thử
  ký một bản sao `/usr/bin/true` trước khi build.
- Notarize bằng **khoá API App Store Connect** (cách chính): file `.p8` nằm ngoài repo, cùng Key ID
  và Issuer ID, khai báo qua `CROSSDESK_MACOS_NOTARY_KEY`, `CROSSDESK_MACOS_NOTARY_KEY_ID`,
  `CROSSDESK_MACOS_NOTARY_ISSUER` trong `release.env`. Có thể nạp từ một file env riêng ngoài repo
  (xem `release.env.example`). Kiểm tra bằng
  `xcrun notarytool history --key <file.p8> --key-id <KEYID> --issuer <ISSUER_ID>`.
  Profile notarytool (`CROSSDESK_MACOS_NOTARY_PROFILE`) chỉ là phương án dự phòng khi không đặt
  khoá API, vì profile trong keychain từng mất sau khi khởi động lại máy.
- Trước khi gửi Apple, `build_macos.sh` kiểm mọi Mach-O trong app mang Team ID của identity và có
  Hardened Runtime (log chỉ ghi `ok`/`MISMATCH`). `sign_app.sh` ký từ trong ra ngoài, không dùng
  `codesign --deep` để ký.
- Khoá bí mật Ed25519 ký feed cập nhật cũng nằm trên máy này (xem mục 2.5).

### 2.2. Máy Windows x64

- OpenSSH Server, đăng nhập bằng khoá (script dùng `BatchMode=yes`).
- `git`, Visual Studio 2022 có workload C++, `xmake`, NSIS (`makensis` trên `PATH`), LLVM
  (`clang-cl`, cần cho `libyuv`), Windows PowerShell 5.1.
- Thư mục build riêng `C:\build\crossdesk` (không dùng chung với bản clone làm việc). Script tự
  clone fork vào `src`, đặt plugin NSIS (INetC ghim SHA-256) trong `tools` và nạp qua
  `NSISCONFDIR`, nên phần build không cần quyền admin. CUDA 12.6.3 lấy qua gói xmake như CI upstream.
- Bước kiểm kết nối signaling (mục kiểm kết nối ở Bước 4) chạy `crossdesk.exe`, mà tệp này đòi
  quyền admin, và thêm một rule firewall tạm. Vì vậy `--publish` cần phiên SSH elevated (tài khoản
  SSH thuộc nhóm Administrators, OpenSSH cấp token đầy đủ). `build.ps1` kiểm việc này ngay từ đầu
  và dừng trước khi build. Dry-run vẫn chạy được với tài khoản thường: bộ cài vẫn được build và chép
  về, còn báo cáo kiểm ghi `skipped` và gate trượt ở mục đó.
- Bộ cài hiện **chưa ký Authenticode** (fork chưa có chứng thư số). Windows SmartScreen sẽ cảnh
  báo khi cài tay. Trình cập nhật trong app vẫn kiểm chữ ký Ed25519, kích thước và SHA-256 của
  feed nên bản tải về qua app vẫn được xác thực. File `gate/windows-signing.txt` ghi trạng thái
  Authenticode của từng lần build.

### 2.3. Máy Linux x86_64

- WSL2 hoặc máy thật, có `git`, `python3`, `bubblewrap` (`bwrap`), `flock`, `sha256sum` và cho
  phép user namespace không đặc quyền (`unshare -r id` chạy được). Không cần Docker hay `sudo`.
- Lần đầu, `linux/fetch_image_rootfs.py` tải image build của upstream
  `crossdesk/ubuntu20.04:buildenv-cuda12.6.3-gcc10-cmake3.31.6-pipewire0.3.48-xmake3.1.1-rust1.92.0`
  theo đúng digest ghim trong `lib.sh`, kiểm SHA-256 từng layer rồi bung thành rootfs (khoảng 13 GB)
  trong `~/build/crossdesk/rootfs/<digest>`. Lần build đầu cũng cài bổ sung `libdbus-1-dev`,
  `libdrm-dev`, `libfuse-dev`, `libfuse3-dev` vào rootfs giống bước "Ensure Wayland and clipboard
  build dependencies" của CI. Dự trù khoảng 40 GB trống.
- Build chạy trong `bwrap` với uid 0 giả lập (user namespace), mạng của máy, mã nguồn ở
  `/workspace`. Gói `.deb` được kiểm mức glibc 2.31 và `apt-get install --simulate` trên Ubuntu
  20.04 như CI (kết quả trong `gate/linux/`).
- Muốn đổi image, cập nhật `LINUX_BUILD_IMAGE_*` trong `lib.sh` (lấy digest manifest
  `linux/amd64` mới) rồi xoá rootfs cũ.

### 2.4. File cấu hình

```bash
mkdir -p ~/.config/crossdesk
cp scripts/release/release.env.example ~/.config/crossdesk/release.env
chmod 600 ~/.config/crossdesk/release.env
# Sửa host SSH, thư mục, tên identity và đường dẫn khoá cho đúng máy của bạn.
```

File cấu hình chỉ chứa tên host, đường dẫn và tên identity. Không đưa mật khẩu, token hay nội
dung khoá vào đây. Có thể trỏ tới file khác bằng `CROSSDESK_RELEASE_CONFIG=<path>`.

### 2.5. Khoá ký feed cập nhật (Ed25519)

- Khoá bí mật ở `~/.private_keys/crossdesk-update-ed25519.pem` trên máy macOS phát hành,
  `chmod 600`, nằm ngoài mọi repo. Khai báo qua `CROSSDESK_UPDATE_PRIVATE_KEY_FILE` trong
  `release.env`. Không in, không chép, không commit file này. Chỉ `make_release_feed.py` đọc nó
  để ký và không bao giờ in nội dung.
- Khoá công khai (32 byte, hex) nằm ở `FORK_UPDATE_PUBLIC_KEY` trong `scripts/release/lib.sh`.
  Ba bản build nhúng nó qua `CROSSDESK_UPDATE_PUBLIC_KEY`, gate kiểm nó có mặt trong mọi file thực
  thi, và `make_release_feed.py` dùng nó để tự kiểm từng chữ ký vừa tạo.
- Kiểm khoá bí mật khớp khoá công khai mà không in khoá bí mật: lệnh sau phải in đúng giá trị
  trong `lib.sh`.

  ```bash
  openssl pkey -in ~/.private_keys/crossdesk-update-ed25519.pem -pubout -outform DER | tail -c 32 | xxd -p -c 64
  ```

- **Đổi khoá ngày 26.11.2026, có hiệu lực từ v1.7.7-3.** Khoá cũ ký feed của v1.7.7-1 và v1.7.7-2
  không còn trên máy phát hành nên đã tạo cặp khoá mới. Hệ quả:
  - Máy đang chạy v1.7.7-1 hoặc v1.7.7-2 nhúng khoá công khai cũ, nên không kiểm được chữ ký của
    feed mới và không tự cập nhật lên v1.7.7-3. Những máy đó phải tải và cài v1.7.7-3 bằng tay
    **một lần**. Từ v1.7.7-3 trở đi cập nhật qua app bình thường.
  - Release notes của v1.7.7-3 phải ghi rõ điều này. Bản nháp do `release.sh` sinh đã có sẵn câu
    nhắc trong phần `## Downloads`; giữ câu đó ở các bản sau.
  - Bản đầu tiên ký bằng khoá mới nên build đủ ba nền tảng để mọi mục trong feed mang chữ ký mới.
    Mục của nền tảng không build được giữ nguyên với chữ ký cũ, chỉ máy bản cũ đọc được mục đó.
- Nếu khoá bí mật bị mất hoặc lộ: tạo cặp mới bằng
  `( umask 077; set -C; openssl genpkey -algorithm ED25519 -out ~/.private_keys/crossdesk-update-ed25519.pem )`
  (đổi tên hoặc chuyển khoá cũ đi trước), cập nhật `FORK_UPDATE_PUBLIC_KEY`, rồi coi mọi bản đã cài
  như ở trên: phải cài tay một lần. Chủ máy tự quyết định việc sao lưu khoá bí mật ra nơi an toàn.

### 2.6. Android: SDK, thư mục build và khoá ký APK

APK build trên chính máy Mac chạy release. Script dùng các đường dẫn mặc định dưới đây, đổi được trong
`release.env`.

- JDK 21 (`brew install openjdk@21`) và `xmake` từ 3.1.1.
- Android SDK ở `~/Library/Android/sdk`. Tải Command-line Tools từ trang chính thức
  <https://developer.android.com/studio#command-line-tools-only>, so SHA-256 ghi trên trang đó, đặt vào
  `~/Library/Android/sdk/cmdline-tools/latest` rồi cài đúng các gói cần dùng (khoảng 3,3 GB):

  ```bash
  export JAVA_HOME=/opt/homebrew/opt/openjdk@21/libexec/openjdk.jdk/Contents/Home
  ~/Library/Android/sdk/cmdline-tools/latest/bin/sdkmanager --licenses
  ~/Library/Android/sdk/cmdline-tools/latest/bin/sdkmanager \
    "platforms;android-36.1" "build-tools;36.0.0" "ndk;28.2.13676358" "platform-tools"
  ```

- Thư mục build `/Users/Shared/crossdesk-android` (`CROSSDESK_RELEASE_ANDROID_DIR`) phải nằm **ngoài thư
  mục home**. OpenSSL, glib và các chuỗi `__FILE__` nhúng đường dẫn tuyệt đối lúc build vào
  `libcrossdesk_android.so`, mà NDK không có option đổi đường dẫn như bản desktop. Thư mục này giữ clone
  của fork, cache xmake và package native, nên lần build sau chỉ mất vài phút; xoá nó thì lần kế build
  lại toàn bộ phụ thuộc.
- Khoá ký APK là **một** keystore PKCS12 tự ký dành riêng cho fork:
  `~/.private_keys/crossdesk-android-release.p12` (alias `crossdesk-release`), mật khẩu ở
  `~/.private_keys/crossdesk-android-release.password`. Cả hai `chmod 600`, nằm ngoài mọi repo, không
  in, không chép, không commit. Script chỉ truyền đường dẫn tệp mật khẩu cho `keytool` và `apksigner`.
- SHA-256 của chứng thư (công khai) nằm ở `FORK_ANDROID_CERT_SHA256` trong `scripts/release/lib.sh`.
  `build_android.sh` so keystore với giá trị này trước khi build, gate so lại trên APK, và
  `install_android.sh` so trên cả APK lẫn bản đang cài.
- `build_android.sh` kiểm máy chủ mặc định và kênh cập nhật trong APK **trước khi ký**
  (`check_conformance.py --unsigned-apk`). Ref còn mặc định của upstream thì build dừng, kể cả khi
  dry-run, nên không có APK nào mang chữ ký của fork mà trỏ server khác.
- **Mọi bản phát hành phải dùng lại đúng keystore này.** Android từ chối cài đè APK ký bằng khoá khác,
  và gỡ app để cài lại thì mất danh tính thiết bị, mật khẩu và các kết nối đã lưu. Không tạo keystore
  mới khi tệp cũ còn. Chủ máy tự quyết định việc sao lưu cả hai tệp ra nơi an toàn; mất chúng thì mọi
  máy đã cài phải gỡ app một lần.
- APK chính thức của CrossDesk ký bằng khoá của upstream, nên bản của fork không cài đè lên nó được và
  ngược lại. Vì vậy app của fork chỉ kiểm cập nhật trên feed của fork, không bao giờ mời tải APK của
  upstream (`ForkDefaults.java`).

## 3. Quy ước phiên bản

- Tag và tên asset: `v<MAJOR.MINOR.PATCH>-<BUILD>-<YYYYMMDD>`, ví dụ `v1.7.7-3-20261126`.
- Giữ nguyên phiên bản ngữ nghĩa thì **tăng `BUILD`** mỗi lần phát hành; đổi ngày đơn thuần
  không làm bản mới "mới hơn" với trình cập nhật. Không bao giờ dùng lại tag hay ghi đè asset đã
  công bố, kể cả khi release lỗi: phát hành số build mới. `BUILD` tối đa 999 (xem
  `CFBundleVersion` bên dưới); `release.sh` từ chối số lớn hơn.
- Phiên bản nhúng trong app (`CROSSDESK_VERSION`) và phiên bản trong feed bỏ tiền tố `v`
  (`1.7.7-3-20261126`), giống các bản fork đã phát hành.
- Gói macOS phải có `CFBundleVersion` và `pkg-ref` dạng `<MAJOR>.<MINOR>.<PATCH*1000+BUILD>`
  (ví dụ `1.7.7003` của bản `v1.7.7-3-20261126`), còn `CFBundleShortVersionString` là
  `<MAJOR.MINOR.PATCH>`. Apple chỉ đọc tối đa ba số nguyên của `CFBundleVersion`, nên giá trị
  này mã hoá đúng thứ tự của trình cập nhật (số phiên bản rồi tới `BUILD`, không xét ngày) để
  macOS Installer nâng cấp đúng. `v1.7.7-1` và `v1.7.7-2` từng ghi `1.7.7.20261125.<BUILD>`,
  mà macOS chỉ đọc thành `1.7.7`, nhỏ hơn `1.7.7003`. `make_release_feed.py` và
  `make_fork_update_manifest.py` kiểm giá trị này; `--publish` dừng trước khi tạo release nếu
  giá trị sai.
- APK ghi `versionName` là `<MAJOR.MINOR.PATCH>-<BUILD>` (ví dụ `1.7.13-2`) và `versionCode` là
  `MAJOR*100000000 + MINOR*1000000 + PATCH*1000 + BUILD` (ví dụ `107013002`). Android chỉ cho cài đè khi
  `versionCode` không giảm, nên giá trị này phải tăng đúng thứ tự của trình cập nhật; `MINOR` và `PATCH`
  tối đa lần lượt là 99 và 999. `android_version.py` là nơi duy nhất tính hai giá trị này và từ chối số
  vượt giới hạn; `versionCode` trong `apps/android/gradle.properties` là của upstream và bị ghi đè.
- Dry-run có thể dùng chữ thay cho ngày, ví dụ `v1.7.7-3-dryrun`; dạng này không bao giờ được
  publish (trình cập nhật chỉ chấp nhận phiên bản gồm chữ số, dấu chấm và gạch ngang).

## 4. Quy trình phát hành

### Bước 1: Chọn phiên bản và chuẩn bị commit

1. Mọi thay đổi cần phát hành đã merge vào `mcp` của fork qua cổng merge của fork (Codex review
   sạch trên đúng head, 0 thread review chưa giải quyết, build local trên ba máy, xem
   [Đồng bộ upstream](UPSTREAM_SYNC.md#quy-tắc-pr)). GitHub Actions trên fork đã tắt, nên không chờ CI.
2. Xem release gần nhất để chọn số build tiếp theo:

   ```bash
   gh release list -R thuongtin/crossdesk --limit 5
   ```

3. Release luôn build đúng commit đầu của `origin/mcp` tại thời điểm chạy (script hỏi GitHub,
   không dùng bản clone làm việc). Không push gì thêm vào `mcp` trong lúc đang phát hành.

### Bước 2: Dry-run

```bash
scripts/release/release.sh v1.7.7-3-20261126
# Hoặc chỉ một phần: --platforms macos,linux; build commit/nhánh khác: --ref <sha>
```

Bốn nền tảng build song song. Kết quả trong `dist/v1.7.7-3-20261126/`:

- Các asset ở bảng mục 1 và `SHA256SUMS.txt`.
- `gate/CONFORMANCE.txt`: kết quả fork-conformance gate cho từng file thực thi. Gate kiểm cả chuỗi
  ASCII và UTF-16LE:
  - mọi file thực thi (app, `crossdesk_updater` và trên macOS helper `cn.crossdesk.app.update-helper`) chứa
    khoá công khai cập nhật của fork và
    đường dẫn release `/thuongtin/crossdesk/releases` (trình cập nhật của fork chỉ nhận URL
    `https://github.com/thuongtin/crossdesk/releases/download/v<version>/<file>`, đúng dạng URL
    mà feed ký), và không chứa `https://version.crossdesk.cn` hay `https://downloads.crossdesk.cn`;
  - file thực thi chính chứa đường dẫn feed
    `/thuongtin/crossdesk/desktop-updates/crossdesk-desktop-update.json` và signaling mặc định
    `crossdesk.ecom.io.vn`, không chứa `api.crossdesk.cn` và trang issue `/kunkundi/crossdesk/issues`
    của upstream (nút phản hồi GitHub đã bỏ khỏi bản fork);
  - gói macOS có helper ở `Contents/Library/LaunchServices/cn.crossdesk.app.update-helper` (không
    còn ở `Contents/MacOS`), plist của helper có `Label` đó, `Program` là
    `/Library/PrivilegedHelperTools/cn.crossdesk.app.update-helper` và `AssociatedBundleIdentifiers`
    chứa `cn.crossdesk.app`, để trình dọn dẹp như Mole nhận ra helper thuộc CrossDesk.app và không xóa
    plist của nó (xem [UPDATER.md](UPDATER.md#trình-dọn-dẹp-như-mole)); `update_helper.sha256` trong
    phần scripts của gói trùng từng byte với nội dung `pkg_arm64.sh`/`pkg_x64.sh` ghi ra từ helper
    cùng plist `cn.crossdesk.app.update-helper.plist` trong bundle (đúng hai dòng, đúng thứ tự, có
    xuống dòng cuối), nên gate và script cài không thể hiểu manifest khác nhau. Script cài helper
    chỉ tin manifest này, nên lệch nhau thì helper không được cài và mọi lần cập nhật lại hỏi mật
    khẩu (xem [UPDATER.md](UPDATER.md#helper-cập-nhật-trên-macos)). Phần scripts còn phải có
    `postinstall`, `update_helper_install` và `uninstall` là script bash có quyền thực thi, với
    hai lệnh đầu tiên của `postinstall` (bỏ qua comment và dòng trống) đúng nguyên văn là dòng kiểm
    tra ổ đích và lời gọi `update_helper_install`, để không lệnh nào đứng trước bỏ qua được lời
    gọi đó, `uninstall` phải có (không bị comment) các dòng xoá driver micrô ảo
    `/Library/Audio/Plug-Ins/HAL/CrossDeskMicrophone.driver` và quên receipt
    `cn.crossdesk.microphone.driver`, còn bundle không được chứa
    `Contents/Resources/uninstall.sh` (trình gỡ cài chạy bằng `sudo` nên chỉ được nằm ở bản root);
  - file thực thi trong `Contents/MacOS`, helper cập nhật và dylib trong `Contents/Frameworks` của gói macOS không
    weak-import hàm nào của libSystem ngoài `__availability_version_check` (đọc bằng `nm -m`). Hàm
    bị weak-import là hàm SDK lúc build có mà macOS 13 có thể không có; thư viện C bên thứ ba gọi
    nó không kiểm tra nên trên máy thiếu hàm tiến trình nhảy tới địa chỉ 0. glib build bằng SDK
    macOS 27 từng gọi `pipe2` (chỉ có từ macOS 27) mỗi khi ICE tạo main context, nên các bản tới
    `v1.7.7-8-20261130` crash ở mọi kết nối trên macOS 14 đến 26, cả khi điều khiển lẫn khi được
    điều khiển. Từ v1.7.10, recipe glib của MiniRTC tự bỏ `pipe2` khỏi phép dò trên macOS (fork từng giữ
    recipe riêng `deps/thirdparty/glib_macos` cho việc này);
  - các file Mach-O đó cũng không chứa chuỗi lỗi `Skia Metal Renderer: Failed to retrieve next
    drawable for rendering` của runtime Slint 1.17.1 chưa vá (vùng release notes nhúng được bỏ qua,
    nên notes có thể trích chuỗi này). Lỗi này làm display link dừng khi màn
    hình khoá, nên cửa sổ đứng ở khung hình cũ (có khi trắng hẳn) sau khi mở khoá; bản tới
    `v1.7.7-10-20261201` bị lỗi này. Từ Slint 1.19, Skia trên macOS vẽ Metal qua wgpu-hal, vốn bỏ
    qua khung hình khi cửa sổ bị che và báo Timeout khi thiếu drawable, nên chuỗi đó không còn;
  - `usr/lib/crossdesk/libslint_cpp.so` trong mỗi gói `.deb` chứa `libfontconfig.so.1` (runtime
    Slint dlopen fontconfig của hệ thống) và không chứa `/packages/f/fontconfig/`. Fontconfig tĩnh
    do xmake build đọc `fonts.conf` dưới thư mục cài trên máy build, máy người dùng không có tệp đó
    nên chữ giao diện rơi về phông serif (bản `v1.7.7-3-20261126` bị lỗi này).
  - trường `Depends` trong `control` của mỗi gói `.deb` có đủ thư viện mà runtime Slint và SDL nạp
    bằng `dlopen` (dpkg-shlibdeps và `ldd` không thấy chúng): `libxkbcommon0`,
    `libxkbcommon-x11-0`, `libx11-xcb1`, `libfontconfig1`, `libegl1`, `libwayland-client0`,
    `libwayland-cursor0`, `libwayland-egl1`, cùng `zlib1g` và `ca-certificates` (TLS của signaling
    và kiểm tra cập nhật). Thiếu `libxkbcommon-x11-0` thì app dừng ngay lúc mở trên Ubuntu tối giản
    với lỗi `Library libxkbcommon-x11.so could not be loaded` (bản `v1.7.7-4-20261128` bị lỗi này).
    Danh sách nằm ở `GUI_RUNTIME_DEPS` trong `apps/desktop/scripts/linux/package_deb.sh` và
    `LINUX_RUNTIME_DEPENDS` trong gate; thêm thư viện nạp động mới thì sửa cả hai;
  - file thực thi chính chứa nguyên văn `INSTALLED_RELEASE_NOTES.md` (mục `## Changes` của release
    notes, xem bước 3), so trọn từ marker đứng trước tới byte NUL kết thúc, tức hộp thoại Release
    Notes của bản cài mới hiện đúng ghi chú của bản này, không thừa không thiếu dòng nào;
  - không tệp nào trong gói chứa thư mục home hay tên tài khoản của máy build (xem
    [Đường dẫn của máy build](#đường-dẫn-của-máy-build));
  - chính app đã đóng gói của từng nền tảng kết nối được tới signaling mặc định của fork: bắt tay
    TLS, đăng nhập bằng một ID bị từ chối và xin được ID mới (xem
    [Kiểm kết nối signaling](#kiểm-kết-nối-signaling)).

  Ở dry-run gate chỉ cảnh báo; ở `--publish` gate trượt là dừng. Gate cố ý trượt trên mã upstream
  thuần (updater và signaling mặc định của upstream): chỉ publish khi `mcp` đã mang logic fork
  Postcard (xem `docs/UPSTREAM_SYNC.md`). Bản `v1.7.7-2-20261125` đã qua gate strict với khoá cập
  nhật cũ; từ đợt đổi khoá (mục 2.5) gate chạy trên gói đó báo thiếu khoá công khai, đúng như mong
  đợi.
  - APK có đúng một chứng thư ký là `FORK_ANDROID_CERT_SHA256`, package `cn.crossdesk.mobile`,
    `versionName` và `versionCode` đúng với tag, chỉ có ABI `arm64-v8a`, không bật debug và không có tệp
    nào mang thư mục home hay tên tài khoản của máy build. Phần Java (mọi `classes*.dex`) chứa
    `crossdesk.ecom.io.vn`, đường dẫn feed và trang release của fork, không chứa `api.crossdesk.cn`, hai
    origin cập nhật hay trang issue của upstream. `libcrossdesk_android.so` được phép chứa
    `api.crossdesk.cn` vì `mobile_unlock_routes.h` nhận cả hai host là máy chủ biên dịch sẵn; host mặc
    định của app luôn do Java truyền xuống.
- `gate/macos-signing.txt`: trạng thái ký (kèm identity còn thiếu), kết quả kiểm Team ID,
  notarize và cách notarize, `CFBundleVersion`, `CFBundleShortVersionString` và kết quả kiểm
  bundle version (kiểm cả bản dry-run, vì hậu tố ngày hay chữ không ảnh hưởng tới giá trị mong
  đợi; trượt khi `--publish` thì dừng ngay sau khi đóng gói). Không chứa họ tên hay Team ID.
- `gate/windows-signing.txt`: trạng thái ký gói Windows.
- `gate/windows/`: bản sao các tệp mà bộ cài Windows đóng gói (file `.exe`, `.dll` và thư mục
  `usbmmidd_v2`), vì bộ cài nén payload nên gate quét qua bản sao này.
- `gate/build-identity/<platform>.txt`: thư mục home và tên tài khoản của máy build từng nền tảng,
  để gate tìm chúng trong artifact. Chỉ nằm trong `dist/`, không tải lên release; không dán nội
  dung tệp này vào repo, issue hay PR.
- `gate/linux/apt-simulate-*.txt`: kết quả giả lập cài đặt trên Ubuntu 20.04.
- `gate/signaling/<platform>.json` và `<platform>.log`: báo cáo và output của bước kiểm kết nối
  signaling trên app đã đóng gói. Chỉ nằm trong `dist/`.
- `logs/<platform>.log`: log đầy đủ từng nền tảng. `FAILED_PLATFORMS.txt` xuất hiện nếu có nền
  tảng build lỗi (các nền tảng còn lại vẫn được gate và tính checksum).
- `RELEASE_NOTES.md`: bản sao của `--notes`, hoặc bản nháp theo khuôn các bản Postcard trước khi
  không truyền `--notes`.
- `INSTALLED_RELEASE_NOTES.md`: mục `## Changes` của `RELEASE_NOTES.md`, được viết trước khi build
  và nhúng vào app desktop của cả ba nền tảng (bước 3). APK không có hộp thoại Release Notes này.

#### Đường dẫn của máy build

Tới bản `v1.7.7-5`, gói macOS và Windows mang đường dẫn tuyệt đối dưới thư mục home của tài khoản
build: mã nguồn trong cache của xmake, registry của cargo và thư mục cài gói xmake, tức lộ cả tên
tài khoản build. Gói `.deb` thì sạch vì Linux build trong bwrap với `HOME=/root` và mã nguồn ở
`/workspace`. Hai lớp chống lặp lại:

1. **Lúc build.** `build_macos.sh` và `windows/build.ps1` bật option xmake
   `CROSSDESK_REMAP_BUILD_PATHS` (`apps/desktop/xmake/build_paths.lua`). Option đổi tiền tố thư mục
   home (`$HOME`, hay `%USERPROFILE%` trên Windows, nơi chứa thư mục toàn cục của xmake và cargo)
   thành `~`:
   - Target CrossDesk và mọi package xmake (qua `add_requireconfs` với config `cxflags`): clang trên
     macOS nhận `-ffile-prefix-map=<home>/=~/` (đổi `__FILE__`, thông tin debug và coverage, cả tệp
     `.m`/`.mm` qua `add_mxflags`), MSVC trên Windows nhận `/d1trimfile:<home>/`, còn `libyuv` (build
     bằng clang-cl) nhận `/clang:-ffile-prefix-map=<home>/=~/`. Package CMake không truyền `cxflags`
     cho tệp Objective-C (SDL3), nên `build_macos.sh` đặt thêm `OBJCFLAGS` và `OBJCXXFLAGS`. Hash của
     package không tính hai biến này, nên trên macOS option dừng cấu hình khi chúng thiếu cờ: không
     bản SDL3 nào trong cache được build với option mà thiếu cờ rồi bị bản phát hành sau dùng lại.
     Build tay với option thì export cả hai biến như `build_macos.sh`.
   - Công cụ chỉ chạy lúc build (`cmake`, `ninja`, `meson`, `nasm`, `pkgconf`, `python`, `perl`,
     `rust`...) không nhận cờ, để giữ hash và bản dựng sẵn của chúng. OpenSSL cũng không nhận cờ vì
     nó ghi nguyên chuỗi CFLAGS vào thư viện (`openssl version -f`).
   - Slint (Rust): recipe `deps/thirdparty/slint` nhận config `remap_build_paths` và truyền
     `--remap-path-prefix=<home>=~` qua `CARGO_ENCODED_RUSTFLAGS`. Cờ này cần cho cả bản đã strip,
     vì strip không bỏ chuỗi đường dẫn tệp nguồn mà Rust ghi vào dữ liệu (vị trí panic, `file!()`).
     Strip diễn ra ở hai bước khác nhau: Cargo không strip `libslint_cpp.dylib` trên macOS (recipe
     đặt `CARGO_PROFILE_*_STRIP=none`, vì strip của Rust 1.92 làm lệch LINKEDIT mà macOS 27 từ chối),
     còn `bundle_app.sh` chạy `strip -S -x` trên bản chép vào `CrossDesk.app` trước khi ký, bỏ debug
     map (OSO) của bản phát hành. Bản trong thư mục package của xmake thì không qua bước đó, nên
     recipe thêm `-Wl,-oso_prefix,<home>/` để đường dẫn OSO tới rlib của thư viện chuẩn Rust thành
     tương đối.
   - Thư mục mặc định mà thư viện ghi vào binary (không phải tên tệp nguồn) được thay bằng thư mục
     trung lập qua config `neutral_paths` (`deps/thirdparty/openssl3`, `libintl`, `minirtc_paths`):
     OpenSSL build với `no-filenames` và `OPENSSLDIR`, `ENGINESDIR`, `MODULESDIR` dưới `/usr/lib`
     (macOS) hay `C:\Program Files` (Windows); glib lấy thư mục module GIO, locale và `/var` chuẩn;
     catalog XML của libxml2 nằm dưới `/etc` (macOS) hay `C:/Windows/System32/drivers/etc`
     (Windows); gettext lấy `/usr/share` hay `C:/Program Files/gettext/share`. Các thư mục đó không
     có tệp CrossDesk cần, nên app chạy như trước: bản cũ cũng chỉ trỏ tới thư mục chỉ có trên máy
     build. Recipe `openssl3` và `libintl` chép từ xmake-repo (Apache-2.0); giấy phép và NOTICE của
     xmake-repo nằm ở `deps/thirdparty/XMAKE_REPO_LICENSE.md`.
   - Option chỉ nhận macOS và Windows. Build thường không bật option nên giữ nguyên hash gói trong
     cache (config mới không có giá trị mặc định nên không vào hash). Dry-run `--ref` một commit cũ
     hơn option thì script build ghi cảnh báo và gate báo rò rỉ.
2. **Kiểm tra.** `build_path_leaks.py` quét từng tệp và tìm thư mục home (không phân biệt hoa
   thường, cả `/` lẫn `\`, dạng UTF-8 và UTF-16LE) cùng tên tài khoản (nguyên từ) của máy build.
   Báo cáo chỉ ghi nhãn tương đối của tệp và số lần trùng theo nhóm, không ghi lại home hay tên tài
   khoản.
   - Tên tài khoản đứng làm một thành phần đường dẫn (ngay sau hoặc ngay trước `/` hay `\`, nên cả
     đường dẫn tương đối như `<tên>/src/a.c`) là rò rỉ và làm kiểm tra thất bại. Tên đứng ở chỗ khác có thể chỉ là một từ thường trong giao diện (tài khoản `mark`
     và nhãn "Mark all as read"), nên chỉ thành cảnh báo `build account name outside a path`: script
     in dòng `WARNING`, gate ghi `warning:` vào `gate/CONFORMANCE.txt` mà vẫn PASS. Có cảnh báo thì
     xem lại tệp đó trước khi publish.
   - Tên quá chung (`root`, `admin`, `user`...) hay ngắn hơn ba ký tự chỉ được so theo home.
   - Tên trùng tên của sản phẩm hay kho mã (`crossdesk`, `thuongtin`, `postcard`...) có mặt hợp lệ
     trong binary, như URL cập nhật mà gate bắt buộc, nên chỉ bị bắt khi đứng làm thư mục home
     (`/Users/<tên>`, `/home/<tên>`, `\Users\<tên>`), ngoài việc so home như thường.
   - Home của tài khoản root (`/root`, `/var/root`) không mang tên ai và là chuỗi con của hằng hợp lệ
     (`/dev/root`, đường dẫn D-Bus `.../accessible/root`, XPath `/root/device`), nên khi máy build
     chạy bằng root thì danh tính đó không được so; các danh tính khác vẫn được so đầy đủ. Phần bị bỏ
     qua được ghi thành dòng `note:` trong `gate/CONFORMANCE.txt` (script in dòng `build-path leak check:`),
     kể cả khi không còn danh tính nào để so. Đường dẫn của root không mang tên ai nên trường hợp đó
     không làm gate thất bại.
   - Danh tính được kiểm gồm máy đang chạy script và tệp `gate/build-identity/<platform>.txt` mà
     `build_macos.sh`, `windows/build.ps1` và `build_linux.sh` ghi lại (dòng `home=` và `account=`).
   - `build_macos.sh` quét `CrossDesk.app` ngay sau khi ký (ghi `build_path_check=` vào
     `gate/macos-signing.txt`), `build_windows.sh` quét bộ cài và `gate/windows/` ngay khi chép về.
     Với `--publish`, trúng là dừng; dry-run chỉ cảnh báo.
   - Gate quét mọi tệp trong gói macOS (bung bằng `pkgutil --expand-full`), bộ cài Windows cùng
     `gate/windows/`, và mọi tệp trong `control.tar`, `data.tar` của hai gói `.deb`. Thiếu tệp danh
     tính thì gate báo lỗi: build lại bằng script hiện tại.
   - Ngoại lệ: `usbmmidd_v2` là driver dựng sẵn đã ký của nhà cung cấp, không build lại được. Nó mang
     đường dẫn PDB trên máy build của nhà cung cấp, không phải của máy build fork, nên vẫn qua gate.
   - Tự kiểm một tệp hay thư mục bất kỳ:
     `python3 -I scripts/release/build_path_leaks.py [--identity <tệp danh tính>] <đường dẫn>...`
     (thoát mã 1 khi trúng, 2 khi không đọc được đầu vào). Sửa script thì chạy
     `python3 -B -m unittest discover -s scripts/release -p test_build_path_leaks.py`.

#### Kiểm kết nối signaling

Bản `v1.7.7-6-20261129` và `v1.7.7-7-20261129` qua mọi bước kiểm tĩnh của gate, nhưng trên máy
từng dùng bản upstream app hiện "Disconnected from server" và nút Reconnect không giúp được. Máy
như vậy còn giữ ID do server upstream cấp. Server của fork không có khoá thiết bị cho ID đó nên đòi
mật khẩu rồi trả `AUTHENTICATION_FAILED`, và app cứ đăng nhập lại bằng đúng ID đó. Từ bản
`v1.7.7-8`, app ghi lại theo từng server ID nào đã được chấp nhận và ID nào đang bị từ chối
(`signal_identities.json` trong thư mục cache của app, chỉ chứa ID và mốc thời gian). ID chưa từng
được server đó chấp nhận mà bị từ chối trên ít nhất hai kết nối, app xin ID mới ngay trên kết nối
đó và lưu ID mới (`runtime/device_login.cpp`, `runtime/signal_identity_record.cpp`). Một lần từ chối
chưa đủ, vì server trả lời giống hệt nhau cho ID lạ và cho lỗi tạm của cơ sở dữ liệu. ID đã từng
được chính server đó chấp nhận thì phải bị từ chối liên tục ít nhất 30 phút mới bị thay. "Liên tục"
nghĩa là hai lần từ chối kế nhau cách nhau không quá 10 phút (app thử lại nhiều nhất khoảng 90 giây
một lần); khoảng trống dài hơn, ví dụ máy tắt qua đêm, hoặc đồng hồ chạy lùi thì chuỗi tính lại từ
đầu. Khi còn một lần đổi mật khẩu chưa được server xác nhận, server có thể đang giữ mật khẩu cũ
hoặc mới, nên một lần từ chối riêng lẻ không chứng minh ID đã hỏng: app không ghi nhận lần thử bằng
mật khẩu đang chờ, và chỉ ghi nhận lần từ chối của mật khẩu đang dùng sau khi server đã từ chối dứt
khoát (đòi mật khẩu mà máy không có, hoặc `AUTHENTICATION_FAILED`) cả mật khẩu đang chờ. Lỗi mạng và
mã lỗi tạm không tính; nếu lần thử mật khẩu đang chờ chỉ gặp lỗi mạng, app thử lại nó trước. Lần đổi
mật khẩu bắt đầu khi đang kết nối cũng làm chính kết nối đó ngừng ghi nhận (kể cả lúc nó tự kết
nối lại) tới khi lần đổi bị huỷ; sau khi đổi xong hay chưa rõ kết quả, app tạo kết nối mới và quyết
định lại như trên. Ngưỡng hai kết nối và 30 phút ở trên vẫn giữ nguyên. GUI gắn với host chạy nền (service Windows) không tự
đăng nhập nên cũng không ghi nhận; chính host ghi nhận và thay ID. Chỉ server mặc định của fork được
ghi nhận và thay ID: mọi server tự dựng dùng chung một chỗ lưu ID, nên ID mà server tự dựng B cấp
sẽ đè mất ID của server tự dựng A khi quay lại A. Với server tự dựng, app giữ hành vi cũ. Khi lưu ID
mới, app bỏ lần đổi mật khẩu dang dở của ID cũ trong cùng một lần ghi cache; lần đổi dang dở nào còn
mang device ID khác ID đang dùng (đổi mật khẩu không bao giờ đổi device ID) cũng bị bỏ ở lần kết nối
sau, để nó không chặn các lần đổi mật khẩu về sau.

Để gate bắt được lỗi loại này, app có chế độ `crossdesk --signaling-check <report.json>`
(`runtime/signaling_check.cpp`, `runtime/signaling_probe.cpp`). Chế độ này chạy trước mọi khởi tạo
GUI, daemon hay single instance, và dùng một hồ sơ tạm riêng nên không đụng tới cấu hình, khoá hay
ID thật của máy build:

1. Mở WebSocket TLS tới signaling mặc định của bản build (`crossdesk.ecom.io.vn:9099`) với CA của hệ
   thống, đúng như app thật. Mốc `websocket_open` nghĩa là TLS đã bắt tay xong và app đã dựng yêu
   cầu đăng nhập có khoá thiết bị.
2. Đăng nhập bằng ID `release-gate-probe` kèm một mật khẩu giả đã lưu, đúng như máy mang ID và mật
   khẩu upstream. ID không phải số nên server không bao giờ cấp nó và không có khoá thiết bị cho
   nó, nên challenge phải đòi mật khẩu; app phải trả lời có chữ ký và gửi mật khẩu đã lưu (mốc
   `password_sent`). Server trả `AUTHENTICATION_FAILED` vì không có thiết bị nào mang ID đó, trước
   khi so mật khẩu, nên bước này không chạm bộ giới hạn đăng nhập sai theo ID. Hồ sơ tạm đã có sẵn một lần từ chối,
   nên app phải xin ID mới ngay trên kết nối này (mốc `replacement_requested`). Probe gắn sổ ghi ID
   qua đúng hàm mà app dùng khi kết nối tới server mặc định (`DeviceLogin::TrackIdentityIf`, điều
   kiện nằm ở `DeviceLogin::TracksIdentity`), nên khi app thôi thay ID trên server mặc định thì
   probe trượt ngay sau mốc `websocket_open`.
3. Server gửi challenge cho yêu cầu cấp ID mới (mốc `replacement_challenge`). Probe kiểm challenge
   đúng định dạng rồi dừng mà không ký, nên server không tạo thiết bị nào.

Báo cáo ghi `format`, `app_version`, `platform`, `endpoint`, mốc xa nhất đã đạt (`reached`), `ok`,
lý do khi trượt (`error`, chỉ là chuỗi cố định hoặc mã lỗi đã lọc của server), trạng thái signaling
cuối và thời gian chạy. Khi trượt, báo cáo có thêm `log_directory`: tên thư mục hồ sơ tạm (trong
thư mục tạm của hệ thống) còn giữ log của minirtc. Trên Linux, probe chạy trong sandbox mà `/tmp`
mất khi sandbox thoát, nên script build đặt thư mục tạm của probe dưới thư mục kết quả và chép nó
về `gate/signaling/linux-profile/`. Mã thoát là 0 khi đạt, 1 khi trượt, 2 khi không
ghi được báo cáo. Probe chờ tối đa 30 giây tính từ lúc lệnh bắt đầu; script build còn dừng hẳn
tiến trình sau 90 giây phòng khi app treo.

Script build chạy bước này trên đúng bản sẽ phát hành. Trước khi chạy, script kiểm mã nguồn đã
checkout có chế độ `--signaling-check` (`runtime/signaling_check.h`); commit cũ (dry-run với `--ref`)
không có thì app không được chạy, vì nó sẽ mở GUI thường:

- `build_macos.sh` chạy `CrossDesk.app/Contents/MacOS/CrossDesk` sau khi ký và kiểm build path,
  trước khi gửi notarize.
- `windows/build.ps1` chạy `crossdesk.exe` trên một bản sao của `gate/` (để `gate/` vẫn đúng nội
  dung bộ cài). Bản sao nằm ngoài thư mục cài đặt, nên script thêm một rule firewall tạm bằng
  `netsh advfirewall` cho đúng tệp đó và luôn xoá rule sau khi chạy. Phiên không elevated hoặc
  không thêm được rule thì app không được chạy.
- `linux/build_in_rootfs.sh` bung gói `crossdesk` `.deb` trong rootfs Ubuntu 20.04 và chạy
  `usr/lib/crossdesk/crossdesk-bin` với thư viện riêng của gói và CA của rootfs.

Khi app không được chạy, script vẫn ghi báo cáo với `"skipped": true` và lý do trong `error`.
Báo cáo được chép vào `gate/signaling/<platform>.json`. Với `--publish`, `ok` khác `true` là dừng
ngay ở script build; dry-run chỉ cảnh báo. Gate (`check_conformance.py`) đọc lại từng báo cáo và
trượt khi thiếu báo cáo, khi báo cáo ghi `skipped`, khi `ok` khác `true` hay mốc cuối khác
`replacement_challenge`, hoặc khi
phiên bản, nền tảng hay endpoint không khớp bản đang phát hành. Gate dùng mốc chứ không chỉ "TCP mở
được", vì v1.7.7-7 vẫn bắt tay TLS bình thường mà không bao giờ vào được trạng thái connected.

APK không có bước kiểm này vì máy Mac không chạy được nó; việc vào mạng của app Android được xem trên
thiết bị thật sau khi cài (bước 6).

Bước kiểm cần mạng tới `crossdesk.ecom.io.vn:9099` từ cả ba máy build. Server sập thì mọi bản build
đều trượt ở bước này: xác nhận server đã chạy lại rồi build lại, không bỏ qua gate. Server giới hạn
số lần đăng nhập theo địa chỉ nguồn (120 lần trong 15 phút), nên đừng chạy bước kiểm trong vòng
lặp. Tự chạy trên một bản đã build:

```bash
CrossDesk.app/Contents/MacOS/CrossDesk --signaling-check /tmp/signaling.json; echo "exit $?"
python3 -m json.tool /tmp/signaling.json
```

Sửa phần kiểm báo cáo trong gate thì chạy
`python3 -B -m unittest discover -s scripts/release -p test_check_conformance.py`; sửa probe thì
build và chạy target `signal_identity_test`.

Nên cài thử từng gói trên máy thật trước khi publish. Với Linux, cài từng gói `.deb` bằng
`apt install --no-install-recommends ./<gói>.deb` trên Ubuntu 20.04, 22.04 và 24.04 tối giản
(container hay rootfs sạch, không cài thêm gói nào bằng tay) rồi mở app. Màn hình cho app phải đến
từ ngoài môi trường thử: chạy Xvfb trên máy chủ và chỉ chia sẻ socket X (`/tmp/.X11-unix/X<n>`) vào
container. Đừng tự cài `xvfb` hay gói khác vào chính container đó, vì nó kéo theo thư viện như
`zlib1g` (qua `libxfont2`) và che mất thư viện mà gói CrossDesk quên khai báo; gói headless tự kéo
`xvfb` qua `Depends` của nó thì không sao. Trong container đặt `DISPLAY=:<n>` trỏ tới Xvfb đó, rồi
xem cửa sổ app có hiện trên framebuffer của máy chủ không (chạy Xvfb với `-fbdir` và đọc file XWD):
khi không mở được `DISPLAY`, gói headless tự chạy Xvfb riêng trong container và lần thử không còn
dùng màn hình của máy chủ. Gate chỉ kiểm tên trong `Depends`, còn `apt-simulate`
chỉ giả lập cài trên 20.04; thư viện nạp bằng `dlopen` còn thiếu chỉ lộ ra khi app thật sự chạy
trên máy không có sẵn nó. Ngược lại, thư viện mà chính apt cần thì luôn có trong rootfs dùng được
apt, ví dụ `zlib1g` (qua `libapt-pkg` trên cả 20.04, 22.04 và 24.04), nên lần cài thử không bắt được
gói quên khai báo chúng: chỉ phép kiểm `Depends` của gate (`LINUX_RUNTIME_DEPENDS` trong
`check_conformance.py`) bắt được.

### Bước 3: Viết release notes

Chép `dist/<version>/RELEASE_NOTES.md` ra ngoài `dist/` (thư mục này bị xoá và tạo lại mỗi lần
build) rồi sửa. Giữ hai phần như các bản trước:

- `## Downloads`: từng nền tảng, yêu cầu hệ điều hành, tình trạng ký, nhắc `SHA256SUMS.txt`.
- `## Changes`: thay đổi chính so với bản trước, ghi rõ nền tảng mới (ví dụ bản Linux đầu tiên).

Giữ câu nhắc máy đang chạy v1.7.7-1 hoặc v1.7.7-2 phải cài tay một lần (mục 2.5).

Từ v1.7.7-7, bản macOS cài helper cập nhật chạy bằng root (xem
[Helper cập nhật trên macOS](UPDATER.md#helper-cập-nhật-trên-macos)). Các bản sau v1.7.10-2 bỏ
hẳn đường hỏi mật khẩu: helper không dùng được thì trình nâng cấp thay bundle tại chỗ bằng quyền
người dùng khi vị trí cài ghi được mà không cần quyền quản trị, còn không thì báo cách cập nhật
tay (xem [Khi helper không dùng được](UPDATER.md#khi-helper-không-dùng-được)). Lần cập nhật nào
cũng do trình nâng cấp và helper của bản **đang cài** thực hiện, nên câu về mật khẩu phải nói theo
bản đang cài, không theo bản mới. Bản nháp mà `release.sh` tạo có sẵn mục `## Upgrading` với câu
đúng; giữ nó, chỉ sửa khi thực tế đổi:

- từ bản sau v1.7.10-2, cập nhật trong ứng dụng không bao giờ hỏi mật khẩu quản trị viên;
- từ v1.7.7-7 tới v1.7.10-2, cập nhật không hỏi mật khẩu khi helper chạy được; hỏi một lần khi
  helper đã bị trình dọn dẹp như Mole gỡ (lần cài đó cài lại helper), và hỏi ở mọi lần cập nhật
  khi người dùng tắt CrossDesk trong Login Items, vì macOS không nạp daemon đã bị tắt; lần cài
  không bật lại thay người dùng;
- chỉ hỏi một lần khi cập nhật từ v1.7.7-6 trở về trước; lần cài đó cài helper;
- không giải thích mọi lần hỏi bằng "bản cũ chưa biết helper": lý do đó chỉ đúng với v1.7.7-6 trở
  về trước. Notes của v1.7.8-1 chỉ nêu lý do này và bỏ sót trường hợp helper bị tắt hoặc bị trình
  dọn dẹp gỡ, nên người ở v1.7.7-7 trở lên vẫn bị hỏi mà notes không giải thích vì sao.

Nội dung này vừa là mô tả GitHub release vừa là `releaseNotes` trong feed mà app hiển thị.

Mục `## Changes` (từ tiêu đề đó tới tiêu đề cấp 1 hoặc 2 kế tiếp, cả hai ở cột 0 và nằm ngoài
code fence hay khối HTML ở cấp cao nhất) còn được nhúng vào chính bản build: app mở hộp thoại
**Release Notes** một lần sau khi cài mới hoặc nâng cấp lên bản này và hiện đúng mục đó, hiển thị
Markdown giống lời nhắc cập nhật.
Tiêu đề con trong mục (ví dụ `### Linux`) hiện thành dòng in đậm, còn dòng trong code fence hiện
nguyên chữ. Dòng mà Markdown đọc riêng thành rỗng, như dòng trông giống định nghĩa link
(`[a]: https://x`) nằm giữa một code span nhiều dòng hay nối tiếp đoạn văn, cũng hiện nguyên chữ như
GitHub. Bấm link `https://` trong hộp thoại thì mở nó bằng trình duyệt. Vì vậy:

- Notes phải hoàn chỉnh trước lần build publish. `release.sh` tách mục này bằng
  `installed_release_notes.py` vào `dist/<version>/INSTALLED_RELEASE_NOTES.md` trước khi build và
  truyền nó cho xmake (`--CROSSDESK_RELEASE_NOTES=<file>`) trên cả ba nền tảng desktop; gate kiểm từng file
  thực thi chính chứa nguyên văn mục đó.
- Mục phải có ít nhất một dòng; thiếu mục thì dừng trước khi build. Khi `--publish`, dòng giữ chỗ
  `- TODO` của bản nháp bị từ chối, kể cả khi có khoảng trắng thừa. Dry-run không có `--notes` nhúng bản nháp, nên muốn soát hộp
  thoại với notes thật thì dry-run kèm `--notes`.
- Tiêu đề `## Changes` và mọi tiêu đề cấp 1 hoặc 2 phải ở cột 0. `installed_release_notes.py` tìm
  tiêu đề theo cách GitHub (cmark-gfm) dựng khối: dòng trong code fence ở cấp cao nhất (kể cả fence
  thụt một tới ba dấu cách) hay trong khối HTML (ví dụ `<!-- ... -->`, `<details>`) chỉ là chữ, nên
  một `## Changes` làm ví dụ trong đó không bị chọn nhầm. Fence hay khối HTML chưa đóng nằm trước
  hoặc trong mục Changes nuốt hết phần sau nó trên GitHub, nên script dừng ở dòng mở của khối đó.
- Trong mục Changes, script dừng ở dòng vi phạm đầu tiên:
  - Code fence (```` ``` ```` hoặc `~~~`) phải mở ở cột 0, không thụt lề, không đứng sau dấu list
    hay `>` (kể cả dòng giống fence trong khối code thụt lề), vì theo CommonMark fence lồng kết thúc
    cùng mục list chứa nó, còn extractor và hộp thoại chỉ hiểu fence ở cột 0. Ví dụ lệnh trong một
    mục list thì đặt fence ra ngoài list.
  - Mục Changes không mở đầu bằng khối code thụt lề (dòng đầu thụt từ bốn cột trở lên): notes nhúng
    bỏ thụt lề của dòng đầu mục, nên hộp thoại sẽ đọc dòng đó thành Markdown khác, như `    ---`
    thành đường kẻ rồi biến mất. Dùng code fence ở cột 0 hoặc đặt một dòng chữ phía trên.
  - Không có tiêu đề cấp 1 hoặc 2 thụt lề, và không có dòng toàn `=` hay `-` ngay dưới một dòng chữ,
    kể cả trong mục list (GitHub biến dòng chữ đó thành tiêu đề). Cần đường kẻ thì để một
    dòng trống phía trên nó. Dòng cuối của bảng GFM không phải dòng chữ, nên `---` ngay dưới bảng vẫn
    là đường kẻ.
  - Không có định nghĩa footnote (`[^note]: ...`), kể cả trong mục list hay sau `>`: GitHub đưa nó
    xuống cuối trang, bỏ hẳn nếu không chỗ nào gọi và giấu comment HTML bên trong, còn hộp thoại hiện
    nó thành chữ ngay tại chỗ. Viết ghi chú đó thẳng vào mục. Chỗ gọi `[^note]` cũng bị chặn khi có
    định nghĩa cùng nhãn ở bất kỳ đâu trong notes, vì GitHub hiện số chú thích còn hộp thoại hiện
    `[^note]`; không có định nghĩa thì GitHub hiện nguyên chữ như hộp thoại, nên không bị chặn. Một
    `[^...]` kéo sang dòng sau luôn bị chặn: GitHub lấy nhãn theo vị trí cột của hai dấu ngoặc nên hiện
    chữ khác hẳn, ví dụ `See [^]`. Giữ nó trên một dòng.
  - Không có link tham chiếu (`[text][ref]`, `[ref][]`, `[ref]` hay ảnh `![alt][ref]`) khi nhãn có định
    nghĩa ở bất kỳ đâu trong notes, và không có định nghĩa link (`[ref]: url`) trong mục: hộp thoại đọc
    từng dòng riêng nên hiện nguyên chữ `[text][ref]` không có đích, còn GitHub hiện link và giấu dòng
    định nghĩa. Viết link nội dòng `[text](url)`. Ngoặc vuông không có định nghĩa như `[beta]` thì
    GitHub cũng hiện nguyên chữ, nên không bị chặn. Ô đánh dấu đầu mục list (`- [x]`, `- [ ]`) cũng
    không phải link tham chiếu, nên không bị chặn dù notes có định nghĩa `[x]`. Script theo đúng quy
    tắc task list của cmark-gfm, nên `[x]` đứng sau dấu list lồng (`- - [x]`) hay ở mục list không có
    chữ phía sau thì vẫn là ngoặc vuông thường.
  - Không có URL trần mà GitHub tự biến thành link (`https://...`, `http://...`, `ftp://...` hay
    `www....`): Markdown của hộp thoại không tự nhận URL trần nên hiện nó thành chữ không bấm được.
    Viết `<https://...>`, GitHub hiện y như URL trần, hoặc `[text](https://...)`, ví dụ
    `- Fix the window (<https://github.com/thuongtin/crossdesk/pull/6>).`. Hộp thoại chỉ mở link
    `https://`, nên địa chỉ không có dạng `https://` (như một máy chủ `ftp://`) thì đặt trong backtick
    để nó hiện thành chữ ở cả hai nơi. Chuỗi `#` đóng của tiêu đề (`### Remove the www. ###`) không
    thuộc chữ tiêu đề, như trên GitHub. Script theo đúng quy tắc autolink của cmark-gfm, kể cả ngoặc vuông nằm trong URL (như
    `https://example.com/?os[linux]=1`, không phải link tham chiếu), nên thứ GitHub không biến thành
    link thì không bị chặn: URL trong backtick hay trong chữ của một link, tên miền không có `www.`
    như `example.com`, `xhttps://...` hay `https://_x.com`. Địa chỉ email cũng không bị chặn vì hộp
    thoại không mở link email.
  - Không có ảnh (`![alt](src)`), kể cả ảnh trong chữ của link như badge `[![alt](src)](url)`:
    Markdown của hộp thoại không hiện ảnh nên hiện cả dòng thành chữ thô, còn GitHub hiện ảnh. Bỏ ảnh
    hoặc link tới nó bằng `[text](https://...)`.
  - Không có trích dẫn (dòng mở bằng `>`), kể cả trích dẫn trong mục list (`- > ...`) hay ngay dưới
    một dòng chữ: Markdown của hộp thoại báo lỗi với trích dẫn nên hiện cả dòng thành chữ thô kèm dấu
    `>`, link trong đó không bấm được, còn GitHub hiện khối trích dẫn. Bỏ dấu `>` và viết thành chữ
    thường hay một mục list. Dấu `>` giữa dòng (`a > b`) hay trong code fence vẫn dùng được.
  - Link nội dòng (`[text](url)`) phải nằm gọn trên một dòng, kể cả phần chữ, đích và tiêu đề: hộp
    thoại đọc từng dòng riêng nên link kéo sang dòng sau hiện thành cú pháp thô không bấm được, còn
    GitHub hiện link. Chữ nhấn mạnh hay code span kéo sang dòng sau không bị chặn
    nhưng hộp thoại hiện kèm dấu `*` hay backtick, nên cũng giữ chúng trên một dòng.
  - Không có thứ GitHub đọc thành HTML, dạng khối hay nội dòng, kể cả trong ô bảng và comment
    `<!-- -->` mà GitHub giấu đi: hộp thoại hiện dòng có HTML thành chữ thô. Muốn hiện một thẻ thì
    đặt nó trong backtick (`` `<package>` ``). Script kiểm theo cú pháp nội dòng của cmark-gfm, nên
    autolink như `<https://example.com>`, đích link như `[guide](<docs/Upgrade Guide.md>)`,
    `` `D:\|<x>` `` trong ô bảng (`\|` là chữ `|` của ô) và dấu `<` trong `a < b` hay `x<limit` vẫn
    dùng được.
- Bảng GFM trong mục Changes không bị chặn, nhưng hộp thoại đọc từng dòng riêng nên không dựng lại
  bảng: mỗi hàng, kể cả dòng phân cách `| --- |`, hiện thành một dòng chữ có dấu `|`. Nên viết mục
  Changes bằng list. Ô của hàng thân bảng vượt quá số ô của hàng tiêu đề thì GitHub bỏ đi, nên
  script cũng cắt chúng khỏi notes nhúng và không kiểm gì trong đó: hộp thoại chỉ hiện các ô GitHub
  hiện, và ảnh hay HTML trong ô thừa không còn làm Markdown của Slint hiện cả hàng thành chữ thô.
- Hộp thoại đọc riêng từng dòng, nên script viết lại ba loại dòng trong notes nhúng (file
  `.md` của release vẫn giữ nguyên) để chúng hiện như trên GitHub:
  - Dòng không thuộc khối code mà thụt từ bốn cột trở lên, như mục list lồng sâu
    `    - See [guide](https://...)` hay dòng nối tiếp của mục list lồng, được bỏ thụt lề theo bội
    của bốn cột. Nếu giữ nguyên, Markdown của Slint đọc riêng dòng đó thành khối code thụt lề nên
    hiện chữ thô và link không bấm được. Hộp thoại vốn hiện list lồng ở cùng một mức, nên không mất gì.
  - Dòng nối tiếp đoạn văn hay hàng bảng mà đứng riêng sẽ mở một khối khác (`2. x`, `- x`, `# x`,
    `> x`, `***`, `<div`...) được thêm `\` trước ký tự mở khối, ví dụ `2\. x`. GitHub hiện nó thành
    chữ của đoạn văn, và hộp thoại cũng vậy.
  - Phần thuộc code span kéo sang dòng khác, như `*cache*` ở dòng giữa của một code span ba dòng,
    được thêm `\` trước mọi dấu câu ASCII, kể cả chuỗi backtick. Đọc riêng, dòng đó không thấy phần
    còn lại của code span nên hộp thoại sẽ hiện `*cache*` thành chữ nghiêng, còn GitHub hiện nó thành
    chữ trong code.
  - Dòng của khối code thụt lề (sau dòng trống) giữ nguyên: cả hai nơi đều hiện nó thành chữ thô.
- Phần ngoài mục Changes (ví dụ Downloads) không bị kiểm, trừ fence hay khối HTML chưa đóng nằm
  trước mục. Sửa script này thì chạy
  `python3 -B -m unittest discover -s scripts/release -p test_installed_release_notes.py`.
- Sửa notes sau khi đã build thì phải build lại. `--skip-build` sinh lại
  `INSTALLED_RELEASE_NOTES.md` từ notes hiện tại, nên gate báo lệch nếu notes đã đổi.
- Viết bằng tiếng Anh như phần còn lại của release notes: hộp thoại hiện nguyên văn ở mọi ngôn ngữ
  giao diện, giống release notes trong lời nhắc cập nhật.
- Bản build không qua `release.sh` (build tay, build dev) không nhúng notes và không mở hộp thoại
  này. Hộp thoại không còn đọc `apps/desktop/resources/release-notes.json` của upstream.
- Dry-run `--ref` một commit cũ hơn option `CROSSDESK_RELEASE_NOTES` vẫn build được: script build
  ghi cảnh báo, không truyền option đó cho xmake, và gate báo file thực thi thiếu notes. `--publish`
  luôn build `mcp` nên luôn có option này.

### Bước 4: Publish

```bash
scripts/release/release.sh v1.7.7-3-20261126 --publish --notes ~/release-notes/v1.7.7-3-20261126.md
```

`--publish` chỉ chấp nhận `--ref mcp` và làm lần lượt, dừng ngay khi một bước lỗi:

1. Build lại sạch cả bốn nền tảng từ đầu `origin/mcp`, nhúng mục `## Changes` của `--notes`.
   macOS bắt buộc ký Developer ID, notarize và staple; thiếu identity, keychain đang khoá hay
   thiếu thông tin notarize thì dừng trước khi build.
2. Chạy gate ở chế độ nghiêm ngặt và tính `SHA256SUMS.txt`.
3. `publish.sh` kiểm điều kiện: `gh` đã đăng nhập, `origin` trỏ đúng fork, remote `upstream` (nếu
   có) giữ push URL `DISABLED_no_push_to_upstream`, tag và release chưa tồn tại, checksum khớp,
   có `CROSSDESK_UPDATE_PRIVATE_KEY_FILE`, rồi chạy lại gate nghiêm ngặt với cùng tham số (kể cả
   `--notes`), nên `gate/CONFORMANCE.txt` cuối cùng vẫn có kết quả kiểm notes.
4. Sinh feed mới từ feed hiện tại của `origin/desktop-updates` (`make_release_feed.py`): kiểm
   OpenSSL 3, quyền file khoá (600), phiên bản mới hơn feed đang công bố, kiểm gói macOS
   (`spctl`, `stapler`, `codesign`, `lipo`, `CFBundleVersion`), ký payload
   `{schema, platform, version, filename, url, size, sha256}` cho từng nền tảng rồi tự kiểm lại
   chữ ký bằng khoá công khai. Mục của nền tảng không build lần này được giữ nguyên. Mục
   `android-arm64` còn có `size` và `sha256` ở cấp ngoài, vì app Android đọc hai trường đó.
5. Tạo GitHub release dạng **draft** với tiêu đề `CrossDesk Postcard <version>` tại đúng commit,
   tải lên mọi asset và `SHA256SUMS.txt`.
6. Đọc lại tên và kích thước asset, tải toàn bộ draft về và so SHA-256. Lệch thì dừng, draft được
   giữ lại để kiểm tra.
7. Công bố release (`--latest`), kiểm tag trỏ đúng commit, tải từng asset qua URL công khai và
   so SHA-256.
8. Chỉ khi các bước trên qua hết: commit feed vào `desktop-updates` trong một worktree tạm và
   `git push origin HEAD:refs/heads/desktop-updates` (push thường, không force), rồi đọc lại blob
   qua GitHub API. Kết quả ghi vào `dist/<version>/PUBLISHED.txt`.

### Bước 5: Kiểm tra sau phát hành

```bash
V=v1.7.7-3-20261126
gh release view "$V" -R thuongtin/crossdesk --json assets --jq '.assets[] | "\(.name) \(.size)"'
mkdir -p /tmp/check-$V && gh release download "$V" -R thuongtin/crossdesk -D /tmp/check-$V
(cd /tmp/check-$V && shasum -a 256 -c SHA256SUMS.txt)
curl -fsSL https://raw.githubusercontent.com/thuongtin/crossdesk/desktop-updates/crossdesk-desktop-update.json \
  | python3 -m json.tool | head -40
```

Sau đó trên một máy đang chạy bản cũ của từng nền tảng: Check for updates, xem release notes, cài
bản mới, kiểm hộp thoại Release Notes mở lần đầu hiện đúng mục `## Changes` của bản này, đọc lại
phiên bản trong app và thử kết nối qua signaling mặc định: sau khi cài, app phải hiện trạng thái
đã kết nối với server, kể cả trên máy từng dùng bản upstream.

Trên macOS, máy đã cài từ v1.7.7-7 trở lên phải cập nhật được mà không có hộp thoại mật khẩu, và
`launchctl print system/cn.crossdesk.app.update-helper` thấy job sau khi cài. Trước khi publish,
`build_macos.sh` đã cập nhật từ bản phát hành trước lên gói mới trên chính máy build và kiểm không
có yêu cầu quyền nào (`gate/macos-update-smoke.json`, xem
[VERIFY.md](VERIFY.md#smoke-cập-nhật-macos-khi-build-release)). Từ bản sau v1.7.10-2, tắt
CrossDesk trong Login Items rồi cập nhật phải hiện thông báo hướng dẫn cập nhật tay, không hiện
hộp thoại mật khẩu. Nếu vẫn hỏi mật khẩu,
xem lý do mà trình nâng cấp ghi (từ v1.7.8-2) và nhật ký helper trước khi phát hành bản kế:

```sh
/usr/bin/log show --last 1h --info --predicate 'subsystem == "cn.crossdesk.app.updater" OR process == "cn.crossdesk.app.update-helper"'
ls -l /Library/LaunchDaemons/cn.crossdesk.app.update-helper.plist /Library/PrivilegedHelperTools/cn.crossdesk.app.update-helper
```

Binary helper còn mà plist mất thường là do trình dọn dẹp (xem
[UPDATER.md](UPDATER.md#trình-dọn-dẹp-như-mole)).

### Bước 6: Cài APK lên tablet

Sau mỗi lần phát hành, cài đè bản mới lên Xiaomi Pad Mini của chủ máy bằng một lệnh:

```bash
scripts/release/install_android.sh v1.7.13-3-20270105
```

Script lấy APK trong `dist/<version>/`, hoặc tải từ GitHub release của fork khi máy này không có sẵn, so
với `SHA256SUMS.txt`, rồi kiểm phiên bản và chứng thư của APK. Trên tablet, script kiểm model
`25079RPDCG`, so chứng thư và `versionCode` của bản đang cài, chạy `adb install -r`, so SHA-256 của APK
đã cài, mở app và theo dõi 10 giây xem app có dừng hay crash không.

- Đặt địa chỉ tablet một lần trong `release.env` (`CROSSDESK_ANDROID_DEVICE="<host>:<port>"`). Không ghi địa
  chỉ này vào tệp commit nào; script cũng không in nó. Gỡ lỗi không dây đổi cổng mỗi lần bật lại, khi đó
  script tự tìm cổng mới (32768-60999) trên đúng host đó. Máy mới phải ghép đôi trước bằng
  `adb pair <host>:<cổng ghép đôi>`.
- Mở khoá tablet trước khi chạy và để mắt tới màn hình: HyperOS có thể hỏi có cho cài qua adb không, và tự
  huỷ sau khoảng 12 giây khi không ai bấm. Chép APK qua Tailscale mất hơn một phút nên hộp này hiện muộn.
  Lần thử ngày 2026-12-19: cài lần đầu phải bấm cho phép, còn cài đè cùng chữ ký bốn phút sau thì hộp tự
  đóng. Chưa biết HyperOS nhớ lựa chọn đó bao lâu, nên lần nào cũng giữ tablet mở khoá.
- Script **không bao giờ** gỡ app, xoá dữ liệu hay hạ phiên bản. Khi bản đang cài ký bằng khoá khác, ví dụ
  APK chính thức của upstream, script dừng với `Signer mismatch` và không đổi gì trên tablet. Gỡ app làm
  mất danh tính thiết bị và các kết nối đã lưu, nên chỉ chủ máy được quyết định.
- App còn chạy chưa có nghĩa là đã vào mạng: xem trang chủ của app hiện đã kết nối máy chủ, và **Cài đặt →
  Máy chủ** hiện máy chủ mặc định `crossdesk.ecom.io.vn:9099`.

### Thêm APK vào release đã công bố

Dùng khi một release đã có sẵn mà thiếu APK, như `v1.7.13-2-20261219`. `publish.sh` từ chối tag đã tồn tại,
nên thêm bằng tay. Chỉ thêm tệp mới và cập nhật `SHA256SUMS.txt`, không ghi đè asset nào khác:

```bash
V=v1.7.13-2-20261219
scripts/release/release.sh "$V" --platforms android
WORK="$(mktemp -d)"
gh release download "$V" -R thuongtin/crossdesk -p SHA256SUMS.txt -D "$WORK"
grep -F " crossdesk-android-arm64-$V.apk" "dist/$V/SHA256SUMS.txt" >>"$WORK/SHA256SUMS.txt"
gh release upload "$V" "dist/$V/crossdesk-android-arm64-$V.apk" -R thuongtin/crossdesk
gh release upload "$V" "$WORK/SHA256SUMS.txt" --clobber -R thuongtin/crossdesk
```

Sau đó tải lại toàn bộ asset và chạy `shasum -a 256 -c SHA256SUMS.txt` như bước 5. Khi APK build từ commit
mới hơn commit của tag, ghi commit đó vào mô tả release. Feed không đổi theo cách này: app Android chỉ thấy
mục `android-arm64` từ lần `--publish` kế tiếp, còn trước đó trang About báo không kiểm được cập nhật.

## 5. Xử lý sự cố

- **Keychain ký đang khoá**: `build_macos.sh` dừng trước khi build và in lệnh
  `security unlock-keychain` cần chạy. Chủ máy tự mở rồi chạy lại. Nếu codesign vẫn chờ quyền
  truy cập, probe tự dừng sau 90 giây; đóng hộp thoại đang mở (nếu có) trước khi chạy lại.
- **Notarize trượt**: phản hồi và nhật ký của Apple nằm trong `<CROSSDESK_RELEASE_MACOS_DIR>/notary`.
  Đọc lý do trước khi gửi lại; hay gặp nhất là thiếu Hardened Runtime, thiếu timestamp hoặc có
  binary ad-hoc hay của team khác.
- **`install_android.sh` không tới được tablet**: kiểm tablet đang bật, Tailscale đang kết nối và Wireless
  debugging còn bật trong Developer options. `adb devices` phải hiện thiết bị ở trạng thái `device`;
  `unauthorized` nghĩa là phải chấp nhận khoá của máy Mac trên màn hình tablet.
- **`INSTALL_FAILED_USER_RESTRICTED: Install canceled by user`**: không ai bấm cho phép trên tablet, thường vì
  máy đang khoá hoặc tắt màn hình. Mở khoá rồi chạy lại `install_android.sh`. Nếu phải gỡ một app khác chữ ký,
  chỉ gỡ khi chủ máy đang cầm tablet: thử `adb install -r` trước đó chỉ dừng ở bước so chữ ký, không cho biết
  máy có đòi xác nhận hay không.
- **APK mang đường dẫn máy build**: `CROSSDESK_RELEASE_ANDROID_DIR` hoặc cache xmake từng nằm trong thư mục
  home. Trỏ lại ra ngoài thư mục home, xoá `xmake/` và `packages/` trong thư mục build rồi build lại.
- **Build một nền tảng lỗi**: xem `dist/<version>/logs/<platform>.log`. Có thể dry-run lại riêng
  nền tảng đó bằng `--platforms <platform>`. `--publish` luôn build lại cả các nền tảng được chọn.
- **`upload-pack: not our ref` khi chuẩn bị bản clone build** (kèm `Errors during submodule fetch:
  deps/submodules/minirtc`): upstream đã force-push minirtc, nên commit minirtc mà một commit cũ trong
  lịch sử ghim không còn tải được. Bước fetch của bản clone build (`prepare_clone` trong `lib.sh`,
  `windows/build.ps1`) phải giữ `--no-recurse-submodules`; `git submodule update` sau đó chỉ lấy
  commit minirtc mà commit cần build ghim. Lỗi này xảy ra lần đầu khi sync upstream v1.7.13-4.
- **Đọc lại draft lỗi**: release vẫn là draft (chưa có tag công khai). Kiểm tra rồi xoá bằng
  `gh release delete <version> -R thuongtin/crossdesk` và chạy lại với cùng phiên bản.
- **Lỗi sau khi đã công bố release, trước khi cập nhật feed**: không ghi đè asset. Bản đó vẫn tải
  được bằng tay nhưng app chưa thấy cập nhật. Sửa nguyên nhân rồi phát hành số build mới.
- **Push feed bị từ chối** (nhánh `desktop-updates` vừa đổi): release đã công bố, feed chưa đổi.
  Sinh lại feed từ bản `desktop-updates` mới nhất bằng `make_release_feed.py` (tham số giống
  `publish.sh`), commit vào một worktree của `origin/desktop-updates` và push thường.
- **Bước kiểm kết nối signaling trượt**: đọc `error` và `reached` trong
  `dist/<version>/gate/signaling/<platform>.json`. `reached` là `none` thì app không mở được
  WebSocket: kiểm mạng, DNS và CA của máy build (`TLS certificate verification failed`), hoặc server
  đang sập. `websocket_open` kèm `app did not request a replacement ID for a rejected ID` nghĩa là
  app không còn tự thay ID bị từ chối, đúng lỗi của v1.7.7-7. `login failed: CREDENTIAL_RATE_LIMITED`
  là do chạy bước kiểm quá nhiều lần từ cùng địa chỉ: chờ 15 phút. Log của minirtc nằm trong thư mục `log_directory`
  dưới thư mục tạm của máy build đó (Linux: `dist/<version>/gate/signaling/linux-profile/`); xoá thư
  mục này sau khi đọc.
- **Ngừng cung cấp một bản cập nhật**: tạo commit trên `desktop-updates` khôi phục feed đã biết
  tốt (`git revert`, push thường). Trình cập nhật chặn hạ phiên bản nên máy đã cài vẫn giữ bản
  mới; cài bản phục hồi riêng khi cần.

## 6. Bảo mật

- Không in, xuất hay chép chứng thư, mật khẩu, token hay khoá bí mật (kể cả file `.p8` và file env
  chứa thông tin notarize). Script chỉ đọc tên identity trong keychain, đọc khoá Ed25519 từ file
  để ký trong thư mục tạm, và không đọc secret trong keychain hay đổi cấu hình keychain. Keystore và mật
  khẩu ký APK cũng chỉ được truyền bằng đường dẫn tệp.
- Output của `codesign -dv`, `security find-identity` và `pkgutil --check-signature` chứa họ tên
  và Team ID: không dán vào repo, issue hay PR.
- Mọi lệnh `gh` ghi dữ liệu đều có `-R thuongtin/crossdesk`. Không tạo release, PR, issue hay
  comment trên `kunkundi/crossdesk`, không đổi push URL của remote `upstream`.
- Không force-push `mcp` hay `desktop-updates`.
