# Kiểm tra hồi quy cục bộ

Fork không dùng GitHub Actions (tốn phí cho chủ dự án), nên `scripts/verify_local.sh` đóng vai CI: chạy cùng một bộ kiểm tra trên Mac, trên Windows (Git Bash qua ssh) và trên WSL (qua ssh). Mỗi kiểm tra chặn một lớp lỗi đã xảy ra ít nhất hai lần, và `scripts/verify/prove_regressions.py` chứng minh kiểm tra đó báo đỏ trên mã cũ.

[Danh mục tài liệu](README.md) · [Phát hành](RELEASE.md) · [Đồng bộ upstream](UPSTREAM_SYNC.md)

## Cách chạy

```bash
scripts/verify_local.sh                 # cả ba máy: mac, windows, wsl
scripts/verify_local.sh mac             # chỉ Mac này
scripts/verify_local.sh windows wsl     # chỉ hai máy xa
scripts/verify_local.sh mac --artefacts build/macosx/arm64/release/CrossDesk.app

scripts/verify/run_checks.sh            # một máy, ngay tại chỗ (Mac, Linux hoặc Git Bash)
scripts/verify/run_checks.sh --list     # danh sách kiểm tra và lớp lỗi
scripts/verify/run_checks.sh --only version-format --only cpp/clipboard_property_test

python3 scripts/verify/prove_regressions.py          # chứng minh từng kiểm tra đỏ trên mã cũ
python3 scripts/verify/prove_regressions.py --list
```

Kết quả: dòng cuối `verify_local: ALL OK (...)` và exit 0, hoặc `verify_local: FAILED on: ...` và exit 1. Log đầy đủ của từng máy nằm ở `build/verify/<thời điểm>-<pid>/` (thư mục `build/` không vào git).

`--artefacts` chỉ được quét trên Mac này, nên phải đi cùng máy `mac`; `verify_local.sh windows --artefacts ...` bị từ chối thay vì báo ALL OK mà chưa quét gì.

Máy cần có:

| Máy | Cần | Ghi chú |
| --- | --- | --- |
| Mac | Python 3.9 trở lên, `c++` (Xcode Command Line Tools), header nlohmann/json, `shellcheck`, package Slint mà `apps/desktop/xmake/options.lua` ghim, trong cache xmake | Header nlohmann lấy từ cache xmake hoặc Homebrew; thiếu `shellcheck` trên Mac là FAIL. Package Slint có sẵn sau một lần build CrossDesk bằng xmake (`~/.xmake/packages/s/slint/<phiên bản>/`); đặt `CROSSDESK_SLINT_PACKAGE` để chỉ thẳng thư mục cài. Thiếu package là FAIL. |
| Windows | Git Bash, `py -3`, `g++` (WinLibs hoặc MSYS2) | Chạy trong `C:\build\crossdesk-verify\run-<token>`, không đụng `C:\build\crossdesk`. |
| WSL | Python 3.9 trở lên, `g++` | Chạy trong `~/crossdesk-verify/run-<token>` với `nice -n 19` và `XMAKE_GLOBALDIR` riêng. Không vào thẳng được cổng 2222 thì tự đi vòng qua máy Windows, dùng đúng cổng ssh của máy Windows. |

Địa chỉ máy xa lấy từ các khoá `CROSSDESK_RELEASE_{WINDOWS,LINUX}_SSH[_PORT]` trong `~/.config/crossdesk/release.env`. Script chỉ đọc đúng các khoá đó, không `source` cả tệp. Biến môi trường `CROSSDESK_VERIFY_WINDOWS_SSH`, `CROSSDESK_VERIFY_WSL_SSH`, `CROSSDESK_VERIFY_WSL_JUMP` và các biến khác ở đầu `scripts/verify_local.sh` ghi đè được giá trị đó.

Máy xa nhận một bản `git ls-files` của cây mã hiện tại (kể cả thay đổi chưa commit) cùng header nlohmann. Mỗi lượt chạy giải nén vào thư mục `run-<token>` riêng, nên hai lượt chạy song song trên cùng máy không kiểm nhầm cây mã của nhau. Cây mã bị xoá khi chạy xong, còn thư mục `run-*` sót lại từ lượt bị ngắt được dọn sau 12 giờ. Không máy nào cần clone repo hay mạng ra ngoài. Kiểm tra không chạy CrossDesk, không đụng bản CrossDesk đang chạy, không mở hộp thoại hỏi mật khẩu.

## Không tin exit 0

Mỗi máy in một transcript có sentinel:

```text
VERIFY-BEGIN platform=windows token=<ngẫu nhiên> commit=<commit>
VERIFY-INFO python=3.12.10 cxx=g++ nlohmann=found
VERIFY-PLAN py/scripts/release cpp/join_tracking_test ... version-order-cpp
VERIFY-RESULT version-format PASS 0.4s ok
  | dòng chi tiết khi FAIL hoặc SKIP
VERIFY-SUMMARY pass=20 fail=0 skip=2
VERIFY-END <token>
```

`run_checks.py --validate` đọc lại transcript và chỉ cho qua khi: có đúng một `VERIFY-BEGIN` với nền tảng và token của lượt này; `VERIFY-PLAN` đúng danh sách kiểm tra mong đợi; mọi kiểm tra có `VERIFY-RESULT` theo đúng thứ tự; không có FAIL; SKIP chỉ nằm trong danh sách được phép; `VERIFY-SUMMARY` khớp số đếm; `VERIFY-END <token>` là dòng cuối. `verify_local.sh` đòi cả transcript hợp lệ lẫn exit 0. Khi chạy thẳng `run_checks.sh` không qua `--validate`, SKIP ngoài danh sách được phép cũng tự thành FAIL và exit khác 0. Phiên ssh đứt giữa chừng, transcript cũ, kiểm tra biến mất hay bộ test chạy 0 test đều thành FAIL.

Mỗi kiểm tra cũng tự đòi dấu hiệu thành công: bộ test Python phải in `Ran N` với N > 0 và `OK`, mỗi test C++ phải in đúng dòng `... passed` của nó. Đường dẫn home, thư mục tạm và tên tài khoản bị che (`<root>`, `<tmp>`, `~`, `<user>`) trước khi in.

SKIP được phép:

| Kiểm tra | Nền tảng được SKIP | Lý do |
| --- | --- | --- |
| `shellcheck` | windows, wsl, linux | Chưa cài `shellcheck`; Mac vẫn bắt buộc. |
| `macos-helper-layout` | windows | Cần bit quyền POSIX mà NTFS không giữ. |
| `macos-uninstall-failure` | windows | Chạy `uninstall.sh` với stub là script `#!/bin/sh` có bit thực thi, thứ mà Git Bash trên NTFS không cung cấp. |
| `version-order-cpp` | linux | Máy Linux ngoài bộ ba máy có thể thiếu trình biên dịch C++ hoặc header nlohmann; `verify_local.sh` gửi kèm header cho WSL. |
| `slint-layout` | windows, wsl, linux | Máy Windows và WSL không có package Slint dựng cho trình biên dịch của bộ kiểm tra (`g++` của WinLibs, `XMAKE_GLOBALDIR` riêng trên WSL), và bố cục do renderer phần mềm của Slint vẽ giống nhau trên mọi nền tảng; Mac vẫn bắt buộc. |

## Lớp lỗi và kiểm tra

| Lớp | Lỗi | Kiểm tra | Chứng minh đỏ trên mã cũ |
| --- | --- | --- | --- |
| 1 | Cập nhật macOS hỏi mật khẩu admin | `macos-helper-layout`: chạy thật các bước đóng gói của `pkg_arm64.sh` và `pkg_x64.sh` với binary giả trong thư mục tạm, kiểm helper nằm trong `Contents/Library/LaunchServices` và thuộc bundle, `postinstall` gọi `update_helper_install`; kiểm `update_helper_postinstall.sh` cài vào `/Library/PrivilegedHelperTools` và `/Library/LaunchDaemons` với `root:wheel`, quyền 755 và 644. | `pkg_arm64.sh` ở `eda71795^`; gỡ dòng gọi `update_helper_install` khỏi `autostart_postinstall.sh`. |
| 2 | Cửa sổ Windows trắng sau khi mở khoá | `session-return-wiring` (nối dây tĩnh trong `gui_application.cpp`), `cpp/session_return_policy_test`. | `gui_application.cpp` ở `557c683c^`, `02830781^`, `a564f4c1^`; đột biến xử lý mở khoá trước khi các sự kiện phiên lắng xuống, so mốc `GetTickCount` sai khi bộ đếm quay vòng. |
| 3 | Clipboard giữa các máy sai | `cpp/clipboard_property_test` (URI tệp, giao thức clipboard web), `cpp/clipboard_flow_test` (luồng clipboard của upstream v1.7.10 trong `clipboard_controller.cpp` và `gui_application.cpp`: mật khẩu sao chép chỉ ở máy này, relay theo thiết bị và không về máy nguồn, giữ bản sao khi chưa có người nhận, đồng bộ lại khi lấy lại focus), `cpp/clipboard_log_limiter_test`. | `clipboard_file_uri.h` ở `5aec9926^`; đột biến chunk bỏ qua header; ghi mật khẩu thẳng vào SDL, `SetLocalTextWithoutSync` không ghi nhận lần ghi, relay theo phiên thay vì theo thiết bị (`479d5ca7`), relay ngược về máy nguồn, bỏ bản sao khi chưa có người nhận, lấy lại focus cửa sổ stream mà không đồng bộ lại. |
| 4 | Giao diện lệch, tràn, bị cắt hoặc không đồng bộ (ba lần tới 2026-11-28, rồi 2026-12-09 và 2026-12-13: công tắc Outgoing/Incoming có khung vuông viền xám dày bao quanh viên thuốc cam bo tròn, lệch lề và thấp hơn tiêu đề bên cạnh) | `cpp/window_fit_scale_test` (hệ số thu nhỏ cửa sổ chính theo màn hình và DPI), `slint-tokens` (`scripts/verify/slint_tokens_gate.py`: tệp `.slint` ngoài `design_tokens.slint` không được viết cứng màu `#hex`, `rgb()`/`hsl()`, `Colors.*` trừ `transparent`, tên màu CSS viết trần như `white`, cũng như độ dài khác 0 cho `border-radius`, `border-width`, cỡ chữ, `spacing`/`padding` hay độ dài trong một `global` khác; ngoại lệ phải nằm trong `scripts/verify/slint_tokens_allowlist.txt` kèm lý do, và mỗi mục `allow` chỉ cho phép đúng một giá trị (cả lời gọi `rgb(...)`, không phải mọi `rgb(`). Cơ chế `pending <tệp> <loại> <số>` cho mã viết trước khi có token vẫn còn (vượt mức là FAIL, thấp hơn mức cũng là FAIL để mức chỉ đi xuống), nhưng sau khi mọi màn hình chuyển sang token thì danh sách không còn dòng `pending` nào, chỉ còn các dòng `allow` có lý do; `python3 scripts/verify/slint_tokens_gate.py --list` in những gì còn lại), `slint-layout` (`scripts/verify/slint_layout_gate.py`: biên dịch `crossdesk_ui.slint` thật bằng `slint-compiler` của package Slint trong cache xmake với đúng cờ của `apps/desktop/xmake/rules/slint.lua`, rồi chạy `slint_password_dialog_layout_test`, `slint_main_window_layout_test`, `slint_settings_layout_test`, `slint_popup_render_test`, `slint_ui_smoke_test` bằng renderer phần mềm, không mở cửa sổ; mỗi test bố cục chạy ở mọi ngôn ngữ, mỗi cấu hình màn hình 100%, 125%, 150%, 1366x768 và 1280x800 là một tiến trình song song, khoảng hai phút; `slint_main_window_layout_test` còn đòi cửa sổ chính đầu tiên của tiến trình vẽ giống hệt một cửa sổ tạo sau nó, tức icon Font Awesome không bị cắt; `apps/desktop/tests/slint_segmented_probe.h` đo từng điều khiển phân đoạn `PostcardSegmented` (ID/IP trên thanh công cụ, Outgoing/Incoming, các tab Settings) trên ảnh render: viền ngoài đủ hai cạnh, viên chọn phủ đúng nửa được chọn, mép trong nằm giữa track, lề trên, dưới và ngoài đều 3px theo tỉ lệ, nhãn nằm gọn trong nửa của nó; Outgoing/Incoming còn phải cao bằng hàng tiêu đề Recent Devices và căn giữa theo chiều dọc; hai tiêu đề mục Recent Devices và This device phải cùng cỡ chữ và nằm trên cùng một đường giữa (test đặt cùng một chuỗi cho cả hai rồi so bề rộng, hàng trên và hàng dưới của nét chữ); tab Settings phải đổi khi bấm nửa kia và giữ nguyên khi bấm lại nửa đang chọn; `apps/desktop/tests/slint_component_probe.h` đo các component dùng chung còn lại trên ảnh render: công tắc `PostcardSwitch` trong Settings ở trạng thái bật, tắt và bị khoá có track đúng `ControlSize.switch-width` x `switch-height`, thumb lùi đều 3px ở cả bốn phía (trên và dưới bằng nhau), nằm bên phải khi bật; hộp kiểm `PostcardCheckbox` của hộp thoại mật khẩu là ô vuông `ControlSize.check`; `slint_popup_render_test` tìm nút theo màu token (viền `Palette.border`, đỏ `Palette.danger`, màu nhấn `Palette.accent` của nút chính) thay cho màu trắng, đỏ và xanh của các biến thể nút cũ), `icon-font-order` (`InitializeUi` trong `gui_application.cpp` đăng ký Font Awesome bằng `RegisterBeforeFirstWindow` trước khi `SlintUi` tạo `main` và `wall`, sau khi đã chọn backend Slint, ẩn biến Wayland và đặt app id). | Đột biến bỏ qua khung cửa sổ, cho hệ số vượt 1 trên màn hình lớn; hộp thoại mật khẩu cố định 360px (hàng nút tiếng Nga tràn), hộp kiểm lệch lưới, mật khẩu hiện chữ thường, liên kết sao chép lỗi hiện khi chưa có lỗi, Confirm bật khi ô trống, mã mời 9 ký tự bị chặn ở hộp thoại ID hoặc IP (từ v1.7.10), Esc không huỷ; `localization_data.h` ở `ced77f14` (thiếu ba hàng `join_*` từ `2b6a22f7`, tiêu đề hộp thoại rỗng); hàm `RegisterBeforeFirstWindow` không còn đăng ký font; `gui_application.cpp` ở `3507ccaa` (v1.7.10 trước khi sửa icon bị cắt ở cửa sổ đầu tiên); đăng ký Font Awesome sau khi tạo `SlintUi`; nền `PostcardButton` viết bằng mã hex thay cho `Palette.canvas`; cùng nền đó viết bằng tên màu trần `white`; một mục `allow ... color rgb(` phủ mọi màu `rgb()` trong tệp; viên chọn của điều khiển phân đoạn có bán kính 6px riêng (viên thuốc của 2026-12-13); thêm một cỡ chữ cứng vào `main_window.slint` vượt mức `pending`; thêm một global độ dài thứ hai ngoài `design_tokens.slint`; viên chọn bị đẩy lên sát viền trên (lệch lề); công tắc Outgoing/Incoming cao 28px, thấp hơn hàng tiêu đề; tiêu đề This device không nhận `shared-size` (hai tiêu đề mục khác cỡ như ảnh tiếng Việt 2026-12-13); tiêu đề This device thấp hơn Recent Devices 11px như trước 2026-12-13; công tắc có track cỡ `MiniToggleSwitch` cũ 29x16; thumb công tắc bị đẩy lên sát viền trên (lệch lề); ô hộp kiểm vẽ ở cỡ `ImGuiCheckBox` cũ 21px. Từ v1.7.10, `py/localization` còn đòi mọi chuỗi có chữ Hán trong mã C++ desktop (kể cả chuỗi gán vào biến như `join_error_`) phải có trong catalog. |
| 5 | Kết nối treo ở "Receiving screen" / "P2P Connecting" | `cpp/join_tracking_test` (đường ID dùng Join có theo dõi của MiniRTC từ upstream v1.7.10: `MiniRtcStartTrackedJoin` có hạn chót hữu hạn, khung hình GUI gọi `PollPendingIdJoins`, mỗi kiểu hết hạn thành lỗi và đóng phiên, đóng phiên thì huỷ Join), `cpp/frame_wait_hint_test`. | Đột biến: quay lại `MiniRtcJoinConnection` không hạn chót, hạn chót 0, bỏ lời gọi `PollPendingIdJoins`, hết hạn chờ trả lời mà không đóng phiên, đóng phiên mà không huỷ Join. |
| 6 | Tag `v<M.m.p>-<n>-<YYYYMMDD>` đọc sai | `version-format` (sinh tag ngẫu nhiên, chạy thật `lib.sh`, `make_release_feed.py`, `make_fork_update_manifest.py`, khối `CFBundleVersion` của `pkg_arm64.sh` và `build_macos.sh`), `version-order-cpp` (biên dịch `IsNewerVersion` thật trong `libs/wire`). | `pkg_arm64.sh` và `build_macos.sh` ở `5b9fa5ea^`; `TAG_PATTERN` nhận nhiều số build; bỏ giới hạn BUILD tối đa 999; `IsNewerVersion` coi cùng build là mới hơn hoặc bỏ qua số build. |
| 7 | Bộ cài Windows không mặc định English, còn tiếng Trung hoặc chữ chưa dịch | `installer-language` (`nsis_script.nsi`: English là `MUI_LANGUAGE` đầu tiên, tiếng Trung chỉ khi ngôn ngữ giao diện chính là 0x04, lệnh hiện chữ không có chữ cứng, mọi `$(CD_*)` có trong `installer_strings.nsh` và mỗi khóa đủ mọi ngôn ngữ `MUI_LANGUAGE`; script `.cmd` và `.bat` bộ cài chép vào máy, như `Repair-CrossDesk-Service.cmd.in`, không có chữ CJK và script sửa dịch vụ có thông báo tiếng Việt; trên Windows, `build.ps1` chép mẫu script này vào thư mục gate), `app-default-language` (giá trị mặc định trong `config_center`, `runtime_state.h`, `main_window.slint`, `main.cpp`). | `nsis_script.nsi` ở `5748b8a3^` và ở `a427a022` (upstream v1.7.9-1); `nsis_script.nsi` và `Repair-CrossDesk-Service.cmd.in` ở `78ce34a8` (upstream v1.7.10, phím tắt và thông báo sửa dịch vụ bằng tiếng Trung); script sửa dịch vụ chỉ có tiếng Anh; ánh xạ mọi ngôn ngữ khác 0 sang tiếng Trung; `MessageBox` chữ cứng thay cho `$(CD_RequiresWindows10)`; khóa chưa định nghĩa; khóa thiếu bản tiếng Việt; năm tệp ở `ae643a35^`. |
| 8 | Đường dẫn máy build lọt vào binary | `build-path-wiring` (`build_macos.sh`, `build_windows.sh`, `build_linux.sh` bật remap và quét artefact; biên dịch thử với cờ trong `build_paths.lua` rồi quét file object), `build-path-artefacts` (quét artefact thật như `strings`, ASCII và UTF-16, chỉ khi có `--artefacts`). | `build_macos.sh` ở `91756bd4^`; đổi cờ thành `-fmacro-prefix-map`; artefact mẫu có `/Users/<tên>/` và `C:\Users\<tên>\`; artefact mẫu chỉ có `/home/<tên>/` của một tài khoản Linux khác. |
| 9 | `ssh` không có `-n` nuốt stdin | `ssh-stdin` (mọi lệnh `ssh` trong script shell phải có `-n`, chuyển hướng stdin, hoặc ghi chú `# ssh-stdin: intentional`), `shellcheck` (so với `scripts/verify/shellcheck_baseline.json`). | `build_windows.sh` và `build_linux.sh` ở `3ca15698`; gỡ `-n`; bỏ ngoặc kép quanh mảng tuỳ chọn ssh. |
| 10 | Build release trượt vì `PostcardStyle` thiếu thuộc tính mà upstream thêm vào `WorkbenchStyle`. Mới xảy ra một lần (sync v1.7.9-1, `muted-text`), nhưng có thể lặp lại ở mỗi lần sync và chỉ lộ ra khi biên dịch Slint trong bản build release. | `slint-style-members` (mọi `Global.thành-viên` trong `apps/desktop/src/gui/ui` phải có trong global mà tên đó trỏ tới, tính cả tên nhập kèm `as`; từ khi mọi tệp đọc thẳng token, global được kiểm chủ yếu là `Palette` trong `design_tokens.slint`). | `main_window.slint` đọc tên upstream `muted-text` từ `Palette` (tên fork là `text-muted`); gỡ `accent` khỏi `Palette`. |
| 11 | Build Linux trong release trượt vì `build_in_rootfs.sh` (bản sao tay các bước CI chạy trong rootfs của image ghim) không theo kịp CI upstream: v1.7.8 thiếu `libfribidi-dev`, v1.7.9-1 thiếu `libsystemd-dev`, `libwayland-dev`, `libxkbcommon-dev`, `libatspi2.0-dev` và `verify-build-image.sh` đòi Rust 1.95.0 trong khi image ghim có Rust 1.92.0. | `linux-ci-mirror` (mọi module `pkg-config` và gói `apt-get install` trong bước "Ensure Linux desktop build dependencies" của `.github/workflows/build.yml` phải có trong `build_in_rootfs.sh`; mọi cờ `xmake f` của job Linux phải có cùng giá trị; Rust mà `verify-build-image.sh` đòi, tính với biến `remote_build.sh` truyền vào, phải khớp đuôi `-rust` của `LINUX_BUILD_IMAGE_TAG` trong `lib.sh`). | `build_in_rootfs.sh` ở `df3471ba` và ở `d2e8f3a9~1`; bỏ `--setenv CROSSDESK_BUILD_IMAGE_TAG` khỏi `remote_build.sh`. |
| 12 | Trình gỡ cài đặt macOS báo đã gỡ xong, quên biên nhận gói và tự xoá dù macOS không cho xoá một phần (lần đầu: ứng dụng bị quyền App Management chặn, sửa ở `28444089`; lần hai: driver micrô ảo ở sync v1.7.9-1), nên người dùng không chạy lại được. | `macos-uninstall-failure` (chạy `uninstall.sh` thật trong thư mục tạm với stub cho `launchctl`, `pkgutil`, `dscl`, `sudo`, `ps` và một `rm` từ chối đúng một đường dẫn: khi ứng dụng hoặc driver micrô không xoá được, script phải thoát khác 0, giữ lại chính nó và biên nhận gói tương ứng; chạy lại phải gỡ nốt). SKIP trên Windows. | `uninstall.sh` ở `2c8f6935`; bỏ `return 1` sau thông báo App Management. |

Ngoài các cổng trên, `run_checks.py` chạy mọi bộ test Python có sẵn (`scripts/release`, `.github/scripts`, `localization`, `scripts`, `scripts/verify`).

`prove_regressions.py` chép cây mã vào thư mục tạm, chạy từng kiểm tra trên bản sạch (phải PASS), rồi áp mã cũ hoặc đột biến và đòi kiểm tra đó FAIL. Mã cũ lấy bằng `git show <commit sửa lỗi>^:<tệp>`. Đột biến phải khớp đúng một chỗ, nên khi mã đổi thì kịch bản báo lỗi thay vì lặng lẽ thành no-op. Test C++ chạy với thư mục làm việc là cây đang kiểm, vì vài test đọc mã nguồn bằng cách đi ngược từ thư mục làm việc lên gốc repo. Với test C++, mã cũ thường không còn biên dịch được với test hiện tại vì API đã đổi, mà lỗi biên dịch không chứng minh được hành vi, nên các kịch bản C++ dùng đột biến hành vi.

## Chưa phủ

| Phần | Lý do |
| --- | --- |
| Chụp màn hình cửa sổ Windows sau khi mở khoá | Cần chạy CrossDesk, khoá và mở khoá phiên, giành foreground. Thay bằng `session-return-wiring` và `cpp/session_return_policy_test`. |
| `connection_status_protocol_test` | Test đọc mã nguồn submodule MiniRTC, mà cây mã gửi sang máy xa và cây tạm của `prove_regressions.py` không chứa submodule. Trước đây binary treo khi không tìm thấy submodule; giờ nó báo lỗi ngay. Chạy tay trên Mac: build target `connection_status_protocol_test` rồi chạy từ gốc repo. |
| `macos_update_helper_test`, cài gói macOS thật | Cần xmake, OpenSSL, `xar`, quyền root và có thể hiện hộp thoại mật khẩu. |
| Test bố cục Slint trên Windows và WSL | Xem bảng SKIP được phép: chỉ Mac chạy `slint-layout`. |
| Toạ độ và kích thước viết cứng (`x`, `y`, `width`, `height`, `min-width`...), `font-weight`, `stroke-width`, `letter-spacing`, `opacity` trong tệp `.slint` | `slint-tokens` chỉ chặn màu, bán kính, độ dày viền, cỡ chữ và khoảng cách. Hình học riêng của từng màn hình (ví dụ chiều rộng một cột) không có token chung có nghĩa, nên do `slint-layout` kiểm bằng ảnh render thay vì kiểm tĩnh. |
| Ảnh chụp ứng dụng thật trước và sau khi đổi giao diện | Cần build release và màn hình ảo (Xvfb trên WSL như PR 32); `slint-layout` chỉ render bằng renderer phần mềm trong tiến trình test. Chụp tay theo `docs/UI_CONSISTENCY.md`, che ID thiết bị, đính kèm vào PR. |
| Trạng thái hover, pressed và focus của từng thành phần dùng chung, tooltip | `slint-layout` kiểm hình dạng ở trạng thái nghỉ của điều khiển phân đoạn, công tắc và hộp kiểm, trạng thái khoá của công tắc, và hành vi bấm của điều khiển phân đoạn; màu hover, pressed và viền focus lấy từ token nên `slint-tokens` giữ chúng đồng bộ, nhưng không có test render nào rê chuột qua từng nút hay chờ tooltip hiện. |
| Hình học của hàng danh sách (`SettingsRow`), thẻ (`PostcardCard`), vỏ hộp thoại (`DialogSurface`) và overlay của cửa sổ phiên | Các test bố cục kiểm chúng không tràn, không bị cắt và chữ vừa ở mọi scale và ngôn ngữ, còn màu, viền và bán kính do `slint-tokens` giữ; chưa có probe đo riêng chiều cao hàng hay lề trong của thẻ như probe của điều khiển phân đoạn và công tắc. |
| Hành vi chạy thật của `clipboard_controller.cpp` (từ v1.7.10 fork dùng luồng clipboard của upstream thay cho policy chuyển tiếp của `d9735090`, `f5ac200d`) | Logic nằm trong controller phụ thuộc SDL; `cpp/clipboard_flow_test` chỉ kiểm mã nguồn các bước chính, chưa chạy controller với clipboard thật. |
| Artefact Windows (NSIS) | Quét cần giải nén bộ cài bằng 7z; truyền thư mục đã giải nén qua `--artefacts` thì quét được. |
| Lệnh `ssh` gọi từ Python (`subprocess`) | `ssh-stdin` chỉ đọc script shell. |
| Biên dịch thử cờ remap trên Windows | Release Windows dùng MSVC (`/d1trimfile`), máy kiểm tra không có `cl`. |
| `shellcheck` trên Windows và WSL | Chưa cài; được phép SKIP. |
| Test conformance cần bit thực thi POSIX | NTFS không giữ bit thực thi, nên các test này SKIP trên Windows. |

## Thêm kiểm tra mới

1. Cổng tĩnh: thêm hàm `@gate("<tên>", <lớp>)` trong `scripts/verify/regression_gates.py`, trả về danh sách vấn đề (rỗng là đạt), ném `Skip` khi thiếu công cụ. Test C++: thêm vào `CPP_TESTS` trong `scripts/verify/run_checks.py`, test phải in một dòng thành công riêng.
2. Nếu được phép SKIP trên nền tảng nào thì khai báo trong `ALLOWED_SKIPS`.
3. Thêm ít nhất một kịch bản vào `SCENARIOS` trong `scripts/verify/prove_regressions.py`, ưu tiên mã cũ của chính commit sửa lỗi.
4. Chạy `python3 scripts/verify/prove_regressions.py --only <tên>` rồi `scripts/verify_local.sh`.
