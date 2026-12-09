# CrossDesk HarmonyOS

[Hướng dẫn sử dụng](../../docs/USER_GUIDE.md#harmonyos) · [Biên dịch và cài đặt](#biên-dịch) · [Thích ứng nền tảng PC](desktop-port/README.md) · [Tính năng di động](MOBILE_PARITY.md)

HarmonyOS PC chỉ giữ ứng dụng máy tính Slint chung; điện thoại và máy tính bảng dùng ứng dụng điều khiển ArkUI riêng. Đã bỏ giao diện ArkUI PC cũ, máy trạng thái phiên PC riêng và chương trình kiểm chứng Slint ban đầu.

| Thiết bị | Triển khai | Yêu cầu và ghi chú |
| --- | --- | --- |
| PC (`2in1`) | UI máy tính chung, logic nghiệp vụ và thích ứng HarmonyOS | API 26, arm64; [biên dịch, quyền và nghiệm thu máy tính](desktop-port/README.md) |
| Điện thoại / máy tính bảng | Ứng dụng điều khiển di động ArkUI | Tương thích API 20, đích API 26, arm64; [đối chiếu tính năng và nghiệm thu](MOBILE_PARITY.md) |

Cả hai vẫn là bản phát triển. Xem kiểm chứng giả lập đã hoàn tất và nghiệm thu thiết bị thật chưa hoàn tất trong tài liệu từng bản.

<<<<<<< origin/mcp
“Cài đặt → Hướng màn hình → Khóa hướng ngang sau khi kết nối” trên ứng dụng điều khiển điện thoại mặc định tắt, lưu trên máy. Khi bật, điện thoại vào và giữ hướng ngang khi kết nối; khi tắt, theo hướng thiết bị. Máy tính bảng và đa cửa sổ không chịu tùy chọn này. Thoát phiên khôi phục hướng trang chủ; quay lại phiên nền giữ cài đặt hướng của phiên đó. Đã bỏ logic bỏ khóa ngang ban đầu sau khi phát hiện tư thế điện thoại.
=======
手机全屏会话默认开启“自动旋转屏幕”，随手机方向旋转；关闭后保持横屏。可在会话控制栏即时切换，也可在“设置 → 会话设置 → 屏幕方向”修改。开启设备专属设置后，选择随被控设备保存，否则使用全局默认值。平板和多窗口沿用系统方向。
>>>>>>> a427a022

## Chế độ chơi game trên di động

Sau khi kết nối máy được điều khiển, mở “Chế độ chơi game” trong menu nổi của phiên. Cần điều hướng bên trái mặc định ứng với WASD và hỗ trợ di chuyển chéo. Nút thao tác có thể gán phím bàn phím hoặc nút chuột, mặc định là chuột trái, chuột phải, Space và R. Khi kết nối máy Windows, macOS hoặc Linux hỗ trợ nhập chuột tương đối, vuốt vùng trống để xoay hướng liên tục; giữ LMB hoặc RMB rồi kéo để vừa bắn hoặc ngắm vừa xoay. Với máy được điều khiển đời cũ hoặc máy tính HarmonyOS, cần điều hướng và nút thao tác vẫn dùng được; nút chuột nhấp tại vị trí con trỏ hiện tại của ứng dụng.

<<<<<<< origin/mcp
Nhấn biểu tượng bánh răng để vào chế độ sửa, chạm vào nút hoặc cần điều hướng để chọn. Viền vàng và phần trăm đánh dấu điều khiển đang chọn. Kéo một ngón để di chuyển, chụm hoặc mở hai ngón để đổi cỡ từ 50% đến 300%, nhấc một ngón là lưu. Chạm lần nữa vào điều khiển đang chọn để đổi phím, đặt kích thước hoặc xóa nút thao tác. Nhấn “+” để thêm nút thao tác. Trong menu “Bộ bố cục” có thể nhân bản, đặt tên và chuyển bộ bố cục; mỗi bộ có tối đa 12 nút thao tác, máy này lưu được tối đa 12 bộ.
=======
被控端支持触摸输入时，游戏模式下轻点控件外的画面即可选中地图传送点，也可以按住摇杆同时点选。滑动空白区域仍可转向。需要拖动地图或双指缩放时，可同时开启「原生触控」，让游戏直接处理控件外的手势。此时可按住 LMB 或 RMB 拖动转向。

在悬浮菜单中点「退出游戏模式」旁的「编辑游戏按键」，即可在当前画面调整布局。轻点按键或摇杆即可选中。黄色描边和百分比标出当前控件。单指拖动可移动位置，双指捏合或张开可在 50% 至 300% 之间缩放，抬起一指即保存。再点一次选中的控件，可以改键、指定大小或删除动作键。点「+」添加动作键，点「✓」完成编辑并返回游戏。在「布局方案」菜单中可以复制、命名和切换方案，每套最多 12 个动作键，本机可保存 12 套布局。
>>>>>>> a427a022

## Phím tắt di động

<<<<<<< origin/mcp
Điện thoại và máy tính bảng cung cấp thanh phím tắt thường dùng và mục “Thêm” trên bàn phím nổi hiện có; bảng thêm thay vùng phím, gồm “Thường dùng / Phím / Hệ thống / Của tôi”. Cấu hình sẵn thích ứng Windows, macOS, Linux từ xa; cấu hình hệ thống Linux cần chọn GNOME hoặc KDE Plasma. Điểm nhập hiện vẫn là bàn phím nổi ArkUI, chưa đổi thành bộ gõ hệ thống.

Trang quản lý xử lý riêng nhập liệu cục bộ, hỗ trợ 16 tổ hợp tùy chỉnh, 8 mục ghim cho mỗi nền tảng từ xa, cùng sắp xếp, sửa và xóa. Cấu hình lưu trên máy; tổ hợp gửi bằng cùng một tác vụ hàng đợi native, nhả phím bổ trợ ngược thứ tự và kiểm tra thế hệ kết nối.
=======
已连接时，系统返回会收起打开的面板或悬浮键盘，远控保持连接。要结束会话，请在悬浮菜单中选择「断开连接」并确认。系统接管实体 Esc 时，可用悬浮键盘发送 Esc。

手机和平板在现有悬浮键盘上提供常用快捷键栏和“更多”入口；更多面板替换按键区域，包含“常用 / 按键 / 系统 / 我的”。预设根据远端 Windows、macOS、Linux 适配，Linux 系统预设需选择 GNOME 或 KDE Plasma。当前输入入口仍是 ArkUI 悬浮键盘，未改为系统输入法。

悬浮电脑键盘可以直接发送 F1–F12。连接 Windows 时，点 Win 可打开或收起远端开始菜单，点 Win+ 后再点另一个键可发送组合键。

管理页独立处理本地输入，支持 16 个自定义组合、每个远端平台 8 个固定项，以及排序、编辑和删除。配置保存在本机，组合键使用同一条原生队列任务发送，按反序释放修饰键，并校验连接代次。
>>>>>>> a427a022

## Xác thực thiết bị đáng tin cậy trên di động

“Cài đặt → Thông tin ghép đôi máy này” trên điện thoại và máy tính bảng cho xem fingerprint và sao chép thông tin ghép nối. Dán vào “Thiết bị đáng tin cậy → Quản lý → Thêm thiết bị đáng tin cậy” trên máy được điều khiển và đối chiếu fingerprint, rồi có thể kết nối máy bật “Chỉ cho phép thiết bị đáng tin cậy điều khiển”; vẫn cần xác minh mật khẩu kết nối.

Chế độ di động dùng giao thức thách thức–đáp ứng Ed25519 chung; khóa riêng lưu bền qua AssetStore, cấm đồng bộ, không đưa vào bộ nhớ đệm, nhật ký hay thông tin ghép nối. Khởi động lại, xóa bộ nhớ đệm, đổi máy chủ và ID đăng nhập máy này không đổi khóa công khai; khóa đã khởi tạo hỏng, không khả dụng hoặc mất sẽ báo lỗi, không tự đổi khóa. Sau khi xóa dữ liệu ứng dụng hoặc cài lại, cần ghép nối lại.

## Biên dịch

Kho phụ thuộc theo chính sách Xmake Windows/macOS/Linux: dùng kho mặc định hoặc `XMAKE_GLOBALDIR` / `XMAKE_MAIN_REPO` do môi trường gọi chỉ định, không cố định hay kiểm tra commit kho. HarmonyOS PC và di động dùng chung quy tắc này; SDK, sản phẩm biên dịch và bộ nhớ đệm cài phụ thuộc vẫn tách theo nền tảng.

Chạy ở gốc kho mã; script biên dịch hiện dành cho macOS:

```bash
# Mặc định biên dịch PC: MiniRTC, Slint runtime, ứng dụng máy tính chung và HAP
python3 apps/harmony/scripts/build.py

# Biên dịch tăng dần PC: tái dùng runtime đã tạo; thay đổi bản vá vẫn kích hoạt biên dịch lại
python3 apps/harmony/scripts/build.py --reuse-runtime

# Điện thoại / máy tính bảng: ứng dụng điều khiển riêng, không gồm mã ghi hình và chèn nhập liệu PC
python3 apps/harmony/scripts/build.py --mobile

# Chỉ chuẩn bị phụ thuộc MiniRTC cho PC; không biên dịch lõi ArkUI PC cũ nữa
python3 apps/harmony/scripts/build.py --native-only

# Đóng gói lại bằng phụ thuộc native hiện có
python3 apps/harmony/scripts/build.py --hap-only --reuse-runtime
python3 apps/harmony/scripts/build.py --mobile --hap-only
```

`--release` chọn HAP release; phụ thuộc native mặc định dùng release. Xem tùy chọn cài PC, chọn thiết bị, số phiên bản, quyền và ký trong `python3 apps/harmony/scripts/build_desktop.py --help`, hoặc truyền trực tiếp cho `build.py` mặc định. Chỉ biên dịch lõi điều khiển di động thì dùng `--mobile --native-only`.

<<<<<<< origin/mcp
Cần DevEco Studio (SDK, Native SDK, Node, ohpm, hvigor, Java), Xmake 3.1.1+ và submodule MiniRTC đầy đủ. PC còn cần Python 3.12+, Rust 1.92+ và Slint compiler 1.17.1 bản máy chủ; di động cần Python 3.10+. Nếu Python hệ thống quá cũ, có thể dùng `/opt/homebrew/bin/python3`.
=======
需要 DevEco Studio（SDK、Native SDK、Node、ohpm、hvigor、Java）、Xmake 3.1.1+ 和完整的 MiniRTC 子模块。PC 另需 Python 3.12+、Rust 1.95+ 和主机版 Slint compiler 1.19.1；移动端需 Python 3.10+。如果系统 Python 版本过旧，可使用 `/opt/homebrew/bin/python3`。
>>>>>>> a427a022

| Biến môi trường | Công dụng / mặc định |
| --- | --- |
| `DEVECO_STUDIO_HOME` | `/Applications/DevEco-Studio.app/Contents` |
<<<<<<< origin/mcp
| `DEVECO_SDK_HOME` | `$DEVECO_STUDIO_HOME/sdk`, chứa `default/openharmony/native` |
| `XMAKE_BIN` | `xmake` trong PATH; máy này cũng có thể chỉ định `$HOME/.local/bin/xmake` |
| `SLINT_COMPILER` | Slint compiler bản máy chủ; mặc định tìm bộ nhớ đệm 1.17.1 của Xmake |
=======
| `DEVECO_SDK_HOME` | `$DEVECO_STUDIO_HOME/sdk`，包含 `default/openharmony/native` |
| `XMAKE_BIN` | PATH 中的 `xmake`；本机也可指定 `$HOME/.local/bin/xmake` |
| `SLINT_COMPILER` | 主机 Slint compiler；默认查找 Xmake 的 1.19.1 缓存 |
>>>>>>> a427a022

Script dùng cấu hình Xmake và bộ nhớ đệm gói riêng, không đổi cấu hình máy tính ở gốc kho. Phiên bản Slint, httplib và công cụ biên dịch Python do cấu hình biên dịch chỉ định; kho gói Xmake theo chính sách chọn ở trên. Biên dịch PC và di động dùng chung khóa để tránh ghi đè đồng thời phụ thuộc native.

## Dự án và sản phẩm

| Ứng dụng | Dự án DevEco được tạo |
| --- | --- |
| PC | `apps/harmony/.native/slint-poc/desktop-project` |
| Điện thoại / máy tính bảng | `apps/harmony/.native/mobile-project` |

HAP đều nằm trong `entry/build/default/outputs/default/entry-default-unsigned.hap` của dự án tương ứng. Tên bộ nhớ đệm PC `slint-poc` được giữ để tái dùng bộ nhớ đệm Rust hiện có; mã nguồn không còn chương trình kiểm chứng. PC và điện thoại / máy tính bảng dùng chung `AppScope/app.json5` và tài nguyên tên ứng dụng, thống nhất tên gói `com.chunkdash.crossdesk`, tên **CrossDesk**. Gói kiểm chứng PC cũ `cn.crossdesk.slintdesktop` là ứng dụng khác gói mới; dữ liệu cũ không tự chuyển.

Dùng DevEco mở dự án được tạo để gỡ lỗi và ký. Hãy sửa mã nguồn thư mục này rồi chạy lại script; dự án được tạo không phải điểm vào mã nguồn. Biên dịch di động tạo lại thư mục nguồn và thư viện; PC dọn sản phẩm đích cầu nối cũ khi chuyển từ bản biên dịch cũ lần đầu. Đóng gói cả hai đều kiểm tra loại thiết bị, quyền, ArkTS, thư viện ARM64, SONAME và phụ thuộc trong HAP thực, từ chối thư viện có điểm vào đã bỏ.

Đặt tài liệu ký và cấu hình cục bộ ngoài kho hoặc trong `.native` đã bỏ qua; PC dùng `--signing-config` tường minh, không kế thừa chữ ký dự án di động. MiniRTC là submodule Git riêng; khi bàn giao cần giữ các thay đổi thích ứng HarmonyOS trong đó.

## Mã nguồn và kiểm chứng

<<<<<<< origin/mcp
- `desktop-port/`: dịch vụ nền tảng PC, cửa sổ, bộ gõ, thích ứng Slint và bản vá runtime; nghiệp vụ và UI biên dịch trực tiếp từ `apps/desktop`.
- `entry/src/main/`: trang ArkUI di động và cầu nối N-API di động.
- `native/mobile_session.*`, `media.*`: phiên điều khiển di động và hiển thị video NV12.
- `native/audio.*`: dịch vụ phát OHAudio dùng chung hai bản.
- `native/capture*`, `input.*`: ghi màn hình PC và nhập liệu được điều khiển; `key_mapping.h` cũng được di động dùng.
- `libs/wire`: giao thức chung của kho mã.
- `libs/controller/include/file_transfer_core.h`: lõi truyền tệp chung cho HarmonyOS PC, nền tảng máy tính khác và di động; `mobile_file_transfer_session.h` chỉ giữ thích ứng vòng đời tệp di động.
=======
- `desktop-port/`：PC 平台服务、窗口、输入法、Slint 适配及 runtime 补丁；业务逻辑和 UI 直接编译 `apps/desktop`。
- `entry/src/main/`：移动 ArkUI 页面与移动 N-API 桥接。
- `native/mobile_session.*`、`media.*`：移动控制会话、OHCodec Surface 直出及 NV12 GLES 显示回退。
- `native/audio.*`：两端共用的 OHAudio 播放服务。
- `native/capture*`、`input.*`：PC 录屏与被控输入；`key_mapping.h` 也由移动端使用。
- `libs/wire`：仓库公共协议。
- `libs/controller/include/file_transfer_core.h`：鸿蒙 PC、其他桌面平台和移动端共用的文件传输核心；`mobile_file_transfer_session.h` 仅保留移动端文件生命周期适配。
>>>>>>> a427a022

Truyền tệp dùng chung logic chia khối, cửa sổ xác nhận, ghép lại sai thứ tự, hết hạn và hủy, giữ định dạng wire hiện có. PC tiếp tục dùng hàng đợi nhiều tệp, danh sách tiến độ, cài đặt thư mục và quy tắc thêm dấu thời gian khi trùng tên của máy tính chung, không xóa tệp gốc gửi; di động tiếp tục dùng bản sao tạm từ bộ chọn tệp và dọn sau thành công hoặc thất bại, tệp nhận vẫn lưu trong thư mục con riêng. Trạng thái nhận máy tính cách ly theo kết nối và máy từ xa, phản hồi chỉ nhận ACK đúng máy từ xa, ngắt kết nối dọn tệp nhận chưa xong.

```bash
python3 apps/harmony/tests/run.py --desktop --mobile
python3 apps/harmony/tests/verify_hap.py
python3 apps/harmony/tests/verify_hap.py --mobile \
  apps/harmony/.native/mobile-project/entry/build/default/outputs/default/entry-default-unsigned.hap
```

Kiểm thử phía máy chủ bao phủ giao thức, nhập liệu, ghi hình, màn hình, keyboard hook, cửa sổ, bộ gõ, trạng thái tự khởi động và vòng đời di động. Chúng dùng khai báo SDK và giao diện hệ thống mô phỏng; ghi màn hình, cấp quyền nhập liệu, đa màn hình, âm thanh, nền và phiên dài hạn trên thiết bị thật vẫn cần nghiệm thu thiết bị.
