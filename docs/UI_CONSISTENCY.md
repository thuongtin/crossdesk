# Đồng bộ giao diện Postcard

Tài liệu này ghi lại đợt rà soát giao diện desktop Slint (2026-12-13), sau khi chủ dự án gửi ảnh công tắc Outgoing/Incoming lệch kiểu: khung ngoài vuông viền xám dày, viên chọn bên trong là viên thuốc cam bo tròn, lề trong không đều, nhãn chưa chọn nằm trên một màu be khác nền trang, và công tắc thấp hơn, lệch dọc so với tiêu đề Recent Devices bên cạnh.

[Danh mục tài liệu](README.md) · [Kiểm tra cục bộ](VERIFY.md) · [Kiến trúc GUI](gui-architecture.md)

Việc sửa chia hai đợt: PR A thêm token, thành phần dùng chung, gate `slint-tokens` và sửa các điều khiển phân đoạn; PR B chuyển các màn hình còn lại sang token và thành phần dùng chung, rồi xoá các bản sao cũ.

## Nguyên tắc

- Một bảng màu duy nhất: Postcard (nền giấy `#faf6ec`, ô nhập `#f5efe2`, viền `#8f9088`, chữ `#191a17`, nhấn cam `#bd4118`). Không còn bộ màu xanh Workbench trong cửa sổ chính, Settings và hộp thoại.
- Góc vuông cho điều khiển và bề mặt (`Radius.control`, `Radius.surface` bằng 0). Khi một phần tử nằm lồng trong phần tử khác, bán kính trong lấy từ `Radius.inner(ngoài, lề)`, nên track và viên chọn luôn đồng tâm nếu sau này đổi sang bo góc.
- Viền 1px (`Border.thin`), vòng focus 2px (`Border.focus`) màu nhấn.
- Ba chiều cao điều khiển: 28px (`ControlSize.compact`), 36px (`ControlSize.regular`), 40px (`ControlSize.large`). Nút, ô nhập, ô chọn và điều khiển phân đoạn trong cùng một hàng dùng cùng một mức.
- Thang khoảng cách 2, 4, 8, 12, 16, 20, 24, 32 (`Space.xxs` tới `Space.xxxl`).
- Thang chữ 10, 11, 12, 13, 14, 16, 18, 24, 62 (`Type.caption` tới `Type.display`), độ đậm 400, 500, 600, 700.

Mọi giá trị trên nằm trong `apps/desktop/src/gui/ui/design_tokens.slint`. `PostcardStyle` trong `postcard_controls.slint` chỉ còn là tên gọi cũ trỏ vào token, để mã đang đọc `PostcardStyle.accent` (hoặc `WorkbenchStyle.accent` qua `as`) vẫn chạy.

## Thành phần dùng chung

| Mẫu | Thành phần | Trạng thái | Bản sao ad hoc sẽ xoá hoặc thay |
| --- | --- | --- | --- |
| Điều khiển phân đoạn | `PostcardSegmented` (`postcard_controls.slint`) | PR A: thanh công cụ ID/IP, Outgoing/Incoming, tab Settings | `ModeSwitch` (đã xoá), hai viên thuốc tự vẽ của lịch sử và tab Settings (đã thay); `DisplayTabs` của cửa sổ phiên (PR B) |
| Tiêu đề mục | `PostcardSectionTitle` | PR A: Recent Devices, This device | `SectionTitle` trong `common.slint`, các `Text` tiêu đề tự đặt cỡ trong hộp thoại (PR B) |
| Nút chính, phụ, ghost | `PostcardButton` (đã chuyển sang token) | PR A: nút thanh công cụ; PR B: còn lại | `PrimaryButton`, `SecondaryButton`, `CompactButton`, `SettingsButton`, `WorkbenchButton` xanh, `BrowserButton`, `SessionButton`, `GalleryButton`, `CopyButton`, `RecentActionSegment` |
| Ô nhập chữ và mật khẩu | `PostcardInput` (PR B) | PR B | `RoundedLineEdit`, `PasswordInput`, ô nhập của Settings tự host, ô nhập Trusted devices |
| Hộp kiểm và công tắc | `PostcardCheckbox`, `PostcardSwitch` (PR B) | PR B | `ImGuiCheckBox`, `BrowserCheckBox`, `ToggleSwitch` xanh bo tròn, `MiniToggleSwitch`, công tắc View only |
| Thẻ và panel | `PostcardCard` (đã chuyển sang token) | PR B mở rộng | `WorkbenchCard`, `SettingsGroup` bo 8px, `AboutNavigationGroup`, `StreamControlSurface` |
| Vỏ hộp thoại | `PostcardDialog` (PR B) | PR B | `DialogSurface` trắng bo 12px, `SettingsDialog`, `ServicePromptDialog`, vỏ tự vẽ của `TrustedDevicesDialog`, `DeviceGroupDialog`, `TemporaryPasswordDialog`, `GalleryNetworkDialog`, `ConnectionPromptDialog` |
| Hàng danh sách | `PostcardListRow` (PR B) | PR B | `SettingsRow`, `AboutNavigationRow`, `DeviceRow`, `NetworkRow`, `DetailPopupRow`, `StreamSettingRow` |

Global kiểu cũ sẽ gỡ ở PR B khi không còn ai đọc: `WorkbenchStyle`, `ControlStyle`, `ButtonStyle`, `UiSurface`, `UiRadius` (6, 8, 12px), `ImGuiFontStyle`, `FloatingBarStyle`, `DeviceCardStyle`, `LinuxTitlebarStyle`.

## Số liệu trước khi sửa

Đếm bằng `scripts/verify/slint_tokens_gate.py` trên `origin/mcp` (`ddd81e1c`), các tệp `.slint` trong `apps/desktop/src/gui/ui`:

| Loại | Số giá trị khác nhau | Ví dụ |
| --- | --- | --- |
| Màu viết cứng | 262 | `#24272d`, `#30343b`, `#667085`, `#d92d20`, `#2463c7`, `#3564e3`, `#4574f0`, `#254cc0` (bốn màu xanh khác nhau cho cùng vai trò "nút chính") |
| Bán kính góc | 14 | 1, 1.5, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 16px, cộng `UiRadius` 6, 8, 12px |
| Độ dày viền | 3 | 1, 1.5, 2px |
| Cỡ chữ | 21 | 1 (chặn chia cho 0), 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19.25, 20, 21, 22, 23, 24, 25, 62px |
| Khoảng cách và lề | 21 | 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 12, 14, 16, 18, 20, 22, 24, 28, 32, 34, 44px |

Tổng cộng 1243 chỗ viết cứng trong 30 tệp (tính cả tên màu CSS viết trần như `white`, `black`). Sau PR A còn 1201 chỗ trong 29 tệp; `scripts/verify/slint_tokens_allowlist.txt` ghi số còn lại dưới dạng `pending` theo từng tệp và từng loại, và gate chỉ cho số đó đi xuống.

## Danh sách lệch

Ảnh render "trước" lấy từ `slint_main_window_layout_test` và `slint_settings_layout_test` trên `origin/mcp`; ảnh chụp ứng dụng thật trước và sau (100%, 125%, 150%, màn hình nhỏ, EN và VI) nằm trong gist gắn ở mô tả PR. Ứng dụng chỉ có giao diện sáng.

### Cửa sổ chính

| # | Chỗ | Lệch | Sửa |
| --- | --- | --- | --- |
| M1 | Recent Devices, Outgoing/Incoming | Khung ngoài vuông viền xám, viên chọn cam bo 6px: hai họ bán kính, hai độ dày viền | PR A: `PostcardSegmented`, track và viên chọn cùng họ bán kính (`Radius.inner`) |
| M2 | Recent Devices, Outgoing/Incoming | Viên chọn không phủ track đều (lề trên, dưới, ngoài khác nhau) | PR A: lề 3px mọi phía (`Border.thin` + `Space.xxs`), `slint_segmented_probe.h` đo trên ảnh |
| M3 | Recent Devices, Outgoing/Incoming | Nhãn chưa chọn nằm trên màu be `#f5efe2`, khác nền trang `#faf6ec` | PR A: track dùng `Palette.canvas` |
| M4 | Recent Devices | Công tắc cao 28px trong khi tiêu đề 24px đậm và ô All devices cao 36px, không căn giữa dọc | PR A: tiêu đề `PostcardSectionTitle` cao 36px, công tắc và ô lọc cao 36px, căn giữa dọc với tiêu đề |
| M5 | Thanh công cụ, ID mode / IP mode | Khung vuông viền dày bao hai nửa, nửa chọn phủ kín tới viền, không có lề trong | PR A: cùng `PostcardSegmented` với M1, cao 40px như DeskHub và More |
| M6 | Thanh công cụ, More | Nền trắng trong khi DeskHub và trang là nền giấy | PR A: nền `Palette.canvas` |
| M7 | This device | Tiêu đề tự đặt cỡ, không cùng thành phần với Recent Devices | PR A: `PostcardSectionTitle` |
| M16 | Recent Devices, This device (tiếng Việt) | Thấy trên ảnh app thật sau bước đầu của PR A: công tắc rộng ra theo nhãn 13px nên "Kết nối gần đây" co còn chừng 16px trong khi "Màn hình máy này" vẫn 24px, hai tiêu đề mục cùng màn hình khác cỡ | PR A: `PostcardSectionTitle.shared-size`, màn hình truyền min `fitted-size` của hai tiêu đề; công tắc Outgoing/Incoming dùng `segment-padding: Space.sm` |
| M17 | Recent Devices, This device | Hai tiêu đề mục cùng hàng nhưng This device thấp hơn 11px (hàng tiêu đề của thẻ máy này bắt đầu ở y 11px, của Recent Devices ở y 0) | PR A: hàng tiêu đề của thẻ máy này ở y 0, phụ đề ngay dưới hàng 36px; hai tiêu đề nằm trên cùng một đường giữa |
| M8 | View only | Công tắc bo tròn xám kiểu Workbench giữa giao diện góc vuông | PR B: `PostcardSwitch` |
| M9 | Thanh trạng thái | Nền `white`, viền trên `WorkbenchStyle.separator` khác đường kẻ của trang; nhãn New version là viên thuốc xanh bo tròn | PR B: nền giấy, viền `Palette.border`, nhãn dùng màu nhấn |
| M10 | Thẻ Recent Devices | Nhãn Online/Offline và nút "..." nền trắng; nút phát nền `#eee5d7`, nút mũi tên nền nhấn: ba kiểu nút trong một thẻ | PR B: `PostcardButton` ghost và primary |
| M11 | Danh sách Recent Devices | Khung danh sách có viền riêng lồng trong khung trang, thanh cuộn ngang tự vẽ | PR B: `PostcardCard` |
| M12 | Ô Remote ID, Connect | Nhãn 13px, chữ ô nhập 16px, chữ nút 20px đậm; ô nhập cao 60px, khác mọi điều khiển khác | PR B: đưa về thang `Type` và `ControlSize` (giữ ô lớn có chủ đích, khai báo bằng token) |
| M13 | Copy, hiện/ẩn mật khẩu, đổi mật khẩu | `CopyButton` riêng, icon 14px và 16px lẫn lộn | PR B: `PostcardButton` ghost, `ControlSize.icon` |
| M14 | Banner đang bị điều khiển | Viên thuốc vàng bo tròn, viền và chữ màu riêng | PR B: `Palette.warning*`, góc vuông |
| M15 | Thông báo chưa có kết nối, trạng thái nhập sai | Màu lỗi `#b42318`, `#d92d20`, `#c53e3e` khác nhau | PR B: `Palette.danger` |

### Settings và các tab

| # | Chỗ | Lệch | Sửa |
| --- | --- | --- | --- |
| S1 | Tab General / DeskHub | Khung ngoài viền cam, nửa chọn phủ kín, không lề, cao khác các điều khiển khác | PR A: `PostcardSegmented` cao 36px, có thể dùng bàn phím và trình đọc màn hình như tab |
| S2 | Vỏ hộp thoại Settings | Nền trắng bo 12px, bóng đổ xanh xám, khác bảng màu Postcard của cửa sổ chính | PR B: `PostcardDialog` |
| S3 | Nhóm hàng (Interface, Video, ...) | Thẻ trắng bo 8px viền xanh xám | PR B: `PostcardCard`, `PostcardListRow` |
| S4 | Công tắc | Xanh `#2463c7` bo tròn | PR B: `PostcardSwitch` màu nhấn |
| S5 | Ô chọn ngôn ngữ, renderer, codec | Bo 6px viền xanh xám, chiều rộng khác nhau giữa các hàng (English 180px, Auto 150px, H.264 105px) | PR B: một chiều rộng theo cột, góc vuông |
| S6 | Save / Cancel | Save xanh bo 6px, Cancel trắng bo 6px, khác nút cam vuông của cửa sổ chính | PR B: `PostcardButton` |
| S7 | Hộp thoại tự host (lồng trong Settings) | Hộp thoại trắng bo 12px nằm trên hộp thoại trắng khác; ô nhập là `RoundedLineEdit` bọc `LineEdit` của Fluent, tự vẽ nền xanh xám nhạt thay vì `Palette.field`; Confirm xanh | PR B: `PostcardDialog`, `PostcardInput` |
| S8 | Trusted devices | Vỏ trắng bo 12px, ô "Add a trusted device" nền xanh nhạt bo 10px, hàng thiết bị bo 6px, nút Add xám, chữ Remove trust đỏ không cùng kiểu nút | PR B |
| S9 | About | Thẻ ứng dụng nền be bo 8px trong vỏ trắng; hàng điều hướng bo 6px; Confirm xanh, Check for updates trắng bo | PR B |
| S10 | Feedback, xuất log | Vỏ `SettingsDialog`, nút xanh | PR B |
| S11 | Hướng dẫn tự khởi động, quyền macOS | Vỏ `SettingsDialog`, nút xanh, khoảng cách 22px và 16px không theo thang | PR B |

### Hộp thoại và thông báo khác

| # | Chỗ | Lệch | Sửa |
| --- | --- | --- | --- |
| D1 | Cài CrossDesk Service | Vỏ trắng bo 12px, Install xanh, công tắc xám bo tròn | PR B |
| D2 | Có phiên bản mới | Vỏ trắng bo 12px nhưng nút Postcard vuông, ô ghi chú phát hành be bo 4px: hai họ trong một hộp thoại | PR B |
| D3 | Nhập mật khẩu kết nối (PR 32) | Đã theo Postcard; chuyển sang token và `PostcardDialog` để không lệch lại | PR B |
| D4 | Mật khẩu tạm thời, nhóm thiết bị | Vỏ tự vẽ, tiêu đề 16px và 17px | PR B |
| D5 | Thông báo truyền tệp, clipboard tệp | Cửa sổ riêng, bo 2px và 3px, nền tối riêng | PR B: dùng `Palette.overlay*` |
| D6 | Tooltip, popup chi tiết | `HoverTooltip` và `WorkbenchTooltip` hai kiểu khác nhau | PR B: một tooltip, `Palette.tooltip` |

### DeskHub, cửa sổ phiên, máy chủ, trình duyệt tệp

| # | Chỗ | Lệch | Sửa |
| --- | --- | --- | --- |
| G1 | DeskHub (gallery) | 44 màu riêng, bo 1.5px, 3px, 4px, 10px; nút thanh công cụ là `CompactButton` bo tròn | PR B; vẫn giữ ảnh xem trước đúng 16:9, không cắt |
| G2 | Hộp thoại mạng DeskHub | 13 màu riêng, nút xanh | PR B |
| W1 | Thanh công cụ trong phiên (cửa sổ stream) | Bộ màu tối riêng (41 màu), bo 2, 3, 5, 7, 8, 16px, viền 1px và 1.5px, cỡ chữ 19.25px | PR B: nhóm `Palette.overlay*` |
| W2 | Tab màn hình trong phiên | `DisplayTabs` tự vẽ | PR B: `PostcardSegmented` biến thể overlay hoặc ghi chú lý do giữ |
| F1 | Trình duyệt tệp | `BrowserButton`, `BrowserCheckBox` riêng, 12 mức khoảng cách | PR B |
| R1 | Cửa sổ máy chủ (đang bị điều khiển) | `SessionButton` bo 4px và 7px, 9 màu riêng | PR B |
| T1 | Thanh tiêu đề Linux | Nút tiêu đề bo 12px | PR B |

## Kiểm tra máy

- `slint-tokens` (`scripts/verify/slint_tokens_gate.py`): chặn màu, bán kính, độ dày viền, cỡ chữ và khoảng cách viết cứng ngoài `design_tokens.slint`. Trên `origin/mcp` gate FAIL vì chưa có module token; khi thêm module token và một allowlist chưa có dòng `pending`, nó liệt kê đủ 1243 chỗ.
- `slint-layout`: `slint_segmented_probe.h` đo mọi `PostcardSegmented` ở 100%, 125%, 150%, 1366x768 và 1280x800, mọi ngôn ngữ (gồm EN và VI).
- `slint-layout`: `slint_main_window_layout_test` đặt cùng một chuỗi cho Recent Devices và This device rồi so bề rộng nét chữ, để hai tiêu đề mục luôn cùng cỡ ở mọi ngôn ngữ và cấu hình màn hình (M16), và so hàng trên, hàng dưới của khối nét chữ để hai tiêu đề nằm trên cùng một đường giữa (M17).
- Những gì chưa kiểm được bằng máy: xem mục "Chưa phủ" trong [VERIFY.md](VERIFY.md).
