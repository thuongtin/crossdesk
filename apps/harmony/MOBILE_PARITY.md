# Đối chiếu tính năng ứng dụng điều khiển di động HarmonyOS và Android

[Biên dịch và cài HarmonyOS](README.md) · [Thao tác di động](../../docs/USER_GUIDE.md#harmonyos)

Điện thoại, máy tính bảng dùng `pages/Mobile`, vai trò cố định điều khiển. Chuẩn đối chiếu là `apps/android` trong kho này, không gồm khả năng PC được điều khiển. HAP riêng di động khai báo `INTERNET`, `KEEP_BACKGROUND_RUNNING` và `MICROPHONE`. Ứng dụng chỉ xin quyền ghi âm khi bạn bật chia sẻ micrô trong menu nổi, và dừng chia sẻ khi chuyển nền, chuyển sang chỉ xem hoặc ngắt kết nối.

## Biên dịch và cài đặt

```bash
python3 apps/harmony/scripts/build.py --mobile
python3 apps/harmony/tests/run.py --mobile
```

Cần Python 3.10+, Xmake 3.1.1+, DevEco SDK. Tương thích API 20, đích API 26, ARM64. Sản phẩm:

```
apps/harmony/.native/mobile-project/entry/build/default/outputs/default/entry-default-unsigned.hap
```

Gỡ lỗi điện thoại thật: mở `.native/mobile-project` đã sinh trong DevEco, cấu hình chữ ký máy này rồi cài. Không commit tài liệu ký vào kho. Chạy lại script sẽ tạo lại dự án cách ly, bỏ cấu hình ký. ACL/chữ ký PC không dùng cho gói di động.

Biên dịch di động chỉ sao chép `ets/mobile/`, `pages/Mobile.ets`, cầu nối N-API và tài nguyên dùng thực; chỉ một trang vào `pages/Mobile`. `crossdesk_harmony_mobile` biên dịch phiên điều khiển và phát âm thanh/video chung thành thư viện gốc riêng, xuất `.native/mobile-libs/arm64-v8a/`; không biên dịch phiên PC, ghi màn hình, chèn nhập, không xuất API cầu nối PC. Chỉ biên dịch lại thư viện dùng `build.py --mobile --native-only`, sau đó đóng gói `--mobile --hap-only`. PC liên kết trực tiếp MiniRTC/dịch vụ nền tảng, không sinh lõi ArkUI PC cũ nữa; hai bên không ghi đè sản phẩm nhau.

Dự án sinh dựng lại thư mục nguồn/thư viện mỗi lần để bỏ sót bản cũ; hãy sửa nguồn dưới `entry/src/main/` rồi chạy script. Font máy tính không vào gói di động; giấy phép nguồn mở chỉ giữ tài liệu đầy đủ có thể đọc từng mục và kiểm SHA-256 trong UI, bỏ bản tổng hợp trùng.

## Đối chiếu tính năng

Khi chưa xác nhận được chế độ riêng tư hoặc màn hình riêng tư thoát bất thường, mép dưới ảnh từ xa sẽ hiện cảnh báo. Nhấn × để thu gọn cảnh báo lần này; vẫn xem được nguyên nhân lỗi do máy tính báo trong menu nổi.

| Tính năng Android | Triển khai HarmonyOS |
| --- | --- |
<<<<<<< db5712e7
| Tự đăng nhập tiền cảnh, dừng nền khi rảnh, cách ly máy chủ | identity peer riêng; chỉ tạo controller peer khi chủ động điều khiển; từ chối mọi kết nối được điều khiển đến |
| Kết nối IP trực tiếp | Nhập địa chỉ IP hoặc tên miền của máy tính trên trang chủ, có thể chỉ định cổng. Khi kết nối dùng mật khẩu kết nối IP trực tiếp của máy tính, xem [hướng dẫn kết nối IP trực tiếp](../../docs/USER_GUIDE.md#lan-direct) |
| Màn hình riêng tư máy tính | Bật/tắt trực tiếp menu nổi, không trang chi tiết; nút theo trạng thái máy tính xác nhận hiện “Đã bật màn hình riêng tư” hoặc “Đã tắt màn hình riêng tư”, cùng màu khi bật/tắt, đổi thường không thêm chữ, chỉ gợi ý khi lỗi; bật thì chặn bàn phím/chuột cục bộ như máy tính; trạng thái hết hạn 5 giây, lệnh quá hạn 15 giây, cách ly phiên |
| Xác nhận quyền riêng tư lần đầu, rút lại, đọc ngoại tuyến | Trước đồng ý không yêu cầu mạng danh tính/thông báo/trực tuyến/phiên bản; rút lại kết thúc phiên và xóa xem trước |
| Danh tính mã hóa, tùy chọn nhớ mật khẩu truy cập | Asset Store hệ thống, đọc sau mở khóa thiết bị đầu tiên, cấm đồng bộ thiết bị; Preferences thường không lưu mật khẩu |
| Kết nối gần đây, xóa, trực tuyến | 20 máy gần nhất, ưu tiên trực tuyến, đăng ký tín hiệu thật, làm mới 30 giây/hết hạn 60 giây; xóa đồng thời mật khẩu/xem trước |
| H.265 Main | Thiết bị điều khiển có khả năng giải mã phần cứng HEVC thì tham gia thương lượng H.265, ưu tiên để OHCodec đưa thẳng khung hình vào XComponent Surface; khi không xuất được ra Surface thì dùng NV12 giải mã phần cứng và hiển thị bằng GLES |
| H.264 / AV1 | Ưu tiên cùng đường giải mã phần cứng và hiển thị như H.265. Khi không giải mã phần cứng được thì dùng OpenH264 hoặc dav1d tương ứng, hiển thị NV12 bằng GLES |
| Âm thanh từ xa, tắt tiếng | OHAudio đơn kênh 48 kHz, tắt tiếng đồng bộ menu/PiP |
| Hình con trỏ | Con trỏ cảm ứng và chuột ảo theo hình dạng chuẩn mà máy được điều khiển báo về; khi con trỏ đã nằm trong video thì không hiển thị lặp. Con trỏ cục bộ giữ cỡ cố định trên màn hình, mũi tên thường cao khoảng 15 vp khi nhìn thấy. Con trỏ tùy chỉnh được thu phóng theo phần nhìn thấy, điểm nhấp căn theo ảnh bitmap. Khi bitmap chưa tới hoặc không giải mã được thì dùng hình dạng chuẩn. |
| Chuột tương đối/tuyệt đối, chạm | Ở cả chế độ chuột tương đối lẫn tuyệt đối, chạm một ngón để nhấp trái, chạm hai lần liên tiếp để nhấp đúp, vuốt thẳng để di chuyển con trỏ. Để kéo tệp, nhấn giữ trên mục cần kéo, chờ nút trái được giữ rồi mới di chuyển, nhấc tay để thả. Chạm hai ngón một lần hoặc nhấn nút phải ảo để nhấp phải. Vuốt hai ngón để cuộn ngang hoặc dọc, chụm để thu phóng 1–10 lần, kéo ba ngón để di chuyển ảnh đã phóng to. Con trỏ chỉ kéo ảnh theo hướng còn phần ảnh bị che, dừng khi mép tương ứng khớp mép màn hình. Ở 1 lần, di con trỏ thì ảnh đứng yên, vuốt hai ngón để cuộn nội dung từ xa. Ở chế độ tự động di chuyển khung hình, mở bàn phím hoặc chụm xong sẽ để lộ vị trí vừa nhấp trên máy từ xa. Thu bàn phím sẽ hoàn tác lần dịch lên tạm thời, nếu đã tự di chuyển ảnh thì giữ vị trí đã chọn. Khi phóng, đưa con trỏ sát mép trên bàn phím sẽ đẩy ảnh lên. |
| Bàn phím/chuột ngoài | Ánh xạ phím vật lý, giữ nút trái, giữa hoặc phải của chuột để kéo, con lăn ngang và dọc. Mất tiêu điểm, chuyển nền, ngắt kết nối và chuyển màn hình thì nhả nhập |
| Cảm ứng gốc và chế độ chơi game | Bật Cảm ứng gốc trong menu nổi để chuyển cử chỉ nhiều ngón tới máy được điều khiển có hỗ trợ. Chế độ chơi game có cần điều hướng, nút thao tác và bố cục tùy chỉnh được. Xem [các cách điều khiển cảm ứng](../../docs/USER_GUIDE.md#mobile-input) và [sửa bố cục](README.md#chế-độ-chơi-game-trên-di-động) |
| Phiên tự toàn màn hình | Điện thoại kết nối thành công thì ẩn thanh trạng thái và thanh điều hướng dưới, về trang chủ thì khôi phục. Khi chia màn hình, hệ thống quản lý việc hiển thị các thanh. |
| Điều khiển nổi | Bóng thương hiệu kéo được, menu ba cột (bốn khi ngang thấp), bộ gõ hệ thống, bàn phím máy tính hai trang neo ở cuối màn hình, tổ hợp phím đầy đủ, chuột ảo 140×68 (ban đầu ở góc dưới bên phải; kéo mép trên để đặt riêng bảng nút; chế độ tương đối chạm ảnh sẽ nhấp tại đầu mũi tên, chế độ tuyệt đối chạm thẳng vào mục tiêu trên ảnh; nút trái/phải ảo đều tác động tại đầu mũi tên). Sau khi bật “Ghim con trỏ chuột ảo”, màn hình từ xa ban đầu được căn giữa, bảng nút cố định ở vùng dưới bên phải và cách mép dưới một khoảng, con trỏ nằm phía trên bên trái bên ngoài bảng nút; kéo màn hình từ xa bằng một ngón để nhắm mục tiêu. Khi bật cảm ứng gốc, chuột ảo vẫn dùng được. |
| Cài đặt phiên | Chọn thiết bị trong danh sách gần đây rồi bật cài đặt riêng để sao chép cài đặt chuột, cảm ứng gốc, chơi game và tùy chọn hình ảnh từ giá trị mặc định chung hiện tại. Tắt thì quay về giá trị mặc định chung. |
| Thiết lập video | Thấp/trung bình/cao, 30/60/120/144 fps, FPS/chất lượng/cân bằng. Thay đổi tường minh trong phiên được lưu sau khi máy được điều khiển xác nhận. Máy được điều khiển không hỗ trợ FPS cao thì dùng 60 fps cho giá trị mặc định FPS cao. HarmonyOS làm máy được điều khiển thì ghi hình tối đa 60 FPS. Hỗ trợ thương lượng khả năng, số yêu cầu, bỏ ACK cũ, từ chối quay lại và quá hạn 5 giây |
| Chẩn đoán mạng | Lưu lượng video/âm thanh/dữ liệu/tổng, tốc độ hai chiều, mất gói, FPS/kích thước gửi thực, trễ hình, RTT mượt, P2P/TURN, SRTP; hết hạn 3 giây |
| Nhiều màn hình, Ctrl+Alt+Del | Chuyển theo danh sách từ xa; chỉ gửi SAS khi dịch vụ Windows từ xa báo khả dụng |
| Bảng nhớ tạm | Dùng nút “Dán” của hệ thống để nạp văn bản trên máy hoặc tự sửa, nhấn “Gửi văn bản” để gửi tới máy tính hiện tại (tối đa 128 KiB UTF-8), rồi nhấn “Dán vào máy từ xa” để nhập. Hỗ trợ sao chép thủ công văn bản nhận; thoát phiên xóa bản nháp và văn bản đã nhận |
| Truyền tệp hai chiều | Chọn/xuất tệp hệ thống, tiến độ, chia khối/ACK đáng tin, phủ thứ tự đảo, dọn lỗi/quá hạn; dùng thẳng engine tệp Android chung |
| PiP hệ thống, duy trì nền | VIDEO_LIVE PiP với tắt tiếng, tác vụ truyền dữ liệu nền/thông báo dự phòng; chặn PiP trong chọn tệp, hệ thống từ chối nền thì kết thúc phiên |
| Thông báo | Tóm tắt 200/trang, nội dung 20/trang, đã đọc/xóa/sửa, phân trang, làm mới, quá hạn 12 giây, cách ly danh tính/máy chủ, lọc trả lời trễ |
| Gợi ý phiên bản | Mỗi phiên kiểm phiên bản từ xa; cập nhật máy này dùng `harmony-arm64`, thiếu mục phát hành thì báo rõ không có thông tin bản HarmonyOS |
| Xem trước từ xa | Mặc định tắt, xác nhận riêng, từ kết nối sau mỗi phiên một ảnh 640×360, đệm riêng, không tải lên; tắt/rút lại xóa, tác vụ bất đồng bộ không khôi phục nội dung đã rút |
| Giới thiệu và tuân thủ nguồn mở | Phiên bản gói thực, giấy phép/danh sách thành phần ngoại tuyến, xác minh SHA-256 tài liệu, phiên bản nguồn/hướng dẫn biên dịch |
| Bố trí điện thoại/máy tính bảng | Ngưỡng hai cột 900 vp, gần đây 1–4 cột, thân tối đa 1200/720 vp, trang chủ điện thoại dọc, phiên/máy tính bảng tự xoay, chuyển trang/tùy chọn 200 ms |
=======
| 前台自动登录、空闲后台停止、服务器隔离 | 独立 identity peer；只有主动远控才创建 controller peer；拒绝任何入站被控连接 |
| IP 直连 | 在首页输入电脑的 IP 地址或域名，可指定端口。连接时使用电脑的 IP 直连密码，见 [IP 直连指南](../../docs/USER_GUIDE.md#lan-direct) |
| 电脑隐私屏 | 悬浮菜单直接开关，无详情页；按钮按电脑确认的状态显示“隐私屏已开启”或“隐私屏已关闭”，开启与关闭使用相同配色，正常切换不显示额外文字，仅在异常时显示提示；开启时与桌面端一致屏蔽电脑本地键鼠；5 秒状态失效、15 秒指令超时与跨会话隔离 |
| 首次隐私确认、撤回与离线阅读 | 同意前不发起身份、公告、在线状态或版本网络请求；撤回结束会话并清除预览 |
| 加密身份、可选记住访问密码 | 系统 Asset Store，设备首次解锁后可读，禁止跨设备同步；普通 Preferences 不存密码 |
| Windows 自动解锁 | 通过设备 ID 或 IP 直连锁屏电脑时，需先选择保存连接密码。在解锁弹窗中单独勾选“下次直接登录”，验证成功后将 Windows 密码保存在本机 Asset Store，仅在前台控制同一设备和账号时使用。 |
| 最近连接、删除、在线状态 | 最近 20 台、在线优先、真实信令订阅、30 秒刷新和 60 秒过期；删除同步清理密码与预览 |
| H.265 Main | 控制端检测到 HEVC 硬解能力时参与协商，优先由 OHCodec 将画面直接提交 XComponent Surface，Surface 输出不可用时使用硬解 NV12 和 GLES 显示 |
| H.264 / AV1 | 优先使用与 H.265 相同的硬解显示路径。硬解不可用时分别使用 OpenH264 或 dav1d，通过 GLES 显示 NV12 |
| 远端音频与静音 | 48 kHz 单声道 OHAudio，控制菜单与画中画静音同步 |
| 鼠标形态 | 触控指针和虚拟鼠标跟随被控端上报的标准形态，光标已嵌入视频时不重复显示。本地光标在屏幕上保持固定大小，普通箭头可见高度约为 15 vp。自定义光标按可见部分等比缩放，点击热点随位图对齐。位图尚未到达或无法解码时使用标准形态。 |
| 相对/绝对鼠标、触控 | 在相对和绝对鼠标模式下，单指轻点左击，连点两次双击，直接滑动移动光标。拖动文件时，先在目标上长按，等左键按住后再移动，抬手放下。双指轻点一次可右击，也可点虚拟右键。双指滑动可横向或纵向滚动，捏合缩放 1–10 倍，三指拖动平移放大的画面。光标只沿有画面被遮挡的方向带动画面，对应边缘贴齐屏幕时停止。1 倍时移动光标，画面保持原位，双指滑动可滚动远端内容。自动平移模式下，键盘打开或捏合结束时会露出最近点击的远端位置。收起键盘撤销临时上移，手动平移过则保留所选位置。放大后，光标贴近键盘上沿可推动画面。 |
| 外接键鼠 | 实体按键映射，鼠标左、中、右键按住拖动，横向和纵向滚轮。失焦、后台、断开及切屏时释放输入 |
| 原生触控与游戏模式 | 在悬浮菜单开启原生触控可将多指手势传给支持的被控端。游戏模式提供可配置的摇杆、动作键和布局。见 [触控方式](../../docs/USER_GUIDE.md#mobile-input) 和 [布局编辑](README.md#移动端游戏模式) |
| 会话自动全屏 | 手机连接成功后隐藏状态栏和底部导航栏，返回首页时恢复。分屏时由系统管理栏的显示。 |
| 悬浮控制 | 可拖动品牌悬浮球、三列菜单（低高度横屏四列）、系统输入法、底部停靠的双页电脑键盘、完整快捷键组合、140×68 虚拟鼠标（初始位于右下角，拖动顶边可单独摆放面板，相对模式下轻点画面可在指针尖端点击，绝对模式下可直接点选画面目标，虚拟左右键均作用于指针尖端）。开启「固定虚拟鼠标指针」后，桌面初始居中，按键面板固定在右下区域并与底边留出间距，指针位于面板外部上方靠左的位置，可用单指拖动远端桌面对准目标。开启原生触控后，虚拟鼠标仍可使用。 |
| 会话设置 | 在最近设备中选择目标并启用专属设置，即可从当前全局默认值复制鼠标、原生触控、游戏和画面偏好。关闭后恢复全局默认值。 |
| 视频设置 | 低/中/高、30/60/120/144 fps、帧率/画质/平衡。会话中的显式修改在被控端确认后保存。不支持高帧率的被控端以 60 fps 使用高帧率默认值。HarmonyOS 作为被控端时最高采集 60 FPS。支持能力协商、请求序号、旧 ACK 丢弃、拒绝回滚和 5 秒超时 |
| 网络诊断 | 视频/音频/数据/总流量、双向速率、丢包率、实际提交帧率/尺寸、画面延迟、平滑 RTT、P2P/TURN、SRTP；3 秒失效 |
| 多显示器、Ctrl+Alt+Del | 按远端显示器列表切换；SAS 仅在远端 Windows 服务报告可用时发送 |
| 剪贴板 | 用系统「粘贴」按钮载入本机文本或手动编辑，点击「发送文本」发往当前电脑（UTF-8 上限 128 KiB），再点「粘贴到远端」输入。支持手动复制收到的文本，退出会话时清空草稿和收到的文本 |
| 文件双向传输 | 远端目录浏览与多选下载、本机多选排队发送、逐项进度、发送失败重试和独立保存同名收件。与 Android 共用分块、ACK、乱序重组和超时清理逻辑。 |
| 系统画中画与后台保活 | VIDEO_LIVE PiP 与静音控制，后台数据传输任务及系统通知兜底；选择器期间抑制 PiP，系统拒绝后台时结束会话 |
| 公告 | 摘要每页 200、正文每页 20、已读/删除与修订、分页、刷新、12 秒超时、身份及服务器隔离、迟到应答过滤 |
| 版本提示 | 每会话检查远端版本；本机更新使用 `harmony-arm64`，无该发布项时明确显示无鸿蒙版本信息 |
| 远程预览 | 默认关闭、单独确认、下一次连接起每会话一张 640×360、私有缓存、不上传；关闭/撤回清除，异步任务不能恢复已撤回内容 |
| 关于和开源合规 | 实际包版本、离线许可证和组件清单、SHA-256 文档校验、源码版本与构建说明 |
| 手机/平板布局 | 900 vp 双栏断点、最近连接 1–4 列、主体最大 1200/720 vp、手机首页竖屏、会话/平板自动旋转、200 ms 页面/选项过渡 |
>>>>>>> upstream-v1.7.11-2-20261215

API khác nhau: HarmonyOS dùng Asset Store, OHAudio, ArkUI PiP và tác vụ nền, Android dùng Keystore, AAudio, Android PiP và dịch vụ tiền cảnh. Phím hệ thống dành riêng, chính sách nền, khả năng giải mã phần cứng tùy thiết bị.

## Giao diện di động

Vùng cuộn di động tường minh ẩn thanh cuộn phủ, gồm lớp trong/ngoài trang chủ, thiết lập/thông báo, tài liệu dài, hộp thoại, menu điều khiển, bàn phím ảo, ô bảng nhớ tạm; giữ chạm/lăn cũ, tránh thanh trượt che chữ/nút/phím. Vùng cuộn mới nên theo thiết lập này.

Trang chủ, thiết lập, hộp thoại, menu điều khiển lấy Android `MobileUi` làm chuẩn: nền xám trắng, hành động chính xanh, phân cấp chữ, biểu tượng nét, bo góc/bóng thống nhất. Trang chủ có thẻ kết nối, thiết bị gần đây, rỗng căn giữa; rộng dùng cột kết nối rộng cố định/danh sách thích ứng; thiết lập dùng thẻ nhóm, chọn phân đoạn, máy chủ nội tuyến; quyền riêng tư, giới thiệu, thông báo, giấy phép cùng điều hướng/danh sách.

Mật khẩu truy cập hiện bảng dưới ở điện thoại, giữa ở máy tính bảng; bàn phím nhập bật thì thu vùng dùng, giữ mật khẩu/công tắc lưu/nút kết nối, cửa sổ nhỏ cuộn được. Bảng chính sách giữ tiêu đề/hành động cấp quyền thấy, nội dung cuộn riêng. Xóa, rút lại, dọn, ngắt dùng hộp xác nhận thống nhất. Menu điều khiển có lưới biểu tượng, thiết lập hình, thống kê mạng căn chỉnh, bóng thương hiệu, bàn phím neo ở cuối màn hình và chuột ảo kéo được.

Kiểm tra UI đợt này dùng bản xem trước trạng thái ngoại tuyến tên gói riêng, không quyền mạng trên giả lập điện thoại/máy tính bảng API 26: trang chủ, thiết lập, xác nhận/hủy, hiện/ẩn mật khẩu/tránh bàn phím nhập, hộp thoại, bảng điều khiển. Thiết bị/truyền tải/kích thước trong xem trước là dữ liệu thử, không cơ sở nghiệm thu mạng. Biểu tượng/con trỏ vẽ theo mật độ, tránh tọa độ pixel SVG thu nhỏ trên màn hình mật độ cao.

## Kiểm chứng tự động

`tests/run.py --mobile` chạy kiểm thử mô hình ArkTS, bộ điều khiển, vòng đời nền tảng sản xuất: quyền riêng tư trước, gọi danh tính/mật khẩu, callback lặp/xuyên phiên, tuần tự tác vụ nền kết nối lại, PiP loại trùng/tắt tiếng, bảo vệ chọn tệp, nút độc lập hai ngón/chuột ảo, trả lời chất lượng đảo/số vòng lại, thống kê hết hạn, trực tuyến/thông báo phân trang đầy đủ.

Cũng chạy hồi quy giao thức gốc/ống video Android, truyền tệp chung, đầu vào/ghi màn hình HarmonyOS và wire chung. Mã chung tại `libs/controller/include`; header Android cũ giữ xuất tương thích để tránh lệch giao thức hai nền tảng.

`tests/verify_hap.py --mobile <hap>` kiểm loại phone/tablet, quyền tối thiểu, chế độ nền, ArkTS biên dịch, phụ thuộc thư viện ARM64, tài liệu giấy phép. Script biên dịch tự chạy.

## Nghiệm thu thiết bị

### Xác nhận bộ giải mã thực

Chẩn đoán giải mã xuất qua thẻ HiLog `CrossDeskDecoder`, không bị tắt nhật ký chung MiniRTC ảnh hưởng. Lọc thẻ trong HiLog DevEco hoặc chạy `hdc shell hilog -x -T CrossDeskDecoder`. `Decode request` ghi khả năng phần cứng định dạng hiện tại, `Decoder selected` ghi triển khai chọn/lý do về phần mềm; nên xác nhận bộ thực chạy thành công bằng `mode`, `name` của `First decoded frame`, không chỉ cấu hình tăng tốc/kết quả khởi tạo. `Decode summary` cuối phiên đếm riêng khung thành công phần cứng/phần mềm, nhận biết quay về giữa chừng. Chỉ ghi định dạng, bộ giải mã, kích thước, giai đoạn lỗi, số khung, không xác thực hay nội dung video.

Đo giả lập Mate 90 Pro API 26 ARM64 ngày 2026-10-15: phiên H.264 3840×2160 dùng OpenH264, phần mềm 2722 khung thành công, phần cứng 0; AV1 tổng hợp 640×360 dùng Dav1dAv1, phần mềm 1203, phần cứng 0. Cả hai `hardware_available=0`, lý do `no hardware capability`. Chỉ chứng minh đường giải mã giả lập hiện tại, không khả năng phần cứng máy thật.

### Tính năng đã bao phủ

Đã cài/chạy giả lập điện thoại (Mate 90 Pro), máy tính bảng (MatePad Pro 13) API 26 ARM64, kiểm chứng đồng ý lần đầu, đăng nhập, đồng bộ thông báo, thiết lập/hai cột. Trên điện thoại dùng bên gửi tổng hợp MiniRTC cùng phiên bản kiểm chứng hình H.264 / AV1 640×360, nhận PCM 48 kHz, trả chuột/bàn phím ảo, yêu cầu/trả chất lượng, chuyển hai màn hình, bảng nhớ tạm, nhận tệp và xuất/chọn hệ thống rồi gửi ngược khớp byte, xoay/khôi phục PiP nền. Đã phát hiện/sửa ID công khai ghi đè xác thực đăng nhập đủ, mất thông tin máy trước callback thành công, PiP che bộ chọn tệp sau về tiền cảnh; bổ sung hồi quy. Kiểm thử phía máy chủ không thay chạm/đa ngón, phím chuột ngoài, tuyến âm thanh, hiệu năng codec phần cứng, nền/PiP dài hạn trên máy thật; vẫn nên nghiệm thu máy thật API 20 và hệ thống hiện tại trước phát hành.

Có thể dùng `tests/mobile_synthetic_host.cpp` làm bên gửi thử tương tác: chỉ sinh sọc màu, PCM im lặng, màn hình ảo, tệp nhỏ, không ghi màn hình/nhập máy này. Tham số `<server> <port> [av1]`, danh tính ghi `fixture-login` trong thư mục làm việc, trạng thái ghi `fixture-status`, tự kết thúc sau 15 phút. Dùng thư mục thử riêng tư độc lập, xóa danh tính/nhật ký/tệp nhận sau thử. Fixture HarmonyOS biên dịch bằng `tests/build_mobile_fixture.py`; shell giả lập hạn chế có thể không tải được thư viện hệ thống, có thể liên kết MiniRTC trên máy phát triển chạy cùng nguồn.
