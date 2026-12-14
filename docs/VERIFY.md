# Kiểm tra hồi quy cục bộ

Fork không dùng GitHub Actions (tốn phí cho chủ dự án), nên `scripts/verify_local.sh` đóng vai CI: chạy cùng một bộ kiểm tra trên Mac, trên Windows (Git Bash qua ssh) và trên WSL (qua ssh). Mỗi kiểm tra chặn một lớp lỗi đã xảy ra ít nhất hai lần, và `scripts/verify/prove_regressions.py` chứng minh kiểm tra đó báo đỏ trên mã cũ.

[Danh mục tài liệu](README.md) · [Phát hành](RELEASE.md) · [Đồng bộ upstream](UPSTREAM_SYNC.md)

## Cách chạy

```bash
scripts/verify_local.sh                 # cả ba máy: mac, windows, wsl
scripts/verify_local.sh mac             # chỉ Mac này
scripts/verify_local.sh windows wsl     # chỉ hai máy xa
scripts/verify_local.sh mac --artefacts build/macosx/arm64/release/CrossDesk.app
scripts/verify_local.sh --long          # test C++ có seed chạy nhiều seed hơn (chậm hơn)

scripts/verify/run_checks.sh            # một máy, ngay tại chỗ (Mac, Linux hoặc Git Bash)
scripts/verify/run_checks.sh --list     # danh sách kiểm tra và lớp lỗi
scripts/verify/run_checks.sh --only version-format --only cpp/clipboard_property_test

python3 scripts/verify/prove_regressions.py          # chứng minh từng kiểm tra đỏ trên mã cũ
python3 scripts/verify/prove_regressions.py --list
```

Kết quả: dòng cuối `verify_local: ALL OK (...)` và exit 0, hoặc `verify_local: FAILED on: ...` và exit 1. Log đầy đủ của từng máy nằm ở `build/verify/<thời điểm>-<pid>/` (thư mục `build/` không vào git).

`--long` đặt `CROSSDESK_VERIFY_LONG=1` cho các test C++ có seed (hiện là `cpp/udp_impairment_test`: 200 seed và 4 lượt socket 1500 gói thay vì 4 seed và 1 lượt 300 gói), nhân hạn giờ của chúng lên 10 lần, và chuyển cờ sang máy xa. Transcript ghi `mode=long` hoặc `mode=short` trong `VERIFY-INFO`; khi chạy `--long`, `--validate` đòi thấy `mode=long`, nên máy xa còn script cũ bỏ qua cờ và chạy bản ngắn sẽ bị báo FAIL thay vì được tính là lượt dài.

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
VERIFY-INFO python=3.12.10 cxx=g++ nlohmann=found mode=short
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
| `macos-bundle-install` | windows, wsl, linux | Cần `codesign`, `pkgbuild`, `pkgutil`, `ditto`, `hdiutil`, `renamex_np` và Security.framework của macOS; Mac vẫn bắt buộc. |
| `version-order-cpp` | linux | Máy Linux ngoài bộ ba máy có thể thiếu trình biên dịch C++ hoặc header nlohmann; `verify_local.sh` gửi kèm header cho WSL. |
| `slint-layout` | windows, wsl, linux | Máy Windows và WSL không có package Slint dựng cho trình biên dịch của bộ kiểm tra (`g++` của WinLibs, `XMAKE_GLOBALDIR` riêng trên WSL), và bố cục do renderer phần mềm của Slint vẽ giống nhau trên mọi nền tảng; Mac vẫn bắt buộc. |

## Lớp lỗi và kiểm tra

| Lớp | Lỗi | Kiểm tra | Chứng minh đỏ trên mã cũ |
| --- | --- | --- | --- |
| 1 | Cập nhật macOS hỏi mật khẩu admin (2026-11-29, 2026-12-02) | `macos-helper-layout`: chạy thật các bước đóng gói của `pkg_arm64.sh` và `pkg_x64.sh` với binary giả trong thư mục tạm, kiểm helper nằm trong `Contents/Library/LaunchServices` và thuộc bundle, `postinstall` gọi `update_helper_install`; kiểm `update_helper_postinstall.sh` cài vào `/Library/PrivilegedHelperTools` và `/Library/LaunchDaemons` với `root:wheel`, quyền 755 và 644. `macos-no-admin-prompt` (tĩnh, mọi máy, `scripts/verify/macos_updater_gates.py`): mã cập nhật macOS và mã dùng chung của trình nâng cấp, sau khi bỏ chú thích, không còn `osascript`, `with administrator privileges`, Authorization Services, `SMJobBless` hay `sudo`; `RunElevated` gọi `InstallWithoutPrivileges` sau helper; thư mục cài khoá thì ném `UpdateBlocked` và GUI hiện `update_install_location_locked` có đủ bản EN và VI; Team ID mong đợi gán từ `CurrentTeamIdentifier()`, tức đọc lúc chạy từ chữ ký của ứng dụng đang chạy. `macos-bundle-install` (chỉ Mac): biên dịch và chạy `apps/desktop/tests/macos_bundle_install_test.cpp`, dựng gói `.pkg` thật bằng `pkgbuild`, ký ad-hoc, đi qua từng đường thất bại của `bundle_install.cpp` (kích thước và SHA-256 lệch feed đã ký, chữ ký hỏng, Team ID thiếu hay lệch, bản đang chạy không có Team ID, signing identifier lệch, thư mục hay cờ trong bundle chặn ghi, volume không đổi chỗ nguyên tử được (ảnh đĩa FAT gắn bằng `hdiutil -nobrowse`, không cần quyền quản trị), lần cập nhật khác đang giữ khóa đổi chỗ, CrossDesk mở lại sau lúc chờ thoát mà trước lúc đổi chỗ, bản mới không chạy được, in sai phiên bản, hoặc đóng stdout rồi treo) rồi một vòng hoán vị có seed; khóa đổi chỗ phải được tiến trình khác thấy trong lúc chạy thử, nhả khi tiến trình chết, không treo trước một FIFO, không bị `flock` hay khóa đọc của người chỉ đọc được tệp sót lại giả mạo, bỏ qua tệp khóa mà người khác ghi được, loại trừ nhau giữa bốn tiến trình cập nhật cùng lúc, và `RestorePreviousVersion` không đưa bản cũ về dưới chân bản mới đang chạy; bất biến: bản đang cài luôn còn nguyên và không sót thư mục `.crossdesk-update-*` hay khóa. `macos-no-admin-prompt` còn đòi `MaintenanceActive` hỏi `SwapInProgress`. `py/scripts/release` kiểm smoke khi build release chọn bản trước là release mới nhất thật sự có gói `crossdesk-macos-arm64-<tag>.pkg` (bỏ bản nháp, pre-release và bản chỉ phát hành cho Windows hay Linux). | `pkg_arm64.sh` ở `eda71795^`; gỡ dòng gọi `update_helper_install` khỏi `autostart_postinstall.sh`; `update_platform.cpp` ở `b560d91b` (còn đường `osascript`); `RunElevated` bỏ cuộc thay vì thử đường người dùng; thư mục cài khoá mà không báo cách sửa; Team ID viết cứng; bỏ so kích thước, bỏ so SHA-256, so SHA-256 phân biệt hoa thường, bỏ `codesign --verify`, bỏ `--strict`, nhận bản mới không có team, khác team, khi bản đang chạy không có team, khác signing identifier, kiểm ghi bỏ qua thư mục con và cờ, chạy thử nhận mọi phiên bản, bản mới không chạy được mà không quay lui, đổi chỗ trên volume không nguyên tử, đổi chỗ không lấy khóa, bỏ lần kiểm cuối trước khi đổi chỗ, quay lui dưới chân bản mới đang chạy, tệp khóa sót lại vẫn chặn lần mở, `flock` chỉ cần quyền đọc của bất kỳ ai chặn mọi lần mở, tệp khóa người khác ghi được vẫn tính, tiến trình con tin bảng khóa chép từ cha, lần cập nhật không tìm khóa của tiến trình khác, tệp khóa sót lại không bao giờ bị xóa, tệp khóa không đọc được dưới umask 077, chờ không hạn chót tiến trình đã đóng stdout, `MaintenanceActive` bỏ qua khóa đổi chỗ, smoke chọn release không có gói Mac, smoke chọn bản nháp hay pre-release. |
| 2 | Cửa sổ Windows trắng sau khi mở khoá | `session-return-wiring` (nối dây tĩnh trong `gui_application.cpp`), `cpp/session_return_policy_test`. | `gui_application.cpp` ở `557c683c^`, `02830781^`, `a564f4c1^`; đột biến xử lý mở khoá trước khi các sự kiện phiên lắng xuống, so mốc `GetTickCount` sai khi bộ đếm quay vòng. |
| 3 | Clipboard giữa các máy sai | `cpp/clipboard_property_test` (URI tệp, giao thức clipboard web), `cpp/clipboard_flow_test` (luồng clipboard của upstream v1.7.10 trong `clipboard_controller.cpp` và `gui_application.cpp`: mật khẩu sao chép chỉ ở máy này, relay theo thiết bị và không về máy nguồn, giữ bản sao khi chưa có người nhận, đồng bộ lại khi lấy lại focus), `cpp/clipboard_log_limiter_test`. | `clipboard_file_uri.h` ở `5aec9926^`; đột biến chunk bỏ qua header; ghi mật khẩu thẳng vào SDL, `SetLocalTextWithoutSync` không ghi nhận lần ghi, relay theo phiên thay vì theo thiết bị (`479d5ca7`), relay ngược về máy nguồn, bỏ bản sao khi chưa có người nhận, lấy lại focus cửa sổ stream mà không đồng bộ lại. |
| 4 | Giao diện lệch, tràn, bị cắt hoặc không đồng bộ (ba lần tới 2026-11-28, rồi 2026-12-09 và 2026-12-13: công tắc Outgoing/Incoming có khung vuông viền xám dày bao quanh viên thuốc cam bo tròn, lệch lề và thấp hơn tiêu đề bên cạnh) | `cpp/window_fit_scale_test` (hệ số thu nhỏ cửa sổ chính theo màn hình và DPI), `slint-tokens` (`scripts/verify/slint_tokens_gate.py`: tệp `.slint` ngoài `design_tokens.slint` không được viết cứng màu `#hex`, `rgb()`/`hsl()`, `Colors.*` trừ `transparent`, tên màu CSS viết trần như `white`, cũng như độ dài khác 0 cho `border-radius`, `border-width`, cỡ chữ, `spacing`/`padding` hay độ dài trong một `global` khác; ngoại lệ phải nằm trong `scripts/verify/slint_tokens_allowlist.txt` kèm lý do, và mỗi mục `allow` chỉ cho phép đúng một giá trị (cả lời gọi `rgb(...)`, không phải mọi `rgb(`). Cơ chế `pending <tệp> <loại> <số>` cho mã viết trước khi có token vẫn còn (vượt mức là FAIL, thấp hơn mức cũng là FAIL để mức chỉ đi xuống), nhưng sau khi mọi màn hình chuyển sang token thì danh sách không còn dòng `pending` nào, chỉ còn các dòng `allow` có lý do; `python3 scripts/verify/slint_tokens_gate.py --list` in những gì còn lại), `slint-layout` (`scripts/verify/slint_layout_gate.py`: biên dịch `crossdesk_ui.slint` thật bằng `slint-compiler` của package Slint trong cache xmake với đúng cờ của `apps/desktop/xmake/rules/slint.lua`, rồi chạy `slint_password_dialog_layout_test`, `slint_main_window_layout_test`, `slint_settings_layout_test`, `slint_popup_render_test`, `slint_ui_smoke_test` bằng renderer phần mềm, không mở cửa sổ; mỗi test bố cục chạy ở mọi ngôn ngữ, mỗi cấu hình màn hình 100%, 125%, 150%, 1366x768 và 1280x800 là một tiến trình song song, khoảng hai phút; `slint_main_window_layout_test` còn đòi cửa sổ chính đầu tiên của tiến trình vẽ giống hệt một cửa sổ tạo sau nó, tức icon Font Awesome không bị cắt; `apps/desktop/tests/slint_segmented_probe.h` đo từng điều khiển phân đoạn `PostcardSegmented` (ID/IP trên thanh công cụ, Outgoing/Incoming, các tab Settings) trên ảnh render: viền ngoài đủ hai cạnh, viên chọn phủ đúng nửa được chọn, mép trong nằm giữa track, lề trên, dưới và ngoài đều 3px theo tỉ lệ, nhãn nằm gọn trong nửa của nó; Outgoing/Incoming còn phải cao bằng hàng tiêu đề Recent Devices và căn giữa theo chiều dọc; hai tiêu đề mục Recent Devices và This device phải cùng cỡ chữ và nằm trên cùng một đường giữa (test đặt cùng một chuỗi cho cả hai rồi so bề rộng, hàng trên và hàng dưới của nét chữ); tab Settings phải đổi khi bấm nửa kia và giữ nguyên khi bấm lại nửa đang chọn; `slint_settings_layout_test` bấm nút của các hàng quyền hệ thống, dịch vụ portable và thư mục lưu tệp (handler test xác nhận cú bấm trúng nút) rồi nhấn Escape, Settings phải đóng: Escape của lớp phủ do `focus-sink` của cửa sổ chính xử lý, không phải tổ tiên của nút, nên nút thay cho `SettingsButton` cũ phải đặt `focus-on-click: false` (PR 35); `apps/desktop/tests/slint_component_probe.h` đo các component dùng chung còn lại trên ảnh render: công tắc `PostcardSwitch` trong Settings ở trạng thái bật, tắt và bị khoá có track đúng `ControlSize.switch-width` x `switch-height`, thumb lùi đều 3px ở cả bốn phía (trên và dưới bằng nhau), nằm bên phải khi bật; hộp kiểm `PostcardCheckbox` của hộp thoại mật khẩu là ô vuông `ControlSize.check`; `slint_popup_render_test` tìm nút theo màu token (viền `Palette.border`, đỏ `Palette.danger`, màu nhấn `Palette.accent` của nút chính) thay cho màu trắng, đỏ và xanh của các biến thể nút cũ), `slint-checkbox-label` (mọi `PostcardCheckbox` bật `show-label: true` phải tự đặt `width` ở cấp thuộc tính của chính nó, vì mặc định hộp kiểm chỉ rộng bằng ô 18px và nhãn bị cắt mất, như hộp mở khoá phiên trên PR 35), `icon-font-order` (`InitializeUi` trong `gui_application.cpp` đăng ký Font Awesome bằng `RegisterBeforeFirstWindow` trước khi `SlintUi` tạo `main` và `wall`, sau khi đã chọn backend Slint, ẩn biến Wayland và đặt app id). | Đột biến bỏ qua khung cửa sổ, cho hệ số vượt 1 trên màn hình lớn; hộp thoại mật khẩu cố định 360px (hàng nút tiếng Nga tràn), hộp kiểm lệch lưới, mật khẩu hiện chữ thường, liên kết sao chép lỗi hiện khi chưa có lỗi, Confirm bật khi ô trống, mã mời 9 ký tự bị chặn ở hộp thoại ID hoặc IP (từ v1.7.10), Esc không huỷ; `localization_data.h` ở `ced77f14` (thiếu ba hàng `join_*` từ `2b6a22f7`, tiêu đề hộp thoại rỗng); hàm `RegisterBeforeFirstWindow` không còn đăng ký font; `gui_application.cpp` ở `3507ccaa` (v1.7.10 trước khi sửa icon bị cắt ở cửa sổ đầu tiên); đăng ký Font Awesome sau khi tạo `SlintUi`; nền `PostcardButton` viết bằng mã hex thay cho `Palette.canvas`; cùng nền đó viết bằng tên màu trần `white`; một mục `allow ... color rgb(` phủ mọi màu `rgb()` trong tệp; viên chọn của điều khiển phân đoạn có bán kính 6px riêng (viên thuốc của 2026-12-13); thêm một cỡ chữ cứng vào `main_window.slint` vượt mức `pending`; thêm một global độ dài thứ hai ngoài `design_tokens.slint`; viên chọn bị đẩy lên sát viền trên (lệch lề); công tắc Outgoing/Incoming cao 28px, thấp hơn hàng tiêu đề; tiêu đề This device không nhận `shared-size` (hai tiêu đề mục khác cỡ như ảnh tiếng Việt 2026-12-13); tiêu đề This device thấp hơn Recent Devices 11px như trước 2026-12-13; công tắc có track cỡ `MiniToggleSwitch` cũ 29x16; thumb công tắc bị đẩy lên sát viền trên (lệch lề); ô hộp kiểm vẽ ở cỡ `ImGuiCheckBox` cũ 21px; hộp kiểm ghi nhớ của hộp mở khoá phiên mất `width: form.width` (nhãn bị cắt, PR 35); mọi `PostcardButton` lấy focus khi bấm, hoặc chỉ nút thư mục lưu tệp mất `focus-on-click: false` (Escape không còn đóng Settings sau cú bấm, PR 35). Từ v1.7.10, `py/localization` còn đòi mọi chuỗi có chữ Hán trong mã C++ desktop (kể cả chuỗi gán vào biến như `join_error_`) phải có trong catalog. |
| 5 | Kết nối treo ở "Receiving screen" / "P2P Connecting" | `cpp/join_tracking_test` (đường ID dùng Join có theo dõi của MiniRTC từ upstream v1.7.10: `MiniRtcStartTrackedJoin` có hạn chót hữu hạn, khung hình GUI gọi `PollPendingIdJoins`, mỗi kiểu hết hạn thành lỗi và đóng phiên, đóng phiên thì huỷ Join), `cpp/frame_wait_hint_test`, `cpp/udp_impairment_test` (proxy UDP suy giảm mạng có seed trong `apps/desktop/tests/udp_impairment_model.h` và `udp_impairment_proxy.h`: trễ, jitter, mất gói ngẫu nhiên, mất gói theo chùm kiểu Gilbert-Elliott, giới hạn băng thông có hàng đợi drop-tail, đứt liên kết; cùng seed cho đúng cùng dãy quyết định trên mọi nền tảng, kiểm bằng một dãy vàng; chạy socket UDP thật qua proxy và đòi số gói nhận được khớp đúng dự đoán của mô hình; là nền cho các test hai peer MiniRTC dưới mạng xấu; proxy chỉ nhận gói từ đúng địa chỉ A và B đã khai báo, và đếm riêng gói đã thật sự rời proxy), `cpp/bench_metrics_test` (số đo giao khung của bench hai peer trong `apps/desktop/tests/bench_metrics.h`, dựng nhật ký gửi/giải mã bằng tay; keyframe làm mới khi đứng yên chỉ rơi vào đúng khung đứng yên, kiểm trên một vòng 1 ms mô phỏng với 200 bộ tham số sinh theo seed). | Đột biến: quay lại `MiniRtcJoinConnection` không hạn chót, hạn chót 0, bỏ lời gọi `PollPendingIdJoins`, hết hạn chờ trả lời mà không đóng phiên, đóng phiên mà không huỷ Join; mô hình không bao giờ vào trạng thái mất gói theo chùm, giới hạn băng thông không bao giờ đầy hàng đợi, đảo thứ tự khi được yêu cầu giữ thứ tự, vẫn chuyển gói khi đứt liên kết, bỏ lượt rút số ngẫu nhiên cho gói mất (dãy theo seed bị lệch); proxy chuyển gói trước hạn trễ, proxy chuyển mọi gói mà không hỏi mô hình, proxy học địa chỉ A từ bất kỳ ai gửi tới cổng front (máy lạ trong LAN kéo được gói của phiên), bộ đếm chuyển tiếp trả số gói mô hình nhận vào thay vì số gói đã rời proxy; bench bỏ sót khoảng đứng hình sau khung giải mã cuối, đếm mất phiên bản tới khung giải mã cuối thay vì tới lúc dừng, chỉ đo hồi phục cho phiên bản gửi lần đầu sau sự cố (màn hình đứng yên không có số đo), tính hồi phục cho khung giải mã trước khi host gửi lại, xin keyframe làm mới giữa hai nhịp capture constant (khung cuộn kế tiếp dùng mất keyframe). |
| 6 | Tag `v<M.m.p>-<n>-<YYYYMMDD>` đọc sai | `version-format` (sinh tag ngẫu nhiên, chạy thật `lib.sh`, `make_release_feed.py`, `make_fork_update_manifest.py`, khối `CFBundleVersion` của `pkg_arm64.sh` và `build_macos.sh`), `version-order-cpp` (biên dịch `IsNewerVersion` thật trong `libs/wire`). | `pkg_arm64.sh` và `build_macos.sh` ở `5b9fa5ea^`; `TAG_PATTERN` nhận nhiều số build; bỏ giới hạn BUILD tối đa 999; `IsNewerVersion` coi cùng build là mới hơn hoặc bỏ qua số build. |
| 7 | Bộ cài Windows không mặc định English, còn tiếng Trung hoặc chữ chưa dịch | `installer-language` (`nsis_script.nsi`: English là `MUI_LANGUAGE` đầu tiên, tiếng Trung chỉ khi ngôn ngữ giao diện chính là 0x04, lệnh hiện chữ không có chữ cứng, mọi `$(CD_*)` có trong `installer_strings.nsh` và mỗi khóa đủ mọi ngôn ngữ `MUI_LANGUAGE`; script `.cmd` và `.bat` bộ cài chép vào máy, như `Repair-CrossDesk-Service.cmd.in`, không có chữ CJK và script sửa dịch vụ có thông báo tiếng Việt; trên Windows, `build.ps1` chép mẫu script này vào thư mục gate), `app-default-language` (giá trị mặc định trong `config_center`, `runtime_state.h`, `main_window.slint`, `main.cpp`). | `nsis_script.nsi` ở `5748b8a3^` và ở `a427a022` (upstream v1.7.9-1); `nsis_script.nsi` và `Repair-CrossDesk-Service.cmd.in` ở `78ce34a8` (upstream v1.7.10, phím tắt và thông báo sửa dịch vụ bằng tiếng Trung); script sửa dịch vụ chỉ có tiếng Anh; ánh xạ mọi ngôn ngữ khác 0 sang tiếng Trung; `MessageBox` chữ cứng thay cho `$(CD_RequiresWindows10)`; khóa chưa định nghĩa; khóa thiếu bản tiếng Việt; năm tệp ở `ae643a35^`. |
| 8 | Đường dẫn máy build lọt vào binary | `build-path-wiring` (`build_macos.sh`, `build_windows.sh`, `build_linux.sh` bật remap và quét artefact; biên dịch thử với cờ trong `build_paths.lua` rồi quét file object), `build-path-artefacts` (quét artefact thật như `strings`, ASCII và UTF-16, chỉ khi có `--artefacts`). | `build_macos.sh` ở `91756bd4^`; đổi cờ thành `-fmacro-prefix-map`; artefact mẫu có `/Users/<tên>/` và `C:\Users\<tên>\`; artefact mẫu chỉ có `/home/<tên>/` của một tài khoản Linux khác. |
| 9 | `ssh` không có `-n` nuốt stdin | `ssh-stdin` (mọi lệnh `ssh` trong script shell phải có `-n`, chuyển hướng stdin, hoặc ghi chú `# ssh-stdin: intentional`), `shellcheck` (so với `scripts/verify/shellcheck_baseline.json`). | `build_windows.sh` và `build_linux.sh` ở `3ca15698`; gỡ `-n`; bỏ ngoặc kép quanh mảng tuỳ chọn ssh. |
| 10 | Build release trượt vì `PostcardStyle` thiếu thuộc tính mà upstream thêm vào `WorkbenchStyle`. Mới xảy ra một lần (sync v1.7.9-1, `muted-text`), nhưng có thể lặp lại ở mỗi lần sync và chỉ lộ ra khi biên dịch Slint trong bản build release. | `slint-style-members` (mọi `Global.thành-viên` trong `apps/desktop/src/gui/ui` phải có trong global mà tên đó trỏ tới, tính cả tên nhập kèm `as`; từ khi mọi tệp đọc thẳng token, global được kiểm chủ yếu là `Palette` trong `design_tokens.slint`). | `main_window.slint` đọc tên upstream `muted-text` từ `Palette` (tên fork là `text-muted`); gỡ `accent` khỏi `Palette`. |
| 11 | Build Linux trong release trượt vì `build_in_rootfs.sh` (bản sao tay các bước CI chạy trong rootfs của image ghim) không theo kịp CI upstream: v1.7.8 thiếu `libfribidi-dev`, v1.7.9-1 thiếu `libsystemd-dev`, `libwayland-dev`, `libxkbcommon-dev`, `libatspi2.0-dev` và `verify-build-image.sh` đòi Rust 1.95.0 trong khi image ghim có Rust 1.92.0. | `linux-ci-mirror` (mọi module `pkg-config` và gói `apt-get install` trong bước "Ensure Linux desktop build dependencies" của `.github/workflows/build.yml` phải có trong `build_in_rootfs.sh`; mọi cờ `xmake f` của job Linux phải có cùng giá trị; Rust mà `verify-build-image.sh` đòi, tính với biến `remote_build.sh` truyền vào, phải khớp đuôi `-rust` của `LINUX_BUILD_IMAGE_TAG` trong `lib.sh`). | `build_in_rootfs.sh` ở `df3471ba` và ở `d2e8f3a9~1`; bỏ `--setenv CROSSDESK_BUILD_IMAGE_TAG` khỏi `remote_build.sh`. |
| 12 | Trình gỡ cài đặt macOS báo đã gỡ xong, quên biên nhận gói và tự xoá dù macOS không cho xoá một phần (lần đầu: ứng dụng bị quyền App Management chặn, sửa ở `28444089`; lần hai: driver micrô ảo ở sync v1.7.9-1), nên người dùng không chạy lại được. | `macos-uninstall-failure` (chạy `uninstall.sh` thật trong thư mục tạm với stub cho `launchctl`, `pkgutil`, `dscl`, `sudo`, `ps` và một `rm` từ chối đúng một đường dẫn: khi ứng dụng hoặc driver micrô không xoá được, script phải thoát khác 0, giữ lại chính nó và biên nhận gói tương ứng; chạy lại phải gỡ nốt). SKIP trên Windows. | `uninstall.sh` ở `2c8f6935`; bỏ `return 1` sau thông báo App Management. |

## Smoke cập nhật macOS khi build release

`scripts/release/build_macos.sh` chạy `scripts/release/macos_update_smoke.py` ngay sau khi gói được ký, trên máy Mac
build release. Smoke biên dịch driver từ `macos_bundle_install_test.cpp` và `bundle_install.cpp` của chính commit
release, tải gói của bản phát hành trước (mặc định là release mới nhất có gói `crossdesk-macos-arm64-<tag>.pkg`,
bỏ bản nháp và pre-release, nên một bản chỉ phát hành cho Windows không chặn bản Mac kế tiếp; `gh release download`,
giữ trong `~/build/crossdesk/previous-releases`),
bung bản đó vào thư mục tạm rồi cập nhật nó lên gói vừa build bằng đường không cần quyền: SHA-256 theo feed,
`codesign --verify --strict`, Team ID đọc từ chữ ký của bản trước, đổi chỗ, chạy thử `--update-launch-check`, diễn
tập quay lui rồi cập nhật lại. Hai bản liền nhau có thể trùng `CFBundleShortVersionString`, nên driver so cả
`CFBundleVersion` lẫn SHA-256 của tệp thực thi để biết bản nào đang nằm trong chỗ.

Smoke trượt khi: driver hay `crossdesk_updater` trong gói mới import `AuthorizationCreate`,
`AuthorizationCopyRights`, `AuthorizationExecuteWithPrivileges` hay `SMJobBless` (driver còn không được nối XPC
tới helper root), hoặc `crossdesk_updater` còn chuỗi `osascript`; driver không in `SMOKE OK`; `log stream --info`
thấy sự kiện authd hay SecurityAgent quy được về driver, thư mục tạm của nó hay công cụ mà đường cập nhật gọi;
luồng log không nhận đủ marker đầu và cuối do `logger` gửi; luồng log không thấy chương trình dò của smoke (xin
quyền `system.privilege.admin` mà không cho phép tương tác, nên không hiện hộp thoại nào) tức là một lần hỏi mật
khẩu thật cũng có thể lọt; hoặc `/Applications/CrossDesk.app` bị đổi. Smoke không chạy bản CrossDesk đã cài và
không hiện cửa sổ nào.

Kết quả ghi vào `dist/<phiên bản>/gate/macos-update-smoke.json` và `.log`. Trượt thì `build_macos.sh` dừng bản
publish, còn dry-run chỉ cảnh báo; gói chưa ký thì báo cáo ghi `skipped`. `check_conformance.py` đọc báo cáo này:
thiếu báo cáo, bị bỏ qua, khác phiên bản, có sự kiện cấp quyền, không chứng minh được rằng nó thấy lời hỏi mật
khẩu hay `/Applications` bị đổi đều làm gate trượt (dry-run in cảnh báo, publish dừng). Test của smoke và của
phần đọc báo cáo nằm trong `py/scripts/release`. Chạy tay:

```bash
python3 scripts/release/macos_update_smoke.py --package dist/<tag>/crossdesk-macos-arm64-<tag>.pkg \
  --version <tag> --source . [--previous-tag <tag cũ> | --previous-pkg <gói> | --previous-app <CrossDesk.app>]
```

Ngoài các cổng trên, `run_checks.py` chạy mọi bộ test Python có sẵn (`scripts/release`, `.github/scripts`, `localization`, `scripts`, `scripts/verify`).

`prove_regressions.py` chép cây mã vào thư mục tạm, chạy từng kiểm tra trên bản sạch (phải PASS), rồi áp mã cũ hoặc đột biến và đòi kiểm tra đó FAIL. Mã cũ lấy bằng `git show <commit sửa lỗi>^:<tệp>`. Đột biến phải khớp đúng một chỗ, nên khi mã đổi thì kịch bản báo lỗi thay vì lặng lẽ thành no-op. Test C++ chạy với thư mục làm việc là cây đang kiểm, vì vài test đọc mã nguồn bằng cách đi ngược từ thư mục làm việc lên gốc repo. Với test C++, mã cũ thường không còn biên dịch được với test hiện tại vì API đã đổi, mà lỗi biên dịch không chứng minh được hành vi, nên các kịch bản C++ dùng đột biến hành vi.

## Bench MiniRTC hai peer

`apps/desktop/tests/minirtc_impairment_bench.cpp` (target xmake `minirtc_impairment_bench`, không build mặc định) mở hai peer MiniRTC thật trong một tiến trình bằng phiên direct như đường LAN của app (tín hiệu bọc lại giống `lan_session_manager.cpp`), rồi đặt proxy UDP có seed vào giữa bằng cách đổi cổng trong candidate ICE (`ice_candidate_rewrite.h`). Peer host gửi một trang "chữ" 1920x1080 sinh theo seed (`bench_screen_scene.h`, nét 1 px tối trên nền trắng, dải mã vạch ở trên ghi số phiên bản nội dung); peer viewer giải mã, đọc phiên bản và tính PSNR với ảnh gốc. Bench in các dòng `BENCH` (không có IP hay cổng): thời gian nối, tới khung hình đầu, tới chữ nét (PSNR từ 38 dB trở lên), bitrate video đi qua proxy mỗi giây, độ trễ p95, số phiên bản nội dung mất, khoảng đứng hình dài nhất, thời gian hồi hình sau khi đứt mạng và chuỗi trạng thái kết nối của viewer. Số đo tính tới lúc vòng chạy dừng (khung giải mã sau mốc đó bị bỏ): phiên bản gửi trước mốc ít nhất 1 s mà chưa tới là mất, và khoảng từ khung giải mã cuối tới mốc cũng là một lần đứng hình. Thời gian hồi hình là tới khung giải mã đầu tiên sau khi mạng nối lại mà nội dung của nó đã được host gửi lại sau lúc nối lại, nên màn hình đứng yên cũng có số đo. Bitrate lấy từ bộ đếm gói đã rời proxy, không phải số gói proxy nhận vào hàng đợi. Các hạn gửi lại của `--capture on-change` (khung lặp sau 67 ms, nhịp settling, 1 khung/s) và keyframe của `--static-refresh-ms` khi capture theo thay đổi được kiểm mỗi 1 ms, không chờ nhịp capture kế tiếp. Với capture constant, keyframe đó chỉ được xin ở nhịp capture đưa lại đúng khung đứng yên: MiniRTC giữ yêu cầu tới khung kế tiếp, nên xin giữa hai nhịp thì khung cuộn kế tiếp dùng mất keyframe.

```sh
python3 scripts/verify/minirtc_bench.py --hardware   # build bằng xmake rồi chạy ma trận; Mac dùng VideoToolbox như app
python3 scripts/verify/minirtc_bench.py --repeat 3   # trung vị 3 lần, bộ mã hoá phần mềm (OpenH264)
build/<os>/<arch>/release/minirtc_impairment_bench --profile wan --scene scroll-stop --timeline
build/<os>/<arch>/release/minirtc_impairment_bench --profile wan --scene scroll-stop --capture on-change \
    --settle-fps 10 --settle-ms 2000 --hardware --timeline
```

`--capture constant` (mặc định) gửi đủ 30 khung/s; `--capture on-change` gửi như capturer của app: khung mới khi nội dung đổi, một khung lặp sau 67 ms, rồi 1 khung/s. `--settle-fps N --settle-ms MS` gửi lại khung cuối N khung/s trong MS ms sau lần đổi cuối; `--static-refresh-ms MS` xin một keyframe khi nội dung đứng yên MS ms. Dòng `TIMELINE` theo từng giây có số khung giải mã, phiên bản nội dung và PSNR của khung cuối trong giây đó. Ma trận có thêm `wan-scroll-idle` (capture như app) và `wan-scroll-settle` (capture như app cộng nhịp gửi lại 10 khung/s trong 2 s).

Hồ sơ mạng (chiều video; chiều ngược lại cùng trễ và mất gói, không giới hạn băng thông): `lan` 0.5 ms, `wan` 20 ms jitter 5 ms mất 0.2%, `lossy` như wan nhưng mất 2% cộng chùm, `capped` 6 Mbps hàng đợi 60 KB, `congested` 3 Mbps hàng đợi 150 KB. Script đòi: mọi kịch bản nối trong 5 s và có khung hình đầu trong 8 s, hình hồi trong 3 s sau khi đứt 3 s, và start 12 Mbps cho chữ nét sớm hơn start mặc định trên LAN. `scripts/verify/test_minirtc_bench.py` (chạy trong `py/scripts/verify`) kiểm phần đọc số đo và các điều kiện đó. Script lấy binary đúng theo cấu hình xmake đang dùng (`xmake show -t minirtc_impairment_bench`, nên build debug thì chạy bản debug), `--binary` ghi đè, và `--only` chỉ nhận tên kịch bản có trong ma trận.

Số đo trên Mac Studio (2026-12-14, ms, một lần chạy trừ khi ghi khác). Cột "Đứng hình dài nhất" tính cả đoạn từ khung giải mã cuối tới lúc dừng đo, nên một phiên ngừng giải mã giữa chừng hiện đúng độ dài đứng hình thay vì khoảng cách bình thường giữa các khung trước đó:

| Kịch bản | Mã hoá | Khung đầu | Chữ nét | Đứng hình dài nhất |
| --- | --- | --- | --- | --- |
| lan, start mặc định 2.5 Mbps | VideoToolbox | 627 | 1547 | 180 |
| lan, start 12 Mbps | VideoToolbox | 427 | 428 | 48 |
| capped 6 Mbps, start mặc định | VideoToolbox | 723 | 1536 | 155 |
| capped 6 Mbps, start 12 Mbps | VideoToolbox | 2168 | 2480 | 214 |
| congested 3 Mbps, start mặc định | VideoToolbox | 2017 | 5237 | 450 |
| wan, cuộn 3 s rồi dừng (chữ nét tính từ lúc dừng) | VideoToolbox | 695 | 427 | 234 |
| wan, cuộn rồi dừng, capture theo thay đổi như app (khung lặp sau 67 ms rồi 1 khung/s), trung vị 3 lần | VideoToolbox | 707 | không đạt trong 7 s (35.4 dB) | 1050 |
| như trên, sau khi dừng gửi lại khung cuối 10 khung/s trong 2 s, 5 lần | VideoToolbox | 691 đến 724 | 431, 456, 1033; 2 lần không đạt | 1040 |
| lan, start mặc định 2.5 Mbps | OpenH264 | 2865 | 5257 | 531 |
| lan, start 12 Mbps | OpenH264 | 1198 | 1516 | 119 |
| capped 6 Mbps, start mặc định | OpenH264 | 2864 | 5264 | 532 |
| capped 6 Mbps, start 12 Mbps | OpenH264 | 1876 | không đạt (37.4 dB) | 998 |
| congested 3 Mbps, start mặc định | OpenH264 | 3568 | 6053 | 550 |
| wan, cuộn 3 s rồi dừng, trung vị 3 lần | OpenH264 | 3403 | 5053 | 1378 |
| wan, cuộn rồi dừng, capture theo thay đổi như app, trung vị 3 lần | OpenH264 | 3400 | không đạt (hầu như không giải mã được khung nào sau khi dừng) | 6573 |

Điều bench cho thấy:

- Start cao chỉ có lợi khi đường thật sự rộng. Trên LAN, 12 Mbps cho chữ nét sớm gấp 3 (VideoToolbox) đến gấp 3.5 (OpenH264). Trên đường hẹp 6 Mbps với hàng đợi nông, cùng start 12 Mbps làm chữ nét muộn hơn và mất gói nhiều hơn; với OpenH264 phiên còn đứng hình gần 10 s vì keyframe đầu của trang chữ rất lớn (khoảng 390 KB), ước lượng băng thông tụt sau khi mất gói và bộ mã hoá bỏ khung cho tới khi trả xong phần bit vượt. Vì vậy start cao chỉ nên dùng khi biết chắc hai máy cùng mạng LAN, không nâng start direct chung.
- Khi mất hẳn mạng, viewer không nhận trạng thái `Disconnected` nào; nếu mất lâu hơn khoảng 27 s, trạng thái nhảy thẳng sang `Failed` (bench đứt 60 s: `Failed` ở giây 30, đứt từ giây 3). Đứt 3 s, 8 s hay 20 s thì không có sự kiện nào và hình tự hồi sau khoảng 0.5 đến 0.8 s khi mạng về. Viewer xin keyframe khi đứng hình (`--stall-keyframe-ms 1000`) chỉ rút ngắn thời gian hồi khoảng 0.2 s.
- MiniRTC báo `video_outbound_stats.bitrate` của host bằng 0 trong phiên direct, nên bench đo bitrate bằng byte đi qua proxy.
- Chữ mờ sau khi cuộn đến từ cách capture của app, không phải từ mạng. Capturer của app chỉ giao khung khi màn hình đổi, thêm một khung lặp sau 67 ms rồi 1 khung/s. Bộ mã hoá cần nhiều khung liên tiếp của cùng một ảnh tĩnh để nâng chất lượng, nên với 1 khung/s chữ vẫn mờ (35 dB) sau 7 s; khi capture đều 30 khung/s thì chữ nét sau khoảng 0.5 s (VideoToolbox). Gửi lại khung cuối 10 khung/s trong 2 s sau khi màn hình đứng yên (`--settle-fps 10 --settle-ms 2000`) cho chữ nét sau 0.4 đến 1 s, giá chỉ là 20 khung thêm cho mỗi lần dừng. Ép một keyframe sau khi dừng (`--static-refresh-ms`) giúp OpenH264 khoảng 1 s khi capture đều, không giúp VideoToolbox, và khi đã có nhịp gửi lại thì làm ảnh cuối kém đi (41 đến 43 dB thay vì 47 đến 49 dB) vì keyframe thay một ảnh đã tinh chỉnh bằng một ảnh thô hơn.
- Có lúc (2 trong 11 lần chạy nhịp gửi lại với VideoToolbox) viewer gần như ngừng giải mã ngay trong lúc cuộn (2 đến 3 khung/s dù bitrate vẫn khoảng 2 Mbps) và không hồi lại trong 7 s sau khi dừng. Cùng seed chạy lại thì hết, nên lỗi phụ thuộc thời điểm chứ không theo dãy mất gói; cần tìm tiếp ở đường xin keyframe của MiniRTC.
- Với OpenH264 và capture theo thay đổi, sau khi dừng cuộn gần như không còn khung nào tới viewer (khoảng 1 kbps, hình đứng khoảng 6.6 s tới hết lượt đo): bộ mã hoá bỏ khung khi nhịp vào tụt từ 30 xuống 1 khung/s. Nhịp gửi lại 10 khung/s cũng không cứu được. App trên Mac dùng VideoToolbox; máy dùng OpenH264 cần kiểm riêng.

## Chưa phủ

| Phần | Lý do |
| --- | --- |
| Chụp màn hình cửa sổ Windows sau khi mở khoá | Cần chạy CrossDesk, khoá và mở khoá phiên, giành foreground. Thay bằng `session-return-wiring` và `cpp/session_return_policy_test`. |
| `connection_status_protocol_test` | Test đọc mã nguồn submodule MiniRTC, mà cây mã gửi sang máy xa và cây tạm của `prove_regressions.py` không chứa submodule. Trước đây binary treo khi không tìm thấy submodule; giờ nó báo lỗi ngay. Chạy tay trên Mac: build target `connection_status_protocol_test` rồi chạy từ gốc repo. |
| Bench MiniRTC hai peer (`minirtc_impairment_bench`) | Cần thư viện MiniRTC build bằng xmake với cả cây package, một địa chỉ IPv4 LAN không phải loopback và khoảng 80 s cho ma trận; `verify_local.sh` chỉ biên dịch test header-only bằng trình biên dịch của máy. Chạy tay bằng `scripts/verify/minirtc_bench.py` (mục "Bench MiniRTC hai peer"); proxy và mô hình của nó vẫn được kiểm trong `cpp/udp_impairment_test`. |
| `macos_update_helper_test`, cài gói macOS thật | Cần xmake, OpenSSL, `xar`, quyền root và có thể hiện hộp thoại mật khẩu. |
| Cập nhật trong ứng dụng thật trên macOS (GUI tải gói, trình điều phối, khởi động lại, `FinishWithoutPrivileges`) | Smoke khi build release chỉ chạy bước đổi chỗ và quay lui trên bản cài thử trong thư mục tạm; chạy cả luồng cần cài vào `/Applications` và khởi động CrossDesk đã cài, việc không được làm trên Mac build. Kiểm tay trong VM macOS cách ly theo mục Kiểm thử của `docs/UPDATER.md`. |
| Lần cập nhật **từ** bản v1.7.10-2 trở về trước | Do trình nâng cấp của bản cũ chạy, vẫn có thể hỏi mật khẩu khi helper bị tắt hay bị gỡ; bản mới không sửa được hành vi của bản cũ. Release notes nói rõ điều này. |
| Test bố cục Slint trên Windows và WSL | Xem bảng SKIP được phép: chỉ Mac chạy `slint-layout`. |
| Toạ độ và kích thước viết cứng (`x`, `y`, `width`, `height`, `min-width`...), `font-weight`, `stroke-width`, `letter-spacing`, `opacity` trong tệp `.slint` | `slint-tokens` chỉ chặn màu, bán kính, độ dày viền, cỡ chữ và khoảng cách. Hình học riêng của từng màn hình (ví dụ chiều rộng một cột) không có token chung có nghĩa, nên do `slint-layout` kiểm bằng ảnh render thay vì kiểm tĩnh. |
| Ảnh chụp ứng dụng thật trước và sau khi đổi giao diện | Cần build release và màn hình ảo (Xvfb trên WSL như PR 32); `slint-layout` chỉ render bằng renderer phần mềm trong tiến trình test. Chụp tay theo `docs/UI_CONSISTENCY.md`, che ID thiết bị, đính kèm vào PR. |
| Trạng thái hover, pressed và focus của từng thành phần dùng chung, tooltip | `slint-layout` kiểm hình dạng ở trạng thái nghỉ của điều khiển phân đoạn, công tắc và hộp kiểm, trạng thái khoá của công tắc, và hành vi bấm của điều khiển phân đoạn; màu hover, pressed và viền focus lấy từ token nên `slint-tokens` giữ chúng đồng bộ, nhưng không có test render nào rê chuột qua từng nút hay chờ tooltip hiện. Escape sau cú bấm chỉ được kiểm trên các hàng của Settings; các lớp phủ khác của cửa sổ chính (Feedback, About, Messages, thiết bị tin cậy) và hộp thoại của cửa sổ phiên dựa vào quy ước `focus-on-click: false` trên nút thay cho nút cũ không nhận focus, được soát tay trong PR 35. |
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
