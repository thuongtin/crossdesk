# Đồng bộ giao diện Postcard

Tài liệu này ghi lại đợt rà soát giao diện desktop Slint (2026-12-13), sau khi chủ dự án gửi ảnh công tắc Outgoing/Incoming lệch kiểu: khung ngoài vuông viền xám dày, viên chọn bên trong là viên thuốc cam bo tròn, lề trong không đều, nhãn chưa chọn nằm trên một màu be khác nền trang, và công tắc thấp hơn, lệch dọc so với tiêu đề Recent Devices bên cạnh.

[Danh mục tài liệu](README.md) · [Kiểm tra cục bộ](VERIFY.md) · [Kiến trúc GUI](gui-architecture.md)

Việc sửa chia hai đợt: PR A (https://github.com/thuongtin/crossdesk/pull/34) thêm token, thành phần dùng chung, gate `slint-tokens` và sửa các điều khiển phân đoạn; PR B chuyển mọi màn hình còn lại sang token và thành phần dùng chung, xoá các bản sao cũ và các global kiểu cũ.

## Nguyên tắc

- Một bảng màu duy nhất: Postcard (nền giấy `#faf6ec`, ô nhập `#f5efe2`, viền `#8f9088`, chữ `#191a17`, nhấn cam `#bd4118`). Không còn bộ màu xanh Workbench trong cửa sổ chính, Settings, hộp thoại, DeskHub hay cửa sổ phiên.
- Góc vuông cho điều khiển và bề mặt (`Radius.control`, `Radius.surface` bằng 0). Khi một phần tử nằm lồng trong phần tử khác, bán kính trong lấy từ `Radius.inner(ngoài, lề)`, nên track và viên chọn luôn đồng tâm nếu sau này đổi sang bo góc.
- Viền 1px (`Border.thin`), vòng focus 2px (`Border.focus`) màu nhấn.
- Bốn chiều cao điều khiển: 24px (`ControlSize.dense`, nút trong hàng dày như thanh công cụ phiên), 28px (`ControlSize.compact`), 36px (`ControlSize.regular`), 40px (`ControlSize.large`). Nút, ô nhập, ô chọn và điều khiển phân đoạn trong cùng một hàng dùng cùng một mức. Hộp kiểm 18px (`ControlSize.check`), công tắc 36x20px (`ControlSize.switch-width`, `ControlSize.switch-height`).
- Thang khoảng cách 2, 4, 8, 12, 16, 20, 24, 32 (`Space.xxs` tới `Space.xxxl`).
- Thang chữ 10, 11, 12, 13, 14, 16, 18, 24, 62 (`Type.caption` tới `Type.display`), độ đậm 400, 500, 600, 700.

Mọi giá trị trên nằm trong `apps/desktop/src/gui/ui/design_tokens.slint`. Các global kiểu cũ (`WorkbenchStyle`, `ControlStyle`, `ButtonStyle`, `UiSurface`, `UiRadius`, `ImGuiFontStyle`, `FloatingBarStyle`, `PostcardStyle`) đã xoá; mọi tệp đọc thẳng `Palette`, `Radius`, `Border`, `Space`, `ControlSize`, `Type`.

## Thành phần dùng chung

| Mẫu | Thành phần | Dùng ở | Đã xoá hoặc thay |
| --- | --- | --- | --- |
| Điều khiển phân đoạn | `PostcardSegmented` (`postcard_controls.slint`) | Thanh công cụ ID/IP, Outgoing/Incoming, tab Settings | `ModeSwitch`, hai viên thuốc tự vẽ của lịch sử và tab Settings |
| Tiêu đề mục | `PostcardSectionTitle` (`postcard_controls.slint`) | Recent Devices, This device; tiêu đề nhóm Settings do `SettingsGroup` vẽ bằng `Type` | `SectionTitle` của `common.slint` |
| Nút chính, phụ, ghost, icon | `PostcardButton` và `PostcardTooltip` (`postcard_button.slint`) | Mọi nút. Các tên còn lại chỉ là preset mỏng kế thừa `PostcardButton`, đặt sẵn cỡ hoặc màu cho một chỗ: `IconButton`, `CopyButton`, `RecentActionSegment`, `BrowserButton`, `GalleryButton`, `GalleryToolbarButton`, `CardAction` | `PrimaryButton`, `SecondaryButton`, `CompactButton`, `SettingsButton`, `WorkbenchButton` xanh, `SessionButton`, `WorkbenchTooltip`, `HoverTooltip`, `workbench_controls.slint` |
| Ô nhập chữ và mật khẩu | `PostcardInput` (`postcard_fields.slint`), `PasswordInput` (`password_input.slint`, thêm che ký tự và nút con mắt) | Trình duyệt tệp, DeskHub, nhóm thiết bị, mật khẩu tạm thời, Trusted devices, cửa sổ phiên; hộp thoại kết nối và đổi mật khẩu | `RoundedLineEdit` bọc `LineEdit` của Fluent, ô nhập tự vẽ của Settings và Trusted devices |
| Hộp kiểm và công tắc | `PostcardCheckbox`, `PostcardSwitch` (`postcard_toggles.slint`) | Hộp kiểm: trình duyệt tệp, DeskHub, nhóm thiết bị, hộp thoại kết nối, cửa sổ phiên. Công tắc: mọi hàng Settings, View only, cửa sổ phiên | `ImGuiCheckBox`, `BrowserCheckBox`, `ToggleSwitch` xanh bo tròn, `MiniToggleSwitch` |
| Thẻ và panel | `PostcardCard` (`postcard_controls.slint`) | Nhóm hàng Settings, nhóm điều hướng About, thẻ About, khung trình duyệt tệp, danh sách nhóm thiết bị, danh sách xác nhận DeskHub, nội dung thông báo, panel của cửa sổ phiên | `WorkbenchCard`, `SettingsGroup` bo 8px, `StreamControlSurface`, các `FlatSurface` tự đặt nền, viền và góc |
| Vỏ hộp thoại | `DialogSurface` (`common.slint`) kế thừa `PostcardCard`; `SettingsDialog` (`settings_controls.slint`) kế thừa `DialogSurface` và thêm hàng tiêu đề, nút đóng, nút hành động | Mọi hộp thoại: Settings và các trang con, Trusted devices, About, Feedback, đổi mật khẩu, kết nối, mật khẩu tạm thời, nhóm thiết bị, mạng DeskHub, thêm thiết bị DeskHub, cài Service, cập nhật, thông báo truyền tệp và clipboard tệp, mở khoá trong phiên | `DialogSurface` trắng bo 12px, vỏ tự vẽ của `DeviceGroupDialog`, `GalleryNetworkDialog` và hộp thoại DeskHub |
| Hàng danh sách | `SettingsRow` và `SettingsToggleRow` (`settings_controls.slint`): cao `ControlSize.regular`, lề `Space.md`, nhãn rút gọn trước điều khiển cuối hàng, đường kẻ `Palette.divider` | Mọi hàng của Settings, DeskHub settings, Feedback, About | Các hàng tự dựng trong Settings |

Giữ riêng, có lý do (vẫn chỉ đọc token):

- `DisplayTabs` (cửa sổ phiên) vẽ trong thanh tiêu đề gốc: theo màu chú thích của Windows (kể cả chế độ tương phản cao) hoặc thanh tiêu đề GNOME, cuộn ngang khi nhiều màn hình và mỗi tab có nút mở riêng. `PostcardSegmented` là lựa chọn một trong hai hoặc ba nửa cố định, không làm được những việc đó.
- `ControlBarButton` (thanh công cụ phiên) có kéo logo, hoạt ảnh hiện dần, gạch chéo khi tắt, nhận sự kiện con trỏ thô và trạng thái muted khác disabled. Màu lấy từ `Palette.field`, `hover`, `pressed`, `accent-soft*`, `danger*` như `PostcardButton`.
- `AboutNavigationRow`, `DeviceRow` (Trusted devices), `NetworkRow` (bảng mạng DeskHub), `DetailPopupRow` (cặp nhãn và giá trị trong popup), `StreamSettingRow` (nhãn và thanh trượt của cửa sổ phiên) là các mẫu khác hàng danh sách Settings: hàng điều hướng có icon và phụ đề, thẻ thiết bị có nút, cột bảng, cặp nhãn và giá trị. Gộp chúng vào một thành phần sẽ phải thêm cờ cho từng biến thể, nên mỗi mẫu giữ một thành phần và chỉ đọc token.
- `DeviceCardStyle` (`device_card_actions.slint`) chỉ còn bề rộng thanh công cụ thẻ (bốn nút 26px, DeskHub đọc để chừa chỗ) và màu chữ offline lấy từ token. `LinuxTitlebarStyle` (`linux_titlebar.slint`) theo màu và góc của GNOME Adwaita để giống thanh tiêu đề gốc của Linux, không theo Postcard.

## Số liệu

Đếm bằng `scripts/verify/slint_tokens_gate.py` trên `origin/mcp` (`ddd81e1c`), các tệp `.slint` trong `apps/desktop/src/gui/ui`:

| Loại | Số giá trị khác nhau | Ví dụ |
| --- | --- | --- |
| Màu viết cứng | 262 | `#24272d`, `#30343b`, `#667085`, `#d92d20`, `#2463c7`, `#3564e3`, `#4574f0`, `#254cc0` (bốn màu xanh khác nhau cho cùng vai trò "nút chính") |
| Bán kính góc | 14 | 1, 1.5, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 16px, cộng `UiRadius` 6, 8, 12px |
| Độ dày viền | 3 | 1, 1.5, 2px |
| Cỡ chữ | 21 | 1 (chặn chia cho 0), 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19.25, 20, 21, 22, 23, 24, 25, 62px |
| Khoảng cách và lề | 21 | 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 12, 14, 16, 18, 20, 22, 24, 28, 32, 34, 44px |

| Thời điểm | Chỗ viết cứng | Tệp | Allowlist |
| --- | --- | --- | --- |
| `origin/mcp` trước PR A | 1243 | 30 | Chưa có module token, gate FAIL |
| Sau PR A | 1201 | 29 | Số còn lại ghi dưới dạng `pending` theo tệp và loại; gate chỉ cho số đó đi xuống |
| Sau PR B | 23 | 5 | Không còn dòng `pending`; 23 dòng `allow`, mỗi dòng một giá trị kèm lý do |

23 chỗ còn lại: 11 màu, 1 góc và 1 chiều cao của thanh tiêu đề GNOME Adwaita (`linux_titlebar.slint`); 4 màu đen trắng của con trỏ chuột từ xa vẽ trên video và 2 lần giá trị canh `-1px` nghĩa là "chưa có vị trí" (`remote_cursor.slint`); 2 cỡ quang học của icon SVG màn hình và tay cầm cho khớp icon Font Awesome bên cạnh (`stream_window.slint`); `max(1px, ...)` chặn chia cho 0 khi tự co cỡ chữ ID (`main_window.slint`); bề rộng thanh công cụ thẻ 104px (`device_card_actions.slint`).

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
| M9 | Thanh trạng thái | Nền `white`, viền trên `WorkbenchStyle.separator` khác đường kẻ của trang; nhãn New version là viên thuốc xanh bo tròn | PR B: nền và đường kẻ từ token; New version là `PostcardButton` chữ màu nhấn |
| M10 | Thẻ Recent Devices | Nhãn Online/Offline và nút "..." nền trắng; nút phát nền `#eee5d7`, nút mũi tên nền nhấn: ba kiểu nút trong một thẻ | PR B: `RecentActionSegment` và `CardAction` là preset của `PostcardButton`, cùng nền và trạng thái hover, pressed |
| M11 | Danh sách Recent Devices | Khung danh sách có viền riêng lồng trong khung trang | PR B: nền, viền và góc từ token, cùng họ với `PostcardCard` |
| M12 | Ô Remote ID, Connect | Nhãn 13px, chữ ô nhập 16px, chữ nút 20px đậm; ô nhập cao 60px, khác mọi điều khiển khác | PR B: chữ theo thang `Type` (`Type.heading` cho ID, `Type.title` cho chữ gợi ý); giữ ô nhập lớn có chủ đích vì đây là hành động chính của màn hình |
| M13 | Copy, hiện/ẩn mật khẩu, đổi mật khẩu | `CopyButton` riêng, icon 14px và 16px lẫn lộn | PR B: `CopyButton` là preset của `PostcardButton`, cỡ icon theo `Type` |
| M14 | Banner đang bị điều khiển | Viên thuốc vàng bo tròn, viền và chữ màu riêng | PR B: `PostcardButton` với `Palette.warning-soft*`, `warning`, `warning-text`, góc vuông |
| M15 | Thông báo chưa có kết nối, trạng thái nhập sai | Màu lỗi `#b42318`, `#d92d20`, `#c53e3e` khác nhau | PR B: `Palette.danger*` |

### Settings và các tab

| # | Chỗ | Lệch | Sửa |
| --- | --- | --- | --- |
| S1 | Tab General / DeskHub | Khung ngoài viền cam, nửa chọn phủ kín, không lề, cao khác các điều khiển khác | PR A: `PostcardSegmented` cao 36px, có thể dùng bàn phím và trình đọc màn hình như tab |
| S2 | Vỏ hộp thoại Settings | Nền trắng bo 12px, bóng đổ xanh xám, khác bảng màu Postcard của cửa sổ chính | PR B: `SettingsDialog` kế thừa `DialogSurface`, tức `PostcardCard` |
| S3 | Nhóm hàng (Interface, Video, ...) | Thẻ trắng bo 8px viền xanh xám | PR B: thân `SettingsGroup` là `PostcardCard`, hàng là `SettingsRow` theo token |
| S4 | Công tắc | Xanh `#2463c7` bo tròn | PR B: `PostcardSwitch` màu nhấn, track 36x20px, lề thumb 3px |
| S5 | Ô chọn ngôn ngữ, renderer, codec | Bo 6px viền xanh xám, chiều rộng khác nhau giữa các hàng (English 180px, Auto 150px, H.264 104px) | PR B: `SettingsSelect` góc vuông, cao `ControlSize.compact`, một bề rộng cột 180px nên mép trái thẳng hàng; riêng chế độ riêng tư rộng 228px vì lựa chọn là cả câu |
| S6 | Save / Cancel | Save xanh bo 6px, Cancel trắng bo 6px, khác nút cam vuông của cửa sổ chính | PR B: `PostcardButton` primary và mặc định |
| S7 | Hộp thoại tự host (lồng trong Settings) | Hộp thoại trắng bo 12px nằm trên hộp thoại trắng khác; ô nhập là `RoundedLineEdit` bọc `LineEdit` của Fluent, tự vẽ nền xanh xám nhạt thay vì `Palette.field`; Confirm xanh | PR B: `DialogSurface`, `PostcardInput`, `PostcardButton` |
| S8 | Trusted devices | Vỏ trắng bo 12px, ô "Add a trusted device" nền xanh nhạt bo 10px, hàng thiết bị bo 6px, nút Add xám, chữ Remove trust đỏ không cùng kiểu nút | PR B: `SettingsDialog`, `PostcardInput`, `DeviceRow` theo token, Add và Remove trust là `PostcardButton` (Remove trust dùng `Palette.danger*`) |
| S9 | About | Thẻ ứng dụng nền be bo 8px trong vỏ trắng; hàng điều hướng bo 6px; Confirm xanh, Check for updates trắng bo | PR B: thẻ ứng dụng là `PostcardCard`, `AboutNavigationGroup` kế thừa `PostcardCard`, nút là `PostcardButton` |
| S10 | Feedback, xuất log | Vỏ `SettingsDialog`, nút xanh | PR B: `SettingsDialog` mới (Postcard), `PostcardButton` |
| S11 | Hướng dẫn tự khởi động, quyền macOS | Vỏ `SettingsDialog`, nút xanh, khoảng cách 22px và 16px không theo thang | PR B: `SettingsDialog`, `PostcardButton`, khoảng cách theo `Space` |
| S12 | Đổi mật khẩu | Nền hộp thoại đặt lại bằng `Palette.canvas`, nút Save tự đặt lại nền nhấn trên một nút đã là primary | PR B: bỏ hai giá trị trùng mặc định, hộp thoại và nút lấy nền từ `DialogSurface` và `PostcardButton` |

### Hộp thoại và thông báo khác

| # | Chỗ | Lệch | Sửa |
| --- | --- | --- | --- |
| D1 | Cài CrossDesk Service | Vỏ trắng bo 12px, Install xanh, công tắc xám bo tròn | PR B: `DialogSurface`, `PostcardButton`, `PostcardSwitch` |
| D2 | Có phiên bản mới | Vỏ trắng bo 12px nhưng nút Postcard vuông, ô ghi chú phát hành be bo 4px: hai họ trong một hộp thoại | PR B: `DialogSurface`, ô ghi chú theo token |
| D3 | Nhập mật khẩu kết nối (PR 32) | Đã theo Postcard; chuyển sang token và vỏ dùng chung để không lệch lại | PR B: `DialogSurface`, `PasswordInput`, `PostcardCheckbox`; liên kết sao chép lỗi lùi trái đúng bằng lề nhãn của nút để chữ thẳng cột với nội dung ở mọi tỉ lệ |
| D4 | Mật khẩu tạm thời, nhóm thiết bị | Vỏ tự vẽ, tiêu đề 16px và 17px | PR B: `DialogSurface`, danh sách nhóm là `PostcardCard`, tiêu đề `Type.subtitle` |
| D5 | Thông báo truyền tệp, clipboard tệp | Cửa sổ riêng, bo 2px và 3px, nền tối riêng | PR B: `DialogSurface`, màu trạng thái `Palette.accent-soft`, `success-soft`, `danger-soft` |
| D6 | Tooltip, popup chi tiết | `HoverTooltip` và `WorkbenchTooltip` hai kiểu khác nhau | PR B: một `PostcardTooltip`, `Palette.tooltip` |
| D7 | Nút X đóng banner cập nhật từ xa, panel truyền tệp trong phiên, thông báo truyền tệp | Nút chỉ có icon, trình đọc màn hình không đọc được tên | PR B: `tooltip` "Close" (dịch theo `message_close` cho mọi ngôn ngữ), `PostcardButton` dùng tooltip làm accessible-label |

### DeskHub, cửa sổ phiên, máy chủ, trình duyệt tệp

| # | Chỗ | Lệch | Sửa |
| --- | --- | --- | --- |
| G1 | DeskHub (gallery) | 44 màu riêng, bo 1.5px, 3px, 4px, 10px; nút thanh công cụ là `CompactButton` bo tròn | PR B: màu và góc từ token, `GalleryButton` và `GalleryToolbarButton` là preset của `PostcardButton`, hộp thoại là `DialogSurface`; vẫn giữ ảnh xem trước đúng 16:9, không cắt |
| G2 | Hộp thoại mạng DeskHub | 13 màu riêng, nút xanh | PR B: `DialogSurface`, `PostcardButton`, `PostcardTooltip` |
| W1 | Thanh công cụ trong phiên (cửa sổ stream) | Bộ màu tối riêng (41 màu), bo 2, 3, 5, 7, 8, 16px, viền 1px và 1.5px, cỡ chữ 19.25px | PR B: panel là `PostcardCard`, nút `ControlBarButton` dùng màu Postcard; chỉ chữ nằm trên video dùng `Palette.overlay-text`; cỡ quang học của hai icon SVG nằm trong allowlist kèm lý do |
| W2 | Tab màn hình trong phiên | `DisplayTabs` tự vẽ | Giữ, xem lý do ở mục "Giữ riêng"; màu và khoảng cách đã theo token |
| F1 | Trình duyệt tệp | `BrowserButton`, `BrowserCheckBox` riêng, 12 mức khoảng cách | PR B: `BrowserButton` là preset của `PostcardButton`, `PostcardCheckbox`, khung `PostcardCard`, khoảng cách theo `Space` |
| R1 | Cửa sổ máy chủ (đang bị điều khiển) | `SessionButton` bo 4px và 7px, 9 màu riêng | PR B: `PostcardButton`, màu từ token |
| T1 | Thanh tiêu đề Linux | Nút tiêu đề bo 12px | Giữ có chủ đích: theo GNOME Adwaita cho giống thanh tiêu đề gốc; giá trị nằm trong allowlist kèm lý do |

### Cửa sổ lớn hơn màn hình nhỏ

Lỗi có sẵn từ trước các PR giao diện: DeskHub khôi phục kích thước đã lưu (ví dụ client 960x650 ở scale 1, 1920x1300 ở scale 2) mà không đối chiếu với màn hình hiện tại, nên trên 1280x720, 1366x768 hay 1440x900 ở 2x cửa sổ cao hơn vùng làm việc và thanh dưới bị taskbar hay dock che. Cùng loại lỗi có ở mọi cửa sổ có kích thước cố định. Quy tắc chung, đúng cho macOS, Windows và Linux:

- Vùng làm việc là vùng của màn hình nơi cửa sổ mở, trừ thanh menu, taskbar và dock (`SDL_GetDisplayUsableBounds`). Khung gốc của hệ điều hành (thanh tiêu đề macOS, khung Windows, decoration Wayland) được trừ trước khi tính chỗ cho client.
- Vị trí và kích thước được đặt bằng một hàm thuần `window_geometry::PlaceWindow`: kích thước đã lưu lớn hơn vùng làm việc bị thu lại (không xuống dưới mức tối thiểu của cửa sổ), cửa sổ nằm một phần ngoài màn hình được kéo trọn vào trong, cửa sổ nằm trên màn hình đã rút được căn giữa màn hình dự phòng.
- Nội dung không co được thì co theo tỷ lệ hoặc cuộn: cửa sổ kết nối và DeskHub thu nhỏ cả canvas theo `fit-scale` (sàn 0.25, đủ cho 1280x720 ở 200%); trình duyệt tệp bọc bố cục 760x500 trong `ScrollView`.
- Khi Slint chạy software renderer (không hỗ trợ `transform-scale`, `set_rendering_notifier` trả `Unsupported`), cửa sổ kết nối và DeskHub không thu nhỏ mà giữ canvas tối thiểu trong một `Flickable` cuộn bằng bánh xe, có thanh báo cuộn ở mép, nên mọi điều khiển vẫn tới được.
- Kích thước bị thu lại cho vừa màn hình nhỏ không ghi đè kích thước người dùng đã lưu: `PreferredSizeKeeper` nhớ kích thước đã kẹp, bỏ qua các lần hệ điều hành còn báo kích thước cũ trong lúc đổi, và khi cửa sổ sang màn hình đủ lớn thì trả lại kích thước đã lưu. Người dùng tự kéo cửa sổ thì kích thước mới được lưu như trước.
- Vị trí đã lưu kèm scale lúc lưu (`wall_position_scale`, `connection_position_scale`), nên trên hai màn hình khác DPI `PlaceWindow` quy đổi đúng màn hình và không đẩy cửa sổ sang màn hình DPI cao. Dữ liệu cũ chưa có scale thì ưu tiên màn hình chứa góc trên trái đã lưu.
- Cửa sổ đang hiện giữ màn hình chứa tâm của nó (`PlacementRequest::area`), màn hình đã dùng để tính `fit-scale`: kích thước đã lưu lớn hơn kích thước hiện tại không được dùng để xếp hạng lại các màn hình, nên DeskHub kéo sang màn hình lớn hơn lấy lại kích thước đã lưu ngay trên màn hình đó thay vì bị kéo về màn hình cũ.

| # | Cửa sổ | Lệch | Sửa |
| --- | --- | --- | --- |
| Z1 | DeskHub | Kích thước đã lưu và mặc định 960x720 không kẹp; tối thiểu 640x448 không co; vị trí cũ có thể nằm ngoài màn hình | Khôi phục qua `PlaceWindow` trước khi hiện; canvas tối thiểu co theo `fit-scale`; khi đổi màn hình hay scale thì kẹp lại |
| Z2 | Cửa sổ kết nối | `fit-scale` dừng ở 0.5 nên vẫn tràn ở 1280x720 200%; lần mở đầu theo vị trí mặc định của hệ điều hành | Sàn 0.25; lần mở đầu căn giữa vùng làm việc của màn hình chính |
| Z3 | Cửa sổ phiên (stream) | Mặc định 1280x(720 + thanh tiêu đề), tối thiểu 640x360 không theo màn hình trên macOS và Linux | `work-area-width`/`work-area-height` giới hạn min và preferred; mở trên màn hình của cửa sổ chính qua `PlaceWindow` |
| Z4 | Cửa sổ màn hình phụ | Mở theo vị trí mặc định, không kẹp | Định vị và kẹp như cửa sổ phiên |
| Z5 | Trình duyệt tệp | Tối thiểu 760x500, căn giữa không kẹp | Kẹp theo vùng làm việc, nội dung cuộn được |

Thông báo, hộp thoại và popup nằm trong cửa sổ cha nên theo cửa sổ đó. Trên Wayland hệ điều hành không cho đặt vị trí, nên sau khi hiện cửa sổ chỉ được kẹp kích thước theo vùng làm việc dự phòng, vị trí do compositor quyết định.

## Kiểm tra máy

- `slint-tokens` (`scripts/verify/slint_tokens_gate.py`): chặn màu, bán kính, độ dày viền, cỡ chữ và khoảng cách viết cứng ngoài `design_tokens.slint`. Trên `origin/mcp` gate FAIL vì chưa có module token; khi thêm module token và một allowlist chưa có dòng `pending`, nó liệt kê đủ 1243 chỗ. Sau PR B gate PASS với 23 dòng `allow` và không còn dòng `pending`.
- `slint-layout`: `slint_segmented_probe.h` đo mọi `PostcardSegmented` ở 100%, 125%, 150%, 1366x768 và 1280x800, mọi ngôn ngữ (gồm EN và VI).
- `slint-layout`: `slint_component_probe.h` đo `PostcardSwitch` trên ảnh render của Settings (track 36x20px, thumb 14px, lề 3px mọi phía, thumb nằm đúng phía theo trạng thái) ở ba trạng thái bật, tắt và khoá trong phiên, và đo `PostcardCheckbox` trong hộp thoại kết nối là ô vuông 18px.
- `slint-layout`: `slint_main_window_layout_test` đặt cùng một chuỗi cho Recent Devices và This device rồi so bề rộng nét chữ, để hai tiêu đề mục luôn cùng cỡ ở mọi ngôn ngữ và cấu hình màn hình (M16), và so hàng trên, hàng dưới của khối nét chữ để hai tiêu đề nằm trên cùng một đường giữa (M17).
- `slint-layout`: `slint_settings_layout_test` kiểm nút trong hàng Settings cao `ControlSize.compact`, nằm gọn và căn giữa trong hàng, nhãn hiển thị có trong tên trình đọc màn hình; `slint_password_dialog_layout_test` kiểm hộp thoại kết nối giữ một lưới, che mật khẩu, xử lý Enter và Esc.
- `cpp/window_fit_scale_test`: thuộc tính trên 6 nền tảng giả lập (macOS, Windows, X11, Wayland, có và không có thanh tiêu đề tự vẽ) x 13 cỡ màn hình x scale 1, 1.25, 1.5, 2 x kích thước đã lưu x vị trí đã lưu, cùng các trường hợp nhiều màn hình: cửa sổ đặt xong luôn nằm trọn trong vùng làm việc, không nhỏ hơn mức tối thiểu khi còn chỗ, giữ nguyên khi đã vừa (Z1 đến Z5). `CheckMixedScalePositions` kiểm hai màn hình khác scale trên mọi nền tảng (vị trí đã lưu ở trái, giữa, sát mép phải phải mở lại đúng màn hình và đúng toạ độ); `CheckPreferredSize` kiểm kích thước kẹp tạm không thành kích thước đã lưu và được trả lại trên màn hình lớn, kể cả khi hệ điều hành còn báo kích thước cũ. `CheckKnownDisplay` kiểm DeskHub đã hiện giữ đúng màn hình đang chứa nó khi khung theo kích thước đã lưu đè lên màn hình kia nhiều hơn (ví dụ 1920x1040 và 1280x680 trong review, cùng mọi nền tảng x scale hai màn hình).
- `slint-layout`: `slint_popup_render_test` kiểm canvas DeskHub co theo `fit-scale`, min và preferred mà cửa sổ phiên, cửa sổ màn hình phụ và trình duyệt tệp gửi cho hệ điều hành không vượt vùng làm việc, và trình duyệt tệp nhỏ hơn bố cục cuộn được theo cả hai chiều; `VerifyDeskHubSoftwareScroll` đặt `scale-supported: false` như software renderer rồi kiểm footer DeskHub tới được bằng bánh xe.
- Những gì chưa kiểm được bằng máy: xem mục "Chưa phủ" trong [VERIFY.md](VERIFY.md).
