# Hướng dẫn sử dụng CrossDesk

[Về trang chủ dự án](../README.md) · [English](USER_GUIDE_EN.md)

Lần đầu sử dụng, hãy xem [tải xuống và cài đặt](../README.md#download) trước. Tài liệu này giới thiệu ứng dụng theo trình tự cài đặt, kết nối và thao tác hằng ngày; một số tính năng mới có thể chưa nằm trong gói đã phát hành, hãy xem thêm ghi chú phiên bản tương ứng.

[Cài đặt và quyền](#installation) · [Kết nối nhanh](#quick-start) · [Kết nối IP trực tiếp](#lan-direct) · [Thiết bị đáng tin cậy](#trusted-devices) · [DeskHub](#deskhub) · [Thao tác phiên](#session) · [Cài đặt và cập nhật](#settings) · [Cảm ứng trên di động](#mobile-input) · [iOS](#ios) · [Android](#android) · [HarmonyOS](#harmonyos) · [Windows không giám sát](#windows-service) · [Self-host](#self-hosting)

<a id="installation"></a>

## Thông tin cài đặt bổ sung và quyền hệ thống

<<<<<<< origin/mcp
Linux cung cấp hai gói có thể cài độc lập cho mỗi kiến trúc; **chọn một trong hai**:
=======
Windows 安装版会同时准备 Amyuni 虚拟显示驱动和标准版 VB-CABLE，已有驱动会直接复用。虚拟显示器只在无屏连接或隐私模式需要时接入。便携版在首次使用相应功能时准备驱动。

Linux 每个架构提供两个可独立安装的包，**选择其中一个**：
>>>>>>> a427a022

| Gói cài đặt | Tình huống phù hợp |
| --- | --- |
| `crossdesk-linux-<arch>-<version>.deb` (khuyên dùng) | Máy tính đã có môi trường desktop; không cài thêm Xfce hoặc Xvfb |
| `crossdesk-virtual-desktop-xfce-linux-<arch>-<version>.deb` | Máy chủ cần tạo màn hình độc lập; APT cài thêm **Xfce, Xvfb và công cụ phiên D-Bus** |

Ví dụ cài bản thường (thay tên tệp bằng tên thực tế đã tải, với arm64 chọn kiến trúc tương ứng):

```bash
sudo apt install "./crossdesk-linux-amd64-<version>.deb"
```

Nếu cần bản màn hình ảo, thay bằng cách cài:

```bash
sudo apt install "./crossdesk-virtual-desktop-xfce-linux-amd64-<version>.deb"
```

Hai gói chứa cùng một chương trình đầy đủ, thay thế lẫn nhau và giữ cấu hình người dùng; bản thường cũng tạo được màn hình ảo sau khi bạn tự bổ sung phụ thuộc. Cài bản màn hình ảo không tự khởi động phiên hay đổi màn hình mặc định; xem cách khởi động trong [chạy Linux headless](HEADLESS.md). Nút tải xuống khi cập nhật ứng dụng chọn đúng loại gói đã cài. Nâng cấp phiên bản hiện có không tự xóa Xfce đã cài trước đó.

<<<<<<< origin/mcp
**Lần chạy đầu trên macOS:** Theo lời nhắc của ứng dụng, cấp cho CrossDesk quyền **Ghi màn hình** (hệ thống mới có thể hiển thị là “Ghi màn hình và âm thanh hệ thống”) và **Trợ năng** trong “Cài đặt hệ thống → Quyền riêng tư & Bảo mật”, rồi mở lại ứng dụng theo lời nhắc hệ thống. Quyền thứ nhất dùng để ghi hình màn hình, quyền thứ hai dùng cho nhập liệu bàn phím và chuột từ xa.
=======
**Linux NVIDIA 硬件加速：** amd64 预编译包的 NVIDIA 编解码路径需要兼容的显卡、驱动及其运行库（`libcuda.so.1`、`libnvidia-encode.so.1`、`libnvcuvid.so.1`），不需要安装完整的 `nvidia-cuda-toolkit` 开发工具链。请通过发行版或显卡厂商提供的方式安装匹配的驱动运行库；具体包名随发行版和驱动版本而异。新版安装包不再推荐安装 CUDA Toolkit，但不会自动移除此前已安装的组件。

**macOS 首次运行：** 按应用提示，在“系统设置 → 隐私与安全性”中授予 CrossDesk **屏幕录制**（新系统可能显示为“屏幕与系统音频录制”）及 **辅助功能**权限，再按系统提示重新打开应用。前者用于捕获桌面，后者用于远程键鼠输入。
>>>>>>> a427a022

Để xem trạng thái cấp quyền ngay trong CrossDesk, mở **Cài đặt → Chung → Bảo vệ quyền riêng tư → Quản lý quyền hệ thống**. Nếu sau khi nâng cấp vẫn bị màn hình đen hoặc không thao tác được bàn phím và chuột, xem [sửa quyền macOS](FAQ.md#macos-đã-kết-nối-nhưng-màn-hình-đen-hoặc-không-thao-tác-được-bàn-phím-và-chuột).

**Cập nhật và gỡ cài trên macOS:** Từ v1.7.7-7, bộ cài PKG cài thêm một helper cập nhật chạy nền, nhờ đó các lần cập nhật trong ứng dụng không hỏi mật khẩu quản trị viên nữa; chỉ hỏi một lần khi bản đang cài là v1.7.7-6 trở về trước, hoặc khi helper đã bị ứng dụng dọn dẹp như Mole gỡ; lần cài đó cài lại helper. macOS hiện thông báo “Background Items Added”, và helper nằm trong “Cài đặt hệ thống → Cài đặt chung → Mục đăng nhập” (Login Items), phần **Cho phép trong nền** (Allow in the Background), dưới tên CrossDesk. Tắt mục này thì mọi lần cập nhật đều hỏi mật khẩu cho tới khi bạn bật lại. Để gỡ CrossDesk hoàn toàn, chạy trong Terminal:

```bash
sudo /Library/PrivilegedHelperTools/cn.crossdesk.app.uninstall
```

Lệnh này thoát CrossDesk nếu đang chạy, rồi gỡ ứng dụng, helper cập nhật, mục tự khởi động cùng hệ thống của mọi người dùng và cuối cùng là chính trình gỡ cài; cài đặt trong thư mục người dùng được giữ lại. Nếu macOS chặn Terminal xóa ứng dụng, hãy cho phép Terminal trong “Cài đặt hệ thống → Quyền riêng tư & Bảo mật → Quản lý ứng dụng” (App Management), hoặc kéo CrossDesk.app vào Thùng rác, rồi chạy lại lệnh. Nếu chỉ kéo CrossDesk.app vào Thùng rác, helper cập nhật tự gỡ chính nó trong vòng khoảng một phút (trừ khi bạn đã tắt helper trong Mục đăng nhập), còn mục tự khởi động và trình gỡ cài vẫn ở lại; chạy lệnh trên, kể cả sau khi đã kéo ứng dụng vào Thùng rác, để gỡ hết.

你也可以在这个弹窗查看内置虚拟麦克风的安装状态。[查看麦克风设置步骤](#macos-virtual-microphone)

<a id="quick-start"></a>

## Kết nối nhanh

### Kết nối từ máy tính khác bằng ID thiết bị

<<<<<<< origin/mcp
1. **Chuẩn bị máy tính được điều khiển.** Cài đặt và chạy CrossDesk, chuyển sang chế độ kết nối ID, chờ phía dưới hiển thị “Đã kết nối máy chủ”. Xem **ID máy này** và **Mật khẩu** trong “Màn hình máy này” bên trái rồi cung cấp cho máy điều khiển.
2. **Nhập ID máy từ xa.** Tại “Máy tính từ xa → ID máy từ xa” bên phải máy điều khiển, nhập **ID gồm 9 chữ số** của máy được điều khiển, nhấn **Kết nối**.
3. **Hoàn tất xác minh mật khẩu.** Nhập mật khẩu kết nối hiện tại của máy được điều khiển theo hộp thoại, xác nhận rồi chờ hình ảnh từ xa xuất hiện. Khi cần lưu mật khẩu, chọn “Nhớ mật khẩu”.
4. **Kết nối lại.** Thiết bị đã kết nối thành công xuất hiện trong “Kết nối gần đây”, bạn có thể kết nối lại qua thẻ. Nhấn menu “…” ở góc trên bên phải thẻ để sửa tên gợi nhớ, đổi nhóm hoặc xóa lịch sử; nút góc dưới bên phải dùng để kết nối / ngắt kết nối; bên phải tiêu đề có thể lọc thiết bị theo nhóm.
=======
1. **准备被控电脑。** 安装并运行 CrossDesk，切换至 ID 连接模式，等待底部显示“已连接服务器”。在左侧“本桌面”查看 **本机 ID** 和 **密码**，提供给控制端。
2. **输入对端 ID。** 在控制端右侧“远程桌面 → 对端 ID”输入被控电脑的 **9 位 ID**，点击 **连接**。
3. **完成密码验证。** 按弹窗输入被控电脑当前的连接密码，确认后等待远程画面出现。需要保存密码时勾选“记住密码”。
4. **查看近期连接。** 标题旁可切换 **主控记录** 和 **被控记录**。默认打开主控记录，可重连、修改别名、管理分组或删除设备。切到被控记录可查看成功连接过本机的主控端标识和最近连接时间，IP 直连显示来源 IP。同一来源再次连接会更新这张卡片，可通过“…”菜单修改别名或删除记录。

桌面控制端把记住的连接密码保存在当前系统用户的凭据库中。升级后，打开对应服务器的近期连接时，CrossDesk 会逐台迁移旧缓存中的密码。写入并回读校验成功后才清除旧密文。凭据库暂时不可用时会保留旧记录，下次加载时重试。迁移后回退到旧版本，可能需要重新输入连接密码。锁屏密码仍需在解锁弹窗中单独选择保存。

在 macOS 上，首次打开主窗口时，CrossDesk 会为当前用户准备一个共享钥匙串项目 `CrossDesk Saved Passwords`。如果 macOS 请求访问，选择“始终允许”，之后保存连接密码、锁屏密码或添加设备都可复用这次授权。仅在菜单栏运行时会等到主窗口打开。签名身份变化后，系统可能再次要求授权。

旧正式版缓存中的连接密码会直接迁入共享项目。使用过逐设备钥匙串开发版的用户，首次打开主窗口时会自动迁移当前服务器中可读取的旧连接密码。受独立权限保护的旧项目会保留到手动连接该设备时，再由 macOS 请求访问。

在**主控记录 → 设备卡片「…」**中选择**修改连接密码**或**修改锁屏密码**，输入新密码并保存。这里更新控制端记住的密码。远端系统账号尚未绑定时，首次连接到锁屏界面需确认使用已填写的密码；勾选**下次直接登录**后，验证成功即可绑定该账号。
>>>>>>> a427a022

Nút mắt bên cạnh mật khẩu máy này dùng để hiện / ẩn mật khẩu, nút làm mới tạo mật khẩu ngẫu nhiên mới, nút bút chì cho phép đổi thủ công. Mật khẩu thống nhất là **6 chữ số hoặc chữ cái tiếng Anh**. Khi đổi hoặc làm mới, cần giữ kết nối máy chủ; chờ đổi thành công và ứng dụng kết nối lại rồi mới sao chép mật khẩu hiện tại. Máy điều khiển đã lưu mật khẩu cũ cần nhập lại.

<a id="lan-direct"></a>

### Kết nối IP trực tiếp qua mạng LAN

Ứng dụng máy tính thông thường trên Windows, macOS, Linux có thể khởi tạo hoặc nhận kết nối IP trực tiếp. Điện thoại hoặc máy tính bảng Android, iOS và HarmonyOS có thể khởi tạo kết nối. Địa chỉ IPv4 hoặc IPv6 của máy điều khiển và máy tính cần truy cập được nhau; kết nối vẫn thiết lập được khi không có Internet.

**Kết nối từ điện thoại hoặc máy tính bảng.** Trên máy tính, bật IP trực tiếp và sao chép địa chỉ đang hiển thị. Trên màn hình chính của ứng dụng di động, dán địa chỉ vào ô **ID thiết bị, IP hoặc tên miền**, nhấn **Kết nối**, rồi nhập **Mật khẩu kết nối IP trực tiếp** của máy tính. Lần đầu iOS hỏi quyền truy cập mạng cục bộ, hãy chọn cho phép.

<<<<<<< origin/mcp
1. **Bật và chuyển chế độ.** Trên ứng dụng máy tính, bật **kết nối IP trực tiếp** trong **Cài đặt → Chung → Kết nối mạng** rồi lưu (mặc định bật), sau đó dùng nút góc trên bên trái cửa sổ chính để chuyển sang **Chế độ kết nối IP**.
2. **Lấy địa chỉ bên kia.** Máy được điều khiển xem địa chỉ trong “IP / cổng máy này”; nút sao chép sẽ sao chép đầy đủ `IP:cổng`. Khi có nhiều địa chỉ, chọn địa chỉ mà máy điều khiển truy cập được.
3. **Kết nối và xác minh.** Máy điều khiển nhập ví dụ `192.168.1.20:52888` hoặc `[2001:db8::20]:52888` trong “IP hoặc tên miền máy từ xa”, nhấn “Kết nối”, rồi nhập mật khẩu sáu ký tự của máy được điều khiển trong chế độ này. Nếu bỏ cổng, dùng **52888**. Cũng có thể nhập `home.example.net` hoặc `home.example.net:55001`. Tên DDNS IPv6 công cộng chỉ có bản ghi AAAA có thể nhập trực tiếp; tường lửa công cộng cần mở cổng TCP dùng để thương lượng và đường UDP thực tế được dùng. Trong cùng mạng LAN, có thể nhập tên mà máy được điều khiển công bố, ví dụ `mini.local`. Máy điều khiển Windows và Linux hỗ trợ tìm các tên này qua multicast trong mạng LAN.
4. **Lưu và kết nối lại.** Bạn có thể chọn “Nhớ mật khẩu” trong hộp thoại mật khẩu. Trên máy tính, kết nối gần đây hiển thị riêng theo chế độ ID / IP; không chọn vẫn lưu lịch sử thiết bị, nhưng lần sau cần nhập lại mật khẩu. Bạn có thể kết nối lại, sửa tên gợi nhớ hoặc xóa lịch sử từ thẻ.
=======
1. **选择连接模式。** 在 **设置 → 常规 → 网络连接** 中选择 **仅 IP 直连** 或 **ID/IP 双模式** 并保存。双模式下可用主窗口左上角按钮切换到 IP 直连。
2. **获取对方地址。** 被控端在“本机 IP / 端口”查看地址，复制按钮会复制完整的 `IP:端口`。有多个地址时，选择控制端能够访问的地址。
3. **连接并验证。** 控制端在“远端 IP 或域名”输入例如 `192.168.1.20:52888` 或 `[2001:db8::20]:52888`，点击“连接”，再输入被控端此模式下的六位密码。省略端口时使用 **52888**。也可输入 `home.example.net` 或 `home.example.net:55001`。仅有 AAAA 记录的公网 IPv6 DDNS 名称可以直接输入，公网防火墙需放行协商 TCP 端口和实际使用的 UDP 路径。在同一局域网中，可输入被控端发布的名称，例如 `mini.local`。Windows 和 Linux 桌面控制端支持通过局域网组播查找此类名称。
4. **保存与重连。** 密码弹窗可勾选“记住密码”。桌面端近期连接按 ID / IP 模式分别显示；不勾选也会保存设备记录，下次连接需重新输入密码。可从卡片重连、修改别名或删除记录。
>>>>>>> a427a022

Khi dùng tên miền, kết nối gần đây giữ lại tên miền và cổng. Khi lưu mật khẩu, ứng dụng cũng lưu fingerprint khóa công khai TLS của máy được điều khiển. Khi tên miền phân giải sang IP mới, ứng dụng vẫn dùng cùng mục lịch sử; nếu khóa công khai thay đổi, hãy đối chiếu fingerprint trước rồi mới tự nhập mật khẩu. Trên máy được điều khiển, chạy `openssl x509 -in certificate.pem -noout -pubkey | openssl pkey -pubin -outform DER | openssl dgst -sha256` trong thư mục cấu hình kết nối trực tiếp để đối chiếu fingerprint.

<p align="center">
  <img src="images/desktop-lan-password-zh.png" width="720" alt="Hộp thoại mật khẩu IP trực tiếp và tùy chọn nhớ mật khẩu, nền là thiết bị LAN minh họa" />
</p>

**Địa chỉ và cổng:** Nhấn “Đổi IP” để chọn địa chỉ hiển thị và chia sẻ, nhấn “Đổi cổng” để sửa cổng của IP đó. Mặc định mọi giao diện dùng chung một cổng; sau khi tắt “Lắng nghe trên tất cả interface mạng”, chương trình đồng thời lắng nghe IPv4 và IPv6 trên các card mạng vật lý khả dụng, lưu cổng riêng cho từng IP. Đổi địa chỉ hiển thị không vô hiệu hóa địa chỉ khác. Khi cấp cổng lần đầu cho một IP, ưu tiên dùng **52888**; nếu đã bị chiếm, tự cấp và lưu cổng khả dụng. Nếu cổng đã cấu hình bị xung đột, chương trình thông báo và bạn cần đổi thủ công. Phạm vi cổng là **1–65535**; đổi thất bại giữ cài đặt cũ; bên kết nối cần dùng cổng thực tế hiển thị trên giao diện. Tường lửa LAN cần cho phép kết nối thương lượng TCP và lưu lượng điều khiển từ xa UDP của CrossDesk.

**Máy được điều khiển chạy trong Docker bridge.** Trong container của máy được điều khiển, đặt `MINIRTC_DIRECT_UDP_PORT_RANGE=47570-47601` rồi khởi động CrossDesk với biến môi trường đó. Giả sử giao diện hiển thị cổng TCP `52888`, tham số publish Docker tương ứng là `-p 21118:52888/tcp -p 47570-47601:47570-47601/udp`. Máy điều khiển kết nối tới `HOST_IP:21118`, trong đó `HOST_IP` là IP của máy chủ chạy Docker. Tường lửa cần cho phép máy điều khiển truy cập các cổng này, và cả hai bên đều phải dùng phiên bản có hỗ trợ chuyển đổi địa chỉ của Docker.

Phạm vi UDP bao gồm cả cổng đầu và cổng cuối; mỗi cổng UDP bên trong và bên ngoài container phải có cùng số hiệu. Cũng có thể điền một cổng duy nhất; khi kết nối lại cần chờ phiên trước giải phóng cổng đó. Hãy dành nhiều cổng UDP khi có nhiều kết nối đồng thời hoặc cần kết nối lại nhanh. Nếu không đặt biến này, hệ thống tự cấp cổng động; khi cấu hình không hợp lệ hoặc hết cổng, kết nối IP trực tiếp đến lần đó sẽ thất bại.

**Lắng nghe tất cả interface mạng:** Mặc định bật, có thể truy cập qua địa chỉ mạng dây, Wi-Fi, VPN hoặc card mạng ảo, dùng chung một cổng. Đổi cổng của bất kỳ địa chỉ nào cũng đổi cổng dùng chung; tắt tùy chọn sẽ khôi phục cổng riêng cho IP từng card mạng vật lý. Sau khi thay đổi cần lưu. Hãy chia sẻ địa chỉ thực tế trong giao diện, không nhập `0.0.0.0` hay `::`. Hai đầu VPN vẫn cần cho phép TCP và UDP liên lạc; không hỗ trợ kết nối địa chỉ loopback của máy này và không tự xuyên qua bộ định tuyến Internet.

**Địa chỉ IPv6:** Khi không kèm cổng, có thể nhập `2001:db8::20`; khi chỉ định cổng, dùng `[2001:db8::20]:52888`. Địa chỉ link-local còn cần phạm vi của card mạng máy điều khiển, ví dụ `[fe80::1234%14]:52888` hoặc `%en0` nếu hệ thống hỗ trợ. Chỉ số phạm vi sao chép từ máy được điều khiển có thể khác; khi kết nối cần thay bằng số hoặc tên card mạng mà máy điều khiển dùng để truy cập mạng đó.

**Mật khẩu:** IP trực tiếp dùng mật khẩu riêng gồm **6 chữ cái tiếng Anh hoặc chữ số, phân biệt hoa thường**. Nếu chưa đặt sẽ tự tạo; nút mắt, làm mới và bút chì lần lượt dùng để hiện / ẩn, tạo ngẫu nhiên và tùy chỉnh. Đổi thành công có hiệu lực ngay, không cần khởi động lại hay kết nối máy chủ. Máy điều khiển đã lưu mật khẩu cũ cần nhập lại.

<<<<<<< origin/mcp
**Chế độ và công tắc:** Chuyển chế độ được lưu và dùng tiếp ở lần khởi động sau. Chuyển lại chế độ ID chỉ đổi giao diện kết nối và lịch sử gần đây; lắng nghe IP vẫn chạy. Khi cần dừng IP trực tiếp, bỏ chọn “Bật kết nối IP” trong cài đặt rồi lưu: chương trình ngắt các phiên IP trực tiếp hiện có, giải phóng cổng lắng nghe, về chế độ ID và ẩn nút chế độ; các phiên ID hiện có tiếp tục chạy, mật khẩu IP, cổng và lịch sử gần đây được giữ. Bật lại sẽ dùng tiếp các cài đặt này.
=======
**仅 ID 连接** 会断开 IP 会话并释放监听端口。切回 **ID/IP 双模式** 会沿用原有直连密码和端口。双模式下，主窗口左上角按钮用于切换连接入口。

**仅 IP 直连** 会断开已有的 ID 会话并停止官方和自建服务器的 ID 信令。IP 会话继续使用直连密码和已配置的可信设备规则。选择其他模式可恢复 ID 连接。

- **Windows** 上的纯内网电脑可在安装版中选择 **仅 IP 直连**，勾选 **开机自启** 并保存。重启后，可用局域网地址、端口和直连密码连接 Windows 登录界面。已有常驻宿主时，切换后等主窗口确认模式已生效。
- **Linux：** 图形桌面的异常退出守护进程重启同一配置，设置仍生效。以终端无头模式运行同一启用配置时会退出而不是回退到 ID；使用独立用户或不同 XDG 目录的配置不受影响。
- **此设置不是网络防火墙。** ID 密码变更、设备在线查询和公告依赖信令，在此模式下不可用；IP 密码和可信设备认证在本机处理。独立的应用版本检查及打开网页等操作仍可联网。
>>>>>>> a427a022

### Kết nối từ trình duyệt

1. Giữ CrossDesk chạy trên máy tính được điều khiển và xác nhận đã kết nối máy chủ.
2. Mở [ứng dụng Web](https://web.crossdesk.cn/), nhập **ID thiết bị từ xa** và **Mật khẩu**, nhấn “Kết nối”.
3. Sau khi kết nối, dùng các điều khiển màn hình, chế độ chuột và bàn phím trên trang để thao tác máy từ xa; điện thoại và máy tính bảng cũng có thể truy cập qua trình duyệt.

Nếu dùng máy chủ tự triển khai, cần cho máy điều khiển và máy được điều khiển kết nối cùng dịch vụ; xem cấu hình triển khai Web trong [CrossDesk Web Client](https://github.com/kunkundi/crossdesk-web-client).

<p align="center">
  <img src="images/web-client.png" width="800" alt="Trang kết nối chính của ứng dụng Web" />
</p>

<a id="deskhub"></a>

## DeskHub: xem và điều khiển tập trung nhiều thiết bị

Nhấn **DeskHub** ở góc trên bên trái cửa sổ chính để mở cửa sổ riêng; cửa sổ kết nối vẫn có thể dùng cho kết nối từ xa thông thường và cài đặt toàn cục. DeskHub lưu thành viên thiết bị, nhóm, thứ tự và bố cục cửa sổ; sau khi khởi động lại, cần kết nối thiết bị thủ công.

1. **Thêm thiết bị.** Nhấn **Thêm → Thêm bằng ID thiết bị**, nhập ID, mật khẩu và nhóm tùy chọn, nhấn “Thêm và kết nối”; chỉ lưu thông tin xác thực khi chọn “Nhớ mật khẩu”. Khi dùng kết nối IP trực tiếp, chọn **Thêm → Thêm bằng IP**, trong cùng hộp thoại điền địa chỉ IP hoặc tên miền (có thể kèm cổng), **Mật khẩu kết nối IP trực tiếp** 6 ký tự của máy được điều khiển và nhóm tùy chọn, rồi nhấn “Thêm và kết nối”. Bạn cũng có thể chọn **Thêm từ kết nối gần đây**, chọn nhiều bản ghi hiện có rồi nhập vào; sau đó dùng “Chọn → Kết nối” để kết nối.
2. **Xem và sắp xếp.** Chuyển từ “Tất cả thiết bị” sang nhóm chỉ định; kéo đường phân cách lưới để điều chỉnh đồng loạt kích thước hình ảnh, kéo thiết bị lên thiết bị khác để đổi vị trí. Chế độ thu gọn ẩn tên và thanh công cụ quản lý; toàn màn hình mở rộng vùng xem; lật trang vẫn giữ kết nối.
3. **Phóng to và điều khiển.** Nhấn hình ảnh thiết bị để vào chế độ xem phóng to chỉ xem; hình thu nhỏ phía trên cho phép chuyển thiết bị, kéo thanh phân cách giữa để điều chỉnh vùng trên và dưới. Chỉ gửi bàn phím và chuột sau khi nhấn **Tiếp quản điều khiển**; nhấn “Nhả điều khiển” hoặc **Ctrl / ⌘ + Shift + Esc** để nhả. Chuyển thiết bị hoặc cửa sổ mất tiêu điểm cũng nhả điều khiển.
4. **Thao tác hàng loạt.** Nhấn **Chọn**, chọn thiết bị hoặc “Chọn tất cả” để kết nối, ngắt kết nối, hoặc vào “Thêm” để tắt / bật tiếng, gửi tệp. “Chọn tất cả” bao phủ mọi trang của nhóm hiện tại; đổi nhóm xóa lựa chọn.

<p align="center">
  <img src="images/desktop-deskhub-focus-zh.png" width="960" alt="Chế độ phóng to DeskHub: hình thu nhỏ thiết bị phía trên, hình ảnh chính phía dưới, nút chỉ xem, bật điều khiển nhóm và tiếp quản điều khiển; hình ảnh minh họa" />
</p>

**Điều khiển nhóm:** Trong chế độ phóng to, nhấn “Bật điều khiển nhóm” để đồng bộ thao tác bàn phím và chuột của thiết bị hiện tại đến **tất cả thiết bị đã kết nối**, kể cả nhóm khác, trang khác và kết nối không hiển thị trong bức tường; phạm vi không bị giới hạn bởi lựa chọn hàng loạt. Các thiết bị nhận cùng tọa độ và phím; không điều chỉnh tỷ lệ riêng khi kích thước màn hình khác nhau. Nhả điều khiển đồng thời kết thúc điều khiển nhóm.

Kết nối DeskHub mặc định tắt tiếng; khi cần âm thanh, bật qua “Chọn → Thêm → Bật tiếng”. **Trạng thái mạng** phía dưới cho phép xem kết nối trực tiếp / relay, trạng thái mã hóa, tốc độ truyền nhận, độ trễ video, tỷ lệ mất gói, độ phân giải và tốc độ khung hình của tất cả thiết bị đã kết nối. Khi cần bộ công cụ đầy đủ cho một phiên như chuyển màn hình, chế độ riêng tư, bạn có thể nhấn thiết bị đã kết nối trong “Kết nối gần đây” của cửa sổ chính để mở cửa sổ phiên riêng.

**Đóng DeskHub sẽ ngắt toàn bộ kết nối thiết bị từ xa và đóng các cửa sổ phiên riêng dùng chung kết nối; thu nhỏ không ngắt kết nối.** Nhóm, trang và phạm vi lựa chọn không giới hạn phạm vi ngắt khi đóng. Xem thêm thao tác, chiến lược xem trước và tương thích phiên bản trong [tài liệu DeskHub](deskhub.md).

<a id="session"></a>

## Thao tác thường dùng trong phiên

Mỗi kết nối từ xa có cửa sổ điều khiển riêng, bạn có thể xem nhiều thiết bị cùng lúc. Lần đầu kết nối đến một thiết bị, cửa sổ dùng kích thước mặc định. Khi kết nối lại, cửa sổ trở về kích thước cửa sổ thường lần gần nhất trước khi đóng của thiết bị đó. Chuyển cửa sổ là chuyển đích điều khiển bàn phím và chuột. Đóng cửa sổ của một kết nối thường sẽ ngắt thiết bị đó, các kết nối khác vẫn chạy. Nếu DeskHub vẫn đang dùng thiết bị, đóng cửa sổ riêng vẫn giữ hình xem trước trong DeskHub. Nhấn nút mở rộng để mở thanh điều khiển đang thu gọn. Di chuột lên biểu tượng để xem gợi ý.

| Mục | Công dụng |
| --- | --- |
<<<<<<< origin/mcp
| Màn hình | Chuyển màn hình từ xa |
| Bàn phím | Gửi tổ hợp phím; `Ctrl+Alt+Del` của Windows phụ thuộc dịch vụ từ xa |
| Chuột | Điều khiển / nhả chuột từ xa |
| Loa | Phát âm thanh / tắt tiếng |
| Thư mục | Mở cửa sổ duyệt tệp hai khung, duyệt thư mục máy này và máy từ xa, truyền tệp và thư mục hai chiều |
| Cài đặt hình ảnh | Điều chỉnh chất lượng hình ảnh, tốc độ khung hình ghi hình, độ phân giải từ xa được hỗ trợ và tùy chọn hình ảnh trong phiên hiện tại |
| Trạng thái mạng | Xem lưu lượng, tỷ lệ mất gói, tốc độ khung hình, độ phân giải, trực tiếp / relay, trạng thái mã hóa, bộ mã hóa máy được điều khiển và bộ giải mã máy điều khiển |
| Chế độ riêng tư | Bật hoặc tắt chế độ riêng tư của máy tính được điều khiển; di chuột để xem trạng thái hiện tại và thao tác khả dụng |
| Toàn màn hình | Vào / thoát toàn màn hình |
| Ngắt kết nối | Kết thúc phiên từ xa hiện tại |

Khi có máy điều khiển kết nối, máy tính được điều khiển hiển thị **Đang được điều khiển** và số thiết bị đang kết nối ở bên trái menu **☰** góc trên bên phải cửa sổ chính. Nhấn **Đang được điều khiển** để mở danh sách thiết bị, chọn một máy điều khiển để gửi tệp hoặc ngắt kết nối. Nhấn ra ngoài bảng hoặc nhấn Esc để thu gọn danh sách.

Ứng dụng máy tính có thể đồng bộ clipboard văn bản. Bạn có thể đổi nơi nhận tệp trong “Cài đặt → Chung → Đường dẫn lưu tệp”. Đóng cửa sổ chính sẽ ẩn cửa sổ và giữ chương trình chạy; để thoát hoàn toàn, dùng mục thoát trong khay hệ thống hoặc thanh menu.
=======
| 标题栏的显示器标签 | 点击标签切换远端显示器。点击标签右侧的分离按钮，将该屏幕移到独立窗口。主窗口保留至少一个屏幕，关闭独立窗口可恢复标签。在独立窗口内点击、拖动、滚动和输入文字即可控制对应屏幕。会话开启仅观看模式时，所有窗口均仅供观看。 |
| 仅观看 | 点击会话控制栏中带眼睛的显示器图标开启仅观看。按钮高亮时表示已开启，再点一次即可恢复控制。观看时可继续听声音、切换显示器和调整画质 |
| 扬声器 | 播放声音 / 静音 |
| 麦克风 | 将控制端的默认麦克风送入被控端应用，见[麦克风透传](#microphone-forwarding) |
| 文件夹 | 打开双栏文件浏览窗口，浏览本机和远端目录，双向传输文件与文件夹 |
| 游戏模式 | 点击手柄图标开启，把鼠标移入远端画面即可连续转动视角。在控制栏再次点击手柄可取消，游戏中按 **Esc** 或切换窗口即可退出。被控端支持相对鼠标时显示此选项 |
| 画面设置 | 在当前会话中调整画面质量、采集帧率、受支持的远端分辨率与画面偏好 |
| 网络状态 | 查看流量、丢包率、帧率、分辨率、直连 / 中继、加密状态，以及被控端编码器和控制端解码器 |
| 隐私屏 | 开启或关闭被控电脑的隐私屏；悬停查看当前状态与可用操作 |
| 全屏 | 在当前会话窗口切换全屏。macOS 按 `Globe+F`，Windows 按 `Ctrl+Alt+F`。仅查看时也可使用。Windows 远控时 Ctrl、Alt 照常透传，F 由本地处理。 |
| 断开连接 | 结束当前远程会话 |

**实体键盘与本机快捷键。** 先点击远端画面并保持会话窗口在前台。Windows、已获辅助功能权限的 macOS，以及已获键盘拦截权限的鸿蒙 PC，可以在捕获启用时拦截并转发标准 `F1–F12`、导航键和系统交给应用的组合键。Mac 顶行处于亮度、音量等模式时，按住 `Fn` 或地球仪键再按对应键，才能发出标准功能键。Linux 的 X11 捕获不独占键盘，Wayland 只接收桌面交给窗口的事件，`Super`、`Alt+Tab` 等可能仍在本机生效。

macOS 会将全屏会话移到独立的空间。用触控板三指左右滑动可切回普通桌面，再滑回来继续会话。

**设置 → 常规 → 界面 → 沉浸式全屏** 默认开启。全屏远控时，本机菜单栏和 Dock 保持隐藏，会话控制栏默认位于底部。如需切换显示器或打开独立屏幕窗口，请先退出沉浸式全屏，再使用标题栏的显示器标签。如需与本机应用并排分屏，请关闭沉浸式开关并保存。已全屏的会话需先退出全屏，再通过绿色窗口按钮选择分屏。下次进入全屏时，菜单栏和 Dock 也会恢复系统原有行为。

开启仅观看时，当前会话会释放已按下的键和鼠标按钮、停止麦克风透传，并暂停剪贴板同步。恢复控制后可以重新开启麦克风、发起文件传输或更改远端分辨率。

远程控制端连接时，被控电脑会在主窗口右上角的 **☰** 菜单左侧显示 **被控中** 和连接设备数。点击 **被控中** 可向下展开设备列表，选择控制端发送文件或断开连接。点击面板外或按 Esc 可收起列表。

桌面端默认双向同步文本和文件剪贴板。“设置 → 常规 → 隐私保护 → 剪贴板同步”是本机所有连接的总开关。总开关开启时，可在串流窗口的控制栏单独开启或关闭当前设备的同步，重连时会沿用该设备的选择。关闭某台设备的同步会撤销该设备待粘贴的文件。重新开启后，从下一次复制开始同步，无需重连。接收文件的位置可在“设置 → 常规 → 文件保存路径”调整。关闭主窗口会隐藏窗口并保持程序运行；需要完全退出时使用系统托盘或菜单栏中的退出入口。
>>>>>>> a427a022

Ứng dụng máy tính Windows, macOS và Linux hỗ trợ sao chép dán tệp hai chiều; cả hai bên đều cần phiên bản hỗ trợ dán theo yêu cầu. Sao chép tệp trong trình quản lý tệp hệ thống rồi chuyển về cửa sổ điều khiển từ xa hiện tại chỉ đồng bộ danh sách tệp; chỉ bắt đầu truyền khi dán ở đầu kia (menu chuột phải hoặc phím tắt: Windows/Linux dùng `Ctrl+V`, macOS Finder dùng `⌘V`). Góc dưới bên phải bên nhận hiển thị tiến độ nhận lô tệp này; khi hoàn tất, thao tác dán tự tiếp tục, không cần dán lại. Bạn cũng có thể sao chép tệp ở máy từ xa rồi về máy này để dán, không cần mở cửa sổ truyền tệp.

Mỗi lần sao chép tối đa 128 tệp thông thường; với thư mục, hãy dùng truyền tệp hai khung. Truyền qua clipboard được xử lý như sao chép, không xóa tệp nguồn; bên nhận có thể hủy cả lô. Thông báo tiến độ tự thu gọn sau khi hoàn tất hoặc hủy; bên gửi không mở hộp tiến độ gửi tệp. Hãy giữ kết nối và CrossDesk trên cả hai bên chạy cho đến khi dán xong. Bộ nhớ đệm tải xuống được dọn khi thay clipboard, ngắt kết nối hoặc thoát; dán lại cùng lô tệp có thể dùng bộ nhớ đệm. Sao chép lại văn bản hoặc tệp làm danh sách cũ mất hiệu lực, lô cũ không ghi đè clipboard mới. Phiên nền và xem trước DeskHub không nhận các tệp được sao chép trên máy này.

Bên nhận Linux tương thích FUSE 2 và FUSE 3, dùng thư viện thời gian chạy và công cụ mount hiện có của hệ thống để cung cấp tệp đọc theo yêu cầu. Khi chạy, thử FUSE 3 trước (`libfuse3.so.3` hoặc `libfuse3.so.4`), nếu không khả dụng thì thử FUSE 2 (`libfuse.so.2`). Người dùng hiện tại vẫn cần truy cập được `/dev/fuse` và mount hệ thống tệp FUSE.

Gói Debian khai báo phụ thuộc chọn một trong hai: `fuse3 (>= 3.2) | fuse (>= 2.9)`. Khi cài qua APT hoặc nâng cấp trong ứng dụng, có sẵn bất kỳ phiên bản nào đều đáp ứng phụ thuộc, không bắt buộc thay bằng phiên bản kia; nếu chưa có cả hai, trình quản lý gói cài FUSE 3 và thư viện thời gian chạy của nó. Nâng cấp trong ứng dụng giữ biện pháp bảo vệ không cho tự xóa gói. Dùng trực tiếp `dpkg -i` không tải phụ thuộc còn thiếu; nên dùng `sudo apt install ./ten-goi-cai-dat.deb`.

Nếu môi trường triển khai thủ công thiếu FUSE, hoặc container hay quyền hệ thống ngăn mount, bên nhận nhắc kiểm tra cài đặt FUSE và quyền mount, bạn vẫn có thể dùng cửa sổ truyền tệp; điều khiển từ xa, clipboard văn bản và sao chép tệp đến thiết bị khác không chịu giới hạn này.

Trên macOS, dùng Finder để dán vào thư mục cục bộ; tệp trùng tên được giữ lại và tệp mới được lưu bằng tên có số thứ tự.

Thanh tác vụ Windows hiển thị cửa sổ chính và cửa sổ điều khiển từ xa thành các nhóm riêng, cho phép chuyển và thu nhỏ riêng. Sau khi đóng cửa sổ chính, cửa sổ điều khiển từ xa và kết nối vẫn được giữ; khi cần cửa sổ chính, mở lại từ khay hệ thống. Biểu tượng thanh tác vụ của cửa sổ điều khiển từ xa chỉ xuất hiện khi có cửa sổ phiên; để ghim ứng dụng, hãy dùng biểu tượng cửa sổ chính.

Trên Linux, cửa sổ chính và cửa sổ điều khiển từ xa dùng mã nhóm ứng dụng khác nhau, hỗ trợ X11, XWayland và Wayland native; cách hiển thị thực tế trên thanh tác vụ do môi trường desktop và cài đặt nhóm quyết định. Đóng cửa sổ chính không ảnh hưởng kết nối từ xa; bạn có thể mở lại từ khay hệ thống. Để ghim ứng dụng, hãy dùng trình khởi chạy cửa sổ chính.

macOS giữ một biểu tượng ứng dụng CrossDesk trên Dock; cửa sổ chính và cửa sổ điều khiển từ xa có thể chuyển và thu nhỏ độc lập, không tự gộp thành thẻ cửa sổ hệ thống. Sau khi đóng cửa sổ chính, miễn còn cửa sổ hiển thị hoặc đã thu nhỏ, biểu tượng Dock vẫn được giữ và kết nối từ xa tiếp tục chạy; khi mọi cửa sổ đóng, ứng dụng ở lại thanh menu. Bạn có thể mở lại cửa sổ chính từ thanh menu.

Với H.265, Windows có thể dùng Media Foundation hoặc codec NVIDIA khi bật CUDA, macOS dùng VideoToolbox, Linux x86-64 bật CUDA dùng codec NVIDIA. Bản dựng Linux arm64 hỗ trợ mã hóa và giải mã phần mềm H.264 và AV1.

“Bộ mã hóa máy được điều khiển” và “Bộ giải mã máy điều khiển” trong trạng thái mạng hiển thị cách xử lý video thực tế đang dùng, giúp xác định có dùng tăng tốc phần cứng hay không. Thiết bị cũ không hỗ trợ hoặc chưa nhận dữ liệu sẽ hiển thị “—”. Khi báo cáo hình ảnh giật, bạn có thể đính kèm thông tin này.

<<<<<<< origin/mcp
### Duyệt thư mục và truyền tệp

Nhấn nút thư mục trên thanh công cụ phiên để xem đồng thời danh sách tệp máy này và máy từ xa. Bạn có thể nhập đường dẫn, về thư mục cha, lọc theo tên, chọn nhiều tệp hoặc thư mục rồi nhấn **Gửi đến máy từ xa** / **Gửi đến máy này**, hoặc kéo thả giữa hai khung. Thư mục đích cần tồn tại; tệp trùng tên được lưu riêng theo quy tắc đặt tên khi xung đột; duyệt thư mục từ xa cần máy được điều khiển tương thích.
=======
被控端使用 Windows 11 时，可在控制端打开会话工具栏的扬声器，收听应用声音，包括单独输出到 VB-CABLE 的应用。开启“仅在控制端播放音频”时，CrossDesk 采集并静音被控端的默认播放设备。要在此模式下收听 VB-CABLE，请将 `CABLE Input` 设为默认输出。

<a id="microphone-forwarding"></a>

### 麦克风透传

麦克风透传可以把你的声音送进被控电脑上的会议、录音或浏览器应用。被控端需要使用支持此功能的 Windows、macOS 或 Linux 桌面版 CrossDesk。Android、iOS 和鸿蒙手机或平板可作为控制端。

1. **在控制端**连接被控电脑，点击会话工具栏上的麦克风图标。移动端打开悬浮菜单，选择 **共享麦克风**。首次出现权限提示时，允许 CrossDesk 访问麦克风。CrossDesk 使用控制端的系统默认输入设备。
2. **在被控端**打开要使用的应用。Windows 在第一个控制端连接后会将默认录音和通话麦克风切到 `CABLE Output`，应用可直接选择“系统默认”。已指定其他麦克风的应用可以手动选择下表中的设备。控制端开启共享后，对着麦克风说话，确认被控端应用的输入电平随之变化。
3. **结束共享**时，再次点击控制端的麦克风图标，或断开会话。移动端切到后台或开启仅观看也会停止共享，返回后可手动重新开启。新会话默认关闭共享，同一台被控电脑同时只接收一个控制端的麦克风。工具栏上的扬声器按钮单独控制回传给你的被控端声音。

最后一个控制端断开后，Windows 被控端会恢复连接前的默认麦克风。如果你在会话中改选了其他默认麦克风，CrossDesk 会保留你的选择。

| 被控电脑 | 在被控端应用中选择 | 首次准备 |
| --- | --- | --- |
| macOS | `CrossDesk Microphone` | 内置虚拟麦克风随 CrossDesk 安装包一起安装。 |
| Windows | `CABLE Output (VB-Audio Virtual Cable)` | 安装版会准备驱动，录放音设备就绪后即可共享。便携版首次共享时会安装缺少的驱动，也可在 **设置 → 常规 → 隐私保护 → 接收远端麦克风** 提前安装或重试。若刚卸载过旧驱动，请先重启 Windows 再安装。VB-CABLE 是 VB-Audio 的捐赠软件，欢迎[支持原作者或购买许可](https://vb-audio.com/Cable/)。 |
| Linux | `CrossDesk-Microphone` | 开启共享时，CrossDesk 会在桌面用户的音频会话中自动创建设备。 |

<a id="macos-virtual-microphone"></a>

#### 在被控 Mac 上检查虚拟麦克风

打开 macOS **系统设置 → 声音 → 输入**。如果列表中已经有 `CrossDesk Microphone`，直接回到会议或录音应用选用它。**本机自连测试**时，保留实体麦克风作为系统默认输入，只在录音应用中选择 `CrossDesk Microphone`。

- **尚未安装。** CrossDesk 启动时会显示“系统权限”。在 **内置虚拟麦克风** 一栏点击 **安装**，按系统提示授权。也可以选择 **稍后**，需要时从 CrossDesk 的 **设置 → 常规 → 隐私保护 → 管理系统权限** 重新打开。
- **显示“已安装”，但输入列表里没有设备。** 可以先重启被控 Mac 的音频服务。此操作会短暂中断整台 Mac 的声音，请先结束通话或录音，再在终端执行以下命令。

  ```sh
  sudo killall coreaudiod
  ```

  等设备出现在 **声音 → 输入** 后，重新打开录音应用并选择 `CrossDesk Microphone`。如果系统仍未列出设备，再重启 Mac。

#### 在被控 Linux 电脑上选择麦克风

被控端需要运行 PulseAudio 或 PipeWire-Pulse。先在控制端开启共享，再在被控端应用的输入设备列表中选择 `CrossDesk-Microphone`。如果应用已经打开，可以刷新设备列表或重新打开音频设置。

关闭共享或断开连接后，CrossDesk 会移除本次创建的设备。如果此前按旧版指南手工创建了虚拟麦克风，CrossDesk 会复用并保留它。

### 浏览目录与传输文件

从本机文件管理器选中一个或多个文件，拖到控制窗口中的远端画面。松开在**文件夹图标**上，文件会传到该文件夹；松开在**目录内容的空白处**，文件会传到当前打开的目录。一次拖入的所有文件使用同一落点，同名文件会另存。

控制端支持 Windows、macOS 和 Linux（X11 / XWayland）。被控端支持 Windows 文件资源管理器、macOS 访达，以及 X11 上启用辅助功能的 GNOME 文件管理器（单标签窗口）。访达需要辅助功能权限，读取窗口的当前目录时也可能需要允许 CrossDesk 自动化控制访达。如果目标无法识别，可在双栏文件管理器中指定目录。旧版被控端需要升级后才能按落点接收文件。

点击会话工具栏中的文件夹按钮，同时查看本机和远端文件列表。可输入路径、返回上级目录、按名称筛选、选择多个文件或文件夹，再点击 **发送到远端** / **发送到本机**，也可在两栏之间拖放。目标目录需已存在，同名文件按冲突命名规则另存；远端目录浏览需要兼容的被控端。
>>>>>>> a427a022

Danh sách tác vụ phía dưới hiển thị trạng thái và tiến độ truyền, hỗ trợ hủy tác vụ chưa hoàn tất và xóa lịch sử đã hoàn tất. Đường dẫn, tên tệp và trạng thái hoàn tất trong hình đều là dữ liệu minh họa.

<p align="center">
  <img src="images/desktop-files-zh.png" width="960" alt="Cửa sổ truyền tệp: danh sách tệp máy này và máy từ xa, hướng gửi và trạng thái tác vụ; dữ liệu minh họa" />
</p>

### Điều chỉnh hình ảnh trong phiên

Sau khi kết nối thành công, nhấn **Cài đặt hình ảnh** (biểu tượng thanh trượt) trên thanh công cụ để đổi ngay trong phiên chất lượng thấp / trung bình / cao, tốc độ khung hình mục tiêu, cùng ưu tiên độ mượt / ưu tiên chất lượng / cân bằng. Máy được điều khiển hỗ trợ tốc độ khung hình cao cho phép chọn **30 / 60 / 120 / 144 FPS**. Máy được điều khiển phiên bản cũ có hỗ trợ cài đặt hình ảnh cho phép chọn 30 / 60 FPS. Tốc độ khung hình thực tế nhìn thấy phụ thuộc vào tốc độ cập nhật hình ảnh, tần số quét màn hình hai bên, hiệu năng mã hóa và giải mã, và điều kiện mạng.

<<<<<<< origin/mcp
**Trạng thái mạng** của phiên hiển thị riêng tốc độ khung hình mục tiêu được máy được điều khiển xác nhận, tốc độ máy điều khiển đưa ra khung hình đã giải mã, và tốc độ cửa sổ hiển thị khung hình mới. Khi màn hình đứng yên, số đo có thể giảm xuống từ 0 đến vài khung hình mỗi giây. Khi thử tần số quét cao, hãy để hình ảnh bên máy được điều khiển thay đổi liên tục. Ví dụ mục tiêu là 120, giải mã gần 120 nhưng hiển thị khoảng 60, trước tiên hãy kiểm tra tần số quét và hiệu năng hiển thị của màn hình máy điều khiển.
=======
会话的「网络状态」中，「显示帧率」是窗口每秒呈现的新画面数。将鼠标悬停在标签或数值上，可查看被控端确认的目标帧率和控制端的解码帧率。静止桌面的读数可以降到每秒零到几帧。测试高刷新率时，让被控画面持续变化。例如目标为 120、解码接近 120、显示约 60 时，先检查控制端显示器的刷新率和呈现性能。
>>>>>>> a427a022

Điều chỉnh tốc độ cuộn ngang và dọc trong **Cài đặt hình ảnh → Độ nhạy con lăn**. Máy điều khiển ghi nhớ giá trị này cho từng máy được điều khiển và tự khôi phục ở lần kết nối sau. Khi điều khiển nhóm trong DeskHub, mỗi thiết bị dùng độ nhạy con lăn riêng của nó.

<<<<<<< origin/mcp
Khi máy được điều khiển dùng Windows, macOS hoặc Linux X11, bạn còn có thể chọn độ phân giải màn hình nền được màn hình hiện tại hỗ trợ trong **Cài đặt hình ảnh → Độ phân giải**. Điều chỉnh không cần kết nối lại; khi máy điều khiển cuối cùng ngắt kết nối, chế độ hiển thị trước lần điều chỉnh đầu tiên trong thời gian kết nối được khôi phục. Linux cần ghi hình X11 và máy chủ hiển thị hỗ trợ RandR; Wayland, XWayland và cấu hình hiển thị dùng thu phóng hoặc di chuyển khung nhìn tùy chỉnh hiện chưa được hỗ trợ. Độ phân giải khả dụng do màn hình hoặc máy chủ hiển thị ảo cung cấp; màn hình ảo chỉ có một chế độ sẽ không được tạo thêm chế độ.
=======
从 Windows 或 Linux 控制 macOS 时，可在**画面设置 → 互换 Ctrl 与 Command**（或主窗口 **设置 → 键盘**）中开启键位互换，将本地 `Ctrl` 映射为远端 `Command`，将 Windows 的 `Win` 键或 Linux 的 `Super` 键映射为远端 `Control`。从 macOS 控制 Windows 或 Linux 时，也可在同一位置开启，将本地 `Command` 映射为远端 `Ctrl`，将本地 `Control` 映射为远端 `Win` 或 `Super`。

被控端为 Windows、macOS 或 Linux X11 时，还可在 **画面设置 → 分辨率** 中选择当前显示器支持的桌面分辨率。调整无需重连，最后一个控制端断开后会恢复连接期间首次调整前的显示模式。Linux 需要使用 X11 采集及支持 RandR 的显示服务器；Wayland、XWayland 和使用自定义缩放或平移的显示配置暂不支持。可选分辨率由显示器或虚拟显示服务器提供，仅提供一个模式的虚拟屏不会额外生成模式。
>>>>>>> a427a022

<p align="center">
  <img src="images/desktop-stream-video-settings-zh.png" width="800" alt="Menu cài đặt hình ảnh của phiên từ xa hiện tại: độ phân giải, chất lượng hình ảnh, tốc độ khung hình ghi hình và tùy chọn hình ảnh; nền là ảnh minh họa trang công khai" />
</p>

Ứng dụng máy tính và di động native ghi nhớ độ phân giải đã được xác nhận thành công theo thiết bị từ xa và màn hình. Khi kết nối lại, nếu màn hình đó vẫn hỗ trợ chế độ đã lưu, ứng dụng yêu cầu áp dụng lại; hành vi khôi phục chế độ hiển thị ban đầu của máy được điều khiển khi máy điều khiển cuối cùng ngắt kết nối không thay đổi.

<a id="settings"></a>

## Cài đặt và cập nhật ứng dụng

Nhấn **☰ → Cài đặt** ở góc trên bên phải cửa sổ chính, chuyển **Chung / DeskHub** ở phía trên, sau khi sửa nhấn **Lưu**. Chuyển thẻ vẫn giữ thay đổi chưa lưu; nhấn “Hủy” để bỏ thay đổi. “Chung” sắp xếp tùy chọn theo các mục giao diện, video, kết nối mạng; bạn có thể cuộn xuống để xem cài đặt còn lại. Nên điều chỉnh tùy chọn mã hóa và kết nối trước khi thiết lập kết nối; một số tùy chọn không thể sửa khi phiên đang chạy. Chất lượng hình ảnh, tốc độ khung hình và tùy chọn hình ảnh của phiên thông thường được điều chỉnh trên thanh công cụ phiên từ xa.

<p align="center">
  <img src="images/desktop-settings-zh.png" width="720" alt="Cài đặt chung mới: thẻ Chung và DeskHub, ngôn ngữ, mã hóa video và cài đặt kết nối mạng" />
</p>

| Cài đặt | Giải thích |
| --- | --- |
<<<<<<< origin/mcp
| Ngôn ngữ | Bản cài đặt mới mặc định dùng tiếng Anh. Bạn có thể chọn thủ công một trong 13 ngôn ngữ: tiếng Trung giản thể, tiếng Anh, tiếng Nga, tiếng Trung phồn thể, tiếng Nhật, tiếng Hàn, tiếng Đức, tiếng Pháp, tiếng Tây Ban Nha, tiếng Bồ Đào Nha Brazil, tiếng Thổ Nhĩ Kỳ, tiếng Hebrew và Tiếng Việt, hoặc chọn “Theo hệ thống”. Ở chế độ “Theo hệ thống”, nếu không có ngôn ngữ hệ thống phù hợp, ứng dụng dùng tiếng Việt; lựa chọn trong cấu hình hiện có được giữ nguyên. Xem [tài liệu bản địa hóa](../localization/README.md) |
| Codec video | Mặc định H.264 / H.265: dùng H.265 khi cả hai bên hỗ trợ, nếu không thì dùng H.264. Cũng có thể chọn AV1. Windows và Linux x86-64 bật CUDA có thể mã hóa và giải mã AV1 bằng phần cứng trên GPU tương thích. macOS mã hóa AV1 bằng SVT-AV1, các máy hỗ trợ có thể giải mã bằng phần cứng. Khi máy tính không có mã hóa hoặc giải mã AV1 phần cứng, ứng dụng dùng SVT-AV1 để mã hóa hoặc dav1d để giải mã |
| Mã hóa tải thấp | Mặc định bật; từ lần kết nối máy tính tiếp theo, ưu tiên dùng thiết lập tải thấp mà bộ mã hóa hỗ trợ |
| Tạm dừng video khi thu nhỏ | Mặc định bật; thu nhỏ cửa sổ điều khiển thông thường giúp giảm tải giải mã video trên máy này. Âm thanh từ xa đang bật vẫn phát khi cửa sổ mất tiêu điểm hoặc bị thu nhỏ; muốn tắt tiếng, nhấn nút loa trên thanh công cụ của phiên |
| Bật kết nối IP | Mặc định bật; lưu sẽ bật/tắt IP trực tiếp ngay. Tắt sẽ ngắt phiên IP, dừng lắng nghe và ẩn nút chế độ cửa sổ chính, giữ trạng thái sau khi khởi động lại |
| Buộc kết nối qua relay | Khi tắt, tự chọn phương thức kết nối, cho phép P2P và chuyển sang TURN relay khi cần; khi bật, chỉ kết nối qua relay |
| Lưu ảnh xem trước màn hình từ xa | Mặc định bật, lưu ảnh xem trước màn hình từ xa; khi tắt, vùng hình thu nhỏ hiển thị nền tảng máy được điều khiển và xóa ảnh xem trước hiện có, giữ lịch sử kết nối và mật khẩu |
| Bật chế độ riêng tư khi có kết nối đến | Mặc định tắt. Khi bật, chế độ riêng tư tự bật khi máy này được kết nối từ xa. Trong phiên cũng có thể chuyển qua thanh công cụ của máy điều khiển |
| Khóa màn hình khi ngắt kết nối | Mặc định tắt. Khi bật, máy này yêu cầu khóa màn hình sau khi máy điều khiển cuối cùng ngắt kết nối; cần môi trường desktop hỗ trợ khóa màn hình |
| Cấu hình máy chủ self-host | Nhấn “Chỉnh sửa” để nhập địa chỉ máy chủ và cổng dịch vụ signaling, bật bằng công tắc bên phải |
| Tự khởi động cùng hệ thống | Bản Release đã cài đặt trên Windows: cung cấp điều khiển từ xa trước đăng nhập bằng ID, mật khẩu hiện có; sau khi người dùng đăng nhập, GUI tự khởi động và kết nối dịch vụ nền để khôi phục đầy đủ tính năng. Bản Windows di động không cần cài đặt và Debug không hỗ trợ công tắc này. Khi bật, CrossDesk tự khởi động vào khay hệ thống lúc đăng nhập màn hình, bạn có thể mở cửa sổ chính từ khay. |
| Bật daemon | Ở chế độ máy tính Windows / macOS / Linux, lưu sẽ bật hoặc tắt ngay tự khởi động lại sau khi thoát bất thường, không cần khởi động lại chương trình; thoát bình thường hoặc đăng xuất sẽ không khởi chạy lại, chế độ console headless không bật tiến trình giám sát tích hợp |
| Đường dẫn lưu tệp | Chọn thư mục nhận tệp |

Khi đang có bất kỳ phiên CrossDesk nào, các mục định dạng mã hóa video, buộc kết nối qua relay, cấu hình máy chủ self-host, đường dẫn lưu tệp, “Tự khởi động cùng hệ thống” và “Bật daemon” bị làm mờ và khóa, kèm một dòng giải thích ở đầu trang cài đặt. Muốn thay đổi, hãy kết thúc mọi phiên. Nếu chỉ truy cập máy này qua CrossDesk, hãy kết nối bằng một công cụ điều khiển từ xa khác: khi không có phiên CrossDesk, các công tắc hoạt động bình thường.

Công tắc IP trực tiếp trong nhóm kết nối mạng độc lập với cài đặt relay dùng cho kết nối ID:

<p align="center">
  <img src="images/desktop-settings-network-zh.png" width="720" alt="Nhóm kết nối mạng trong cài đặt chung: công tắc bật IP trực tiếp và giải thích hành vi sau khi tắt" />
=======
| 语言 | 默认跟随系统，也可手动选择简体中文、繁体中文、英语、俄语、日语、韩语、德语、法语、西班牙语、巴西葡萄牙语、土耳其语或希伯来语，见 [本地化说明](../localization/README.md) |
| 视频编码格式 | 可选 H.264、H.265 或 AV1。默认选择 H.265，两端支持时使用 H.265，否则回退到 H.264。选择 H.264 可固定使用该格式。升级后，原 H.264/H.265 选项变为 H.265，原 AV1 选项保持不变。Windows 和启用 CUDA 的 Linux x86-64 可在兼容硬件上使用 AV1 硬编和硬解。macOS 使用 SVT-AV1 编码，支持的机型可硬解。桌面端缺少 AV1 硬编或硬解时，分别使用 SVT-AV1 或 dav1d |
| 低负载编码 | 默认开启，从下一次桌面连接起优先使用编码器支持的低负载设置 |
| 最小化时暂停视频 | 默认开启，最小化普通控制窗口可减少本机视频解码开销。已开启的远端声音在窗口失焦或最小化时仍会播放，需要静音时点击会话工具栏的扬声器 |
| 控制 Windows 或 Linux 时互换 Ctrl 与 Command | macOS 客户端可用，默认关闭。控制 Windows 或 Linux 时，`Command` 对应 `Ctrl`，`Control` 对应 `Win` 或 `Super`。也可在会话工具栏的画面设置中即时切换 |
| 控制 macOS 时互换 Ctrl 与 Command | Windows 和 Linux 客户端可用，默认关闭。控制 macOS 时，`Ctrl` 对应 `Command`，`Win` 或 `Super` 对应 `Control`。也可在会话工具栏的画面设置中即时切换 |
| 连接模式 | 可选仅 ID 连接、仅 IP 直连、ID/IP 双模式。新安装默认使用 ID/IP 双模式。 |
| 强制中继连接 | 关闭时自动选择连接方式，允许 P2P 和 TURN 中继回退；开启时仅通过中继连接 |
| 保存远程画面预览 | 默认开启，保存远程画面预览；关闭后缩略图区域显示被控端平台，并清除已有预览，保留连接记录和密码 |
| 仅在控制端播放音频 | 在被控端开启并保存，默认关闭。第一个控制端收听时生效，最后一个停止收听或断开时恢复。Windows 和 Linux 处理默认输出，单独指定其他输出的应用仍可能在本机播放。macOS 需 14.2 或更高版本，并允许录制系统音频。 |
| 被连接时开启隐私屏 | 默认关闭。开启后，本机被远程连接时会自动启用隐私屏。会话中也可从控制端工具栏切换 |
| 隐私屏模式 | Windows x64 和 macOS 默认显示「隐私提示画面」，也可以选择「纯黑画面」。Windows x86 被控端仅可选择「关闭实体显示器」，其他两项显示为灰色。选择「关闭实体显示器」并保存后，下次开启隐私屏时，Windows 使用 CrossDesk 虚拟显示驱动，macOS 14 及以上使用虚拟显示器。退出隐私屏或断开连接会恢复显示。Linux X11 固定使用「纯黑画面」，设置中没有模式选项。Wayland 暂不支持隐私屏。 |
| 允许被控时解锁隐私屏 | 开启后，本机用户可以用快捷键退出隐私屏。此设置适用于所有隐私屏模式。 |
| 连接断开后锁屏 | 默认关闭。开启后，最后一个控制端断开连接时会请求锁定本机，需要桌面支持锁屏 |
| 网络代理 | 在网络连接设置中选择「系统代理」或「手动设置」。手动填写 HTTP 或 SOCKS5 地址，可单独填写账号和密码。「检测」使用草稿连接 ID 信令服务，「保存」后对本机发起和接受的 ID 会话生效。选择「不使用代理」恢复原来的连接策略。 |
| 自托管配置 | 点击“编辑”填写服务器地址和信令服务端口，使用右侧开关启用 |
| 开机自启 | Windows 安装版 Release：使用现有 ID、密码在登录前提供远控；用户登录后 GUI 自动启动并接入后台服务，恢复完整功能。Windows 便携版和 Debug 不支持此开关。开启后，登录桌面时 CrossDesk 自动启动到系统托盘，可从托盘打开主窗口。 |
| 启用守护进程 | Windows / macOS / Linux 桌面模式保存后立即启用或停用异常退出后的自动重启，无需重启程序；正常退出或注销不会重新拉起，无头控制台模式不启用内置守护 |
| 文件保存路径 | 选择接收文件的目录 |

选择网络代理后，信令和远控中继都经本机指定的代理。远控使用 TURN/TCP 或 TURN/TLS，代理需允许访问信令和中继两个目标。检测成功只表示 ID 信令可达，中继在实际会话中验证。检测显示 HTTP 403 表示代理拒绝连接所示目标，407 表示代理要求认证。官方代理信令入口默认使用 TCP 9099，自托管使用所填端口。

旧版已保存的 HTTP 代理仍以「仅信令」工作。要让音视频、输入和文件也经代理，请选择「手动设置」并保存。系统模式读取固定代理地址，要求 PAC/WPAD 或按目标匹配例外的环境应手动选择适用于两个服务的代理。Windows 登录前的后台需要能访问保存的代理地址。HTTP Basic 和 SOCKS5 用户名密码认证均通过客户端到代理的 TCP 连接发送，请在可信网络上使用。

在 Android、iOS / iPadOS 和鸿蒙手机或平板上，打开 **设置 → 服务器 → 网络代理**。原有 HTTP 地址默认仅用于信令。要通过代理远控，请打开「远控数据也使用代理」，填写免认证的 HTTP 或 SOCKS5 代理地址并点「完成」。清空地址可恢复直连。

网络连接分组可以选择连接模式，也可以单独配置 ID 连接的中继设置。

<p align="center">
  <img src="images/desktop-settings-network-zh.png" width="720" alt="常规设置中的网络连接分组" />
>>>>>>> a427a022
</p>

<details>
<summary>Nâng cao: điều chỉnh thủ công băng thông khởi đầu kết nối</summary>

Thông thường không cần sửa các giá trị này. Khi hình ảnh giật, hãy thử cài đặt chất lượng hình ảnh và tốc độ khung hình trong phiên trước.

Sau khi thoát ứng dụng, sửa phần `[Settings]` của `config.ini` trong thư mục bộ nhớ đệm; có hiệu lực sau khi khởi động lại:

```ini
[Settings]
direct_start_bitrate_bps = 2500000
relay_start_bitrate_bps = 1500000
disable_receiver_padding_probing = true
```

<<<<<<< origin/mcp
Cả hai giá trị đều có đơn vị bps, lần lượt điều khiển ước tính khởi đầu của cơ chế kiểm soát tắc nghẽn ở bên gửi nội dung đa phương tiện native trên máy này cho đường P2P / IP trực tiếp và TURN relay. Giá trị mặc định trên máy tính là 2.5 Mbps và 1.5 Mbps, phạm vi cho phép là 300000–20000000; giá trị thiếu hoặc không hợp lệ dùng mặc định tương ứng và được ghi bổ sung vào tệp cấu hình khi khởi động. Sau kết nối vẫn điều chỉnh động theo phản hồi mạng, ngân sách băng thông DeskHub tiếp tục có hiệu lực. Khi xem hình ảnh từ xa, nên sửa cấu hình máy được điều khiển đang gửi hình ảnh. Kết nối trình duyệt dùng cơ chế điều khiển băng thông riêng, không chịu ảnh hưởng của hai tùy chọn này.
=======
两个值的单位均为 bps，分别控制本机原生媒体发送端在 P2P / IP 直连和 TURN 中继路径上的拥塞控制起始估计。桌面端默认值为 2.5 Mbps 和 1.5 Mbps，允许范围为 300000–20000000；缺失或非法值使用对应默认值，启动时补写到配置文件。如果填写的值无效，主窗口底部会显示受影响的配置项和采用的默认值。提示可随时关闭，显示期间仍可连接设备。连接后仍按网络反馈动态调整，桌面墙带宽预算继续生效。观看远程画面时，应修改发送画面的被控端配置。浏览器连接使用独立的带宽控制，不受这两个选项影响。
>>>>>>> a427a022

Trên macOS / Linux, tệp này mặc định ở `~/.cache/CrossDesk/` (khi đặt `XDG_CACHE_HOME`, dùng `CrossDesk/` trong thư mục đó); bản Release đã cài đặt trên Windows ở `%LOCALAPPDATA%\CrossDesk\cache\`, Windows Debug dùng `cache/` trong thư mục làm việc, bản portable dùng `data/` bên cạnh tệp thực thi.

Khi Windows đã cấu hình máy chủ nền, cấu hình INI lưu trong `host_config` của `%ProgramData%\CrossDeskUnattended\shared-identity.json` được ưu tiên. Quản trị viên cần sửa các mục này khi cả GUI và dịch vụ nền đều dừng, rồi khởi động lại dịch vụ và GUI; chỉ sửa bộ nhớ đệm người dùng hoặc `host/config.ini` sẽ bị cấu hình dùng chung ghi đè khi khởi động.

`disable_receiver_padding_probing` trên máy tính mặc định là `true`, cấm kết nối chưa từng gửi video cục bộ gửi gói padding để thăm dò băng thông; đặt `false` có thể khôi phục thăm dò băng thông bằng gói padding phía nhận. Sau khi bắt đầu gửi video cục bộ, vẫn giữ thăm dò bình thường và khôi phục băng thông khi hình ảnh tĩnh. Giá trị thiếu hoặc không hợp lệ dùng mặc định; cấu hình tường minh hiện có giữ nguyên. Tùy chọn áp dụng cho kết nối trực tiếp và relay native, vị trí cấu hình và yêu cầu khởi động lại như trên; cấu hình dùng chung máy chủ nền Windows cũng gồm mục này.

</details>

### Truyền hình ảnh DeskHub

Cấu hình thống nhất thiết bị trong bức tường tại **Cài đặt → DeskHub**; lưu sẽ áp dụng ngay cho phiên DeskHub hiện tại và dùng cho các kết nối sau; kết nối thông thường không bị ảnh hưởng.

| Cài đặt | Giải thích |
| --- | --- |
| Độ phân giải tối đa | Tự động, 320 × 180, 640 × 360, 1280 × 720, 1920 × 1080, 2560 × 1440, 3840 × 2160 hoặc độ phân giải gốc; chế độ tự động điều chỉnh theo lưới / chế độ phóng to, giới hạn cố định giữ tỷ lệ và không phóng lớn hình ảnh nguồn |
| Tốc độ khung hình | Theo cài đặt thiết bị, hoặc chỉ định 15 / 30 / 60 / 120 / 144 FPS |
| Tổng băng thông | Mặc định 20 Mbps, có thể chọn 2 / 5 / 10 / 20 / 50 / 100 Mbps; các phiên DeskHub hỗ trợ khả năng này dùng chung, ưu tiên cấp cho hình ảnh phóng to, không gồm âm thanh, truyền tệp và kết nối thông thường, cũng không phải giới hạn cứng của lưu lượng tức thời |

<p align="center">
  <img src="images/desktop-settings-deskhub-zh.png" width="720" alt="Cài đặt truyền hình ảnh DeskHub: độ phân giải tự động, tốc độ khung hình theo thiết bị và tổng băng thông video 20 Mbps" />
</p>

Thiết bị hỗ trợ đăng ký xem trước có thể tạm dừng truyền video khi không hiển thị, khôi phục khi hiển thị lại; máy được điều khiển cũ quay về cách xử lý theo khả năng, không bảo đảm mọi tùy chọn độ phân giải, tốc độ khung hình hay băng thông đều có hiệu lực.

### Kiểm tra cập nhật

Ứng dụng kiểm tra phiên bản sau khi khởi động, hiển thị thông báo khi có phiên bản mới. Bạn cũng có thể mở **☰ → Giới thiệu → Kiểm tra cập nhật** để kiểm tra thủ công, nhấn **Nhật ký cập nhật** để xem ghi chú. Chọn cài bản cập nhật hoặc tải xuống theo hướng dẫn giao diện; lưu công việc và chờ truyền tệp hoàn tất trước khi cài. Xem các bước cụ thể và xử lý lỗi trong [hướng dẫn cập nhật](UPDATER.md).

<p align="center">
  <img src="images/desktop-about-zh.png" width="720" alt="Cửa sổ giới thiệu và nút kiểm tra cập nhật, development là phiên bản minh họa, chưa thực hiện kiểm tra phiên bản trực tuyến" />
</p>

<a id="feedback"></a>

### Phản hồi và nhật ký chẩn đoán

<<<<<<< origin/mcp
Mở **☰ → Phản hồi và góp ý → Xuất nhật ký chẩn đoán** trong cửa sổ chính, rồi tìm tệp ZIP theo đường dẫn hiển thị trên giao diện. `environment.txt` liệt kê phiên bản, commit mã nguồn và khoảng thời gian mà từng nhật ký bao phủ. Khi xử lý sự cố kết nối trước lúc đăng nhập Windows, xem phần cuối nhật ký của máy chủ nền trong `host/`, mỗi tệp tối đa 2 MiB. Nếu thiếu nhật ký, trước tiên hãy xem trạng thái xuất trong `environment.txt`.
=======
打开主窗口 **☰ → 反馈与建议 → 导出诊断日志**，按界面显示的路径找到 ZIP。排查 Windows 屏幕采集问题时，先看 `crossdesk-wgc.log`。服务和会话助手的日志分别在 `service/` 和 `session_helper/` 下。后台主机使用独立目录时，其日志归入 `host/`。如果主机在本次前台运行期间断开，仍会尝试读取它上次报告的目录，并在清单中注明。便携版会话助手回退到用户目录时，其日志归入 `profile/session_helper/`。

诊断包收集当前日志及最多三份轮转备份，`.1.log` 是最新的备份。日志内容合计最多 24 MiB，超出预算时优先保留当前日志和较新备份的末尾。`environment.txt` 列出版本、源码提交、每份已导出日志的时间范围，以及截取或读取失败的情况。
>>>>>>> a427a022

Nhật ký được xuất nguyên văn. Trước khi gửi gói nhật ký cho quản trị viên CrossDesk, hãy kiểm tra nhật ký có chứa thông tin cá nhân hay không, và ghi rõ thời điểm xảy ra sự cố, hệ điều hành và phiên bản hai bên, phương thức kết nối và các bước tái hiện. Bản CrossDesk Postcard không có nút gửi phản hồi trên GitHub, nên ảnh minh họa bên dưới (chụp từ bản upstream) còn nút đó.

<p align="center">
  <img src="images/desktop-feedback-zh.png" width="720" alt="Phản hồi và góp ý: liên kết phản hồi GitHub và nút xuất nhật ký chẩn đoán" />
</p>

<a id="trusted-devices"></a>

## Thiết bị đáng tin cậy và ghép đôi

Nếu máy tính bật “Chỉ cho phép thiết bị đáng tin cậy điều khiển”, hãy sao chép thông tin ghép đôi trên máy điều khiển trước, rồi thêm vào danh sách tin cậy của máy tính và đối chiếu fingerprint. Trên máy tính, mở **Cài đặt → Chung → Bảo vệ quyền riêng tư → Thiết bị đáng tin cậy → Quản lý**; trên iOS, Android, HarmonyOS di động là **Cài đặt → Thông tin ghép đôi máy này**. Sau khi ghép đôi vẫn cần xác minh mật khẩu kết nối.

Trước khi bật giới hạn, xác nhận máy điều khiển định dùng hỗ trợ ghép đôi. CLI terminal và MCP (dùng CLI để tạo phiên) đều không kết nối được tới máy tính đã bật giới hạn này. Xem đầy đủ các bước và thông tin cài lại, di chuyển trong [hướng dẫn thiết bị đáng tin cậy](CONNECTIONS.md#trusted-devices).

<a id="mobile-input"></a>

## Điều khiển cảm ứng trên điện thoại và máy tính bảng

Ứng dụng điều khiển native trên iOS, Android và HarmonyOS đều cho phép đổi cách nhập trong menu nổi của phiên.

| Muốn làm gì | Thao tác |
| --- | --- |
<<<<<<< origin/mcp
| Di chuyển chuột hoặc nhấp vào vị trí cụ thể | Trước tiên thu gọn chuột ảo trong menu nổi. Chọn **Bàn di chuột** để di chuyển con trỏ như trên touchpad, chọn **Chạm trực tiếp** để nhấp thẳng vào vị trí trên hình ảnh |
| Nhấp chính xác vào mục tiêu nhỏ | Hiện **Chuột ảo**, kéo cạnh trên của thanh chuột để đưa đầu mũi tên ở góc trên bên trái vào mục tiêu. Khi đó chạm vào hình ảnh hoặc nhấn nút trái ảo đều nhấp tại đầu mũi tên |
| Dùng hai ngón tay thu phóng nội dung trong ứng dụng từ xa | Thoát chế độ chơi game, bật **Cảm ứng gốc** trong menu nổi. Các điểm chạm trên hình ảnh được chuyển cho ứng dụng từ xa xử lý. Nhấn lại nút này để quay về cử chỉ chuột |
| Chơi game bằng cần điều hướng và nút thao tác | Mở **Chế độ chơi game**. Cần điều hướng mặc định ứng với WASD. Nhấn biểu tượng bánh răng để di chuyển, đổi cỡ hoặc đổi phím cho các điều khiển, và lưu nhiều bố cục trong **Bộ bố cục** |
=======
| 只看画面，避免误操作 | 在悬浮菜单开启 **仅观看**。菜单收起后，双指捏合可缩放本机画面，放大后可用双指拖动查看细节。当前连接会释放已按下的键和按钮，暂停向远端发送键鼠、触控和游戏输入。再次开启菜单，点 **仅观看** 即可恢复控制 |
| 移动鼠标或点击指定位置 | 选 **相对鼠标** 可像用触控板一样移动指针。选 **绝对鼠标** 可直接点击目标位置，显示虚拟鼠标时也可这样操作 |
| 精确点击小目标 | 显示 **虚拟鼠标**。在相对鼠标模式下，滑动画面将箭头尖端对准目标，再按虚拟左键 |
| 让鼠标按键跟随指针 | 按键面板初始位于右下角，拖动顶边可单独摆放面板。在 **会话设置 → 鼠标控制** 中开启 **虚拟鼠标按键跟随指针** 后，拖动顶边会同时移动指针和面板 |
| 用手写笔在远端书写或绘图 | 退出游戏模式，用笔尖直接在远端画面上书写。支持原生笔输入的 Windows 被控端可接收压感和倾斜角，其他被控端按鼠标左键拖动处理。无需开启「原生触控」 |
| 用双指缩放远端应用的内容 | 在悬浮菜单开启 **原生触控**，画面上的触点交给远端应用处理。在普通模式下，关闭 **原生触控** 可恢复鼠标手势 |
| 在游戏模式下点选地图 | 被控端支持触摸输入时，打开 **游戏模式**，轻点控件外的传送点即可选中。按住摇杆时也能点选，滑动空白区域仍可转向。如需拖动地图或双指缩放，同时开启 **原生触控** |
| 用摇杆和动作键玩游戏 | 打开 **游戏模式**。默认摇杆对应 WASD。在悬浮菜单中点 **编辑游戏按键** 可移动控件、调整大小或改键，并在 **布局方案** 中保存多套布局。点 **✓** 返回游戏 |

在 iOS、Android 和鸿蒙手机或平板的 **设置 → 会话设置** 中，可选择一个最近连接的设备并开启 **使用设备专属设置**。它从当前全局默认值开始，之后单独保存该设备的输入和画面设置。关闭此开关会清除专属设置并恢复使用全局默认值。会话中修改的画质、帧率和偏好模式在被控端确认后保存。

**设置 → 切换应用时进入画中画** 默认开启，适用于所有远端设备。如果希望离开 CrossDesk 时隐藏远端画面，可以关闭此开关。
>>>>>>> a427a022

**Cảm ứng gốc** chỉ xuất hiện khi máy được điều khiển báo có hỗ trợ. Trên Windows, cần dùng trên desktop người dùng thông thường có hỗ trợ chèn sự kiện cảm ứng. Trên Linux X11, CrossDesk cần quyền ghi `/dev/uinput` và Xorg phải nhận ra màn hình cảm ứng ảo; trên Wayland, desktop portal cần cấp quyền cảm ứng cho phiên chia sẻ hiện tại. HarmonyOS PC cần quyền chèn sự kiện nhập. Khi kết nối tới macOS, hãy dùng **Bàn di chuột** hoặc **Chạm trực tiếp**.

<a id="ios"></a>

## Ứng dụng iOS / iPadOS native

Ứng dụng iPhone và iPad dùng để điều khiển máy tính từ xa, hiện không thể chia sẻ điện thoại hay máy tính bảng làm màn hình được điều khiển.

<<<<<<< origin/mcp
1. Cài từ [App Store](https://apps.apple.com/app/id6828859211), yêu cầu hệ thống cụ thể theo trang cửa hàng; bạn cũng có thể dùng Xcode biên dịch và ký theo [hướng dẫn sử dụng và biên dịch iOS](../apps/ios/README.md), mã nguồn hiện nhắm tới iOS 16+.
2. Nhập ID máy từ xa ở trang chủ, nhấn kết nối và nhập mật khẩu; sau khi kết nối thành công có thể kết nối lại từ “Kết nối gần đây”.
3. Khi hình ảnh xuất hiện, có thể kéo chuột ảo để ngắm rồi nhấp, hoặc thu gọn nó để dùng cử chỉ **Bàn di chuột** hoặc **Chạm trực tiếp**. Xem [điều khiển cảm ứng](#mobile-input).
4. Nhấn biểu tượng nổi để mở menu; có thể chuyển màn hình, hiện bàn phím, điều khiển âm thanh hoặc gửi tệp. Tệp nhận nằm trong `Documents/Received` của ứng dụng, có thể xuất bằng nút chia sẻ cạnh trạng thái truyền.
=======
1. 从 [App Store](https://apps.apple.com/app/id6828859211) 安装，具体系统要求以商店页面为准；也可按 [iOS 使用与构建说明](../apps/ios/README.md) 使用 Xcode 构建并签名，当前源码目标为 iOS 16+。
2. 在首页输入对端 ID，点击连接并填写密码；成功连接后可从“最近连接”中重连。
3. 画面出现后，可用相对鼠标移动指针，再按虚拟左键点击，也可选择绝对鼠标直接点击目标。见 [触控方式](#mobile-input)。
4. 点击悬浮图标展开菜单，可切换显示器、显示键盘、控制声音或发送文件。收到的文件位于应用的 `Documents/Received`，可通过传输状态旁的分享按钮导出。
>>>>>>> a427a022

Hỗ trợ nhận văn bản từ xa vào clipboard iOS; nhấn **Clipboard** trong menu nổi để gửi văn bản máy này đến máy từ xa. Giới hạn văn bản mỗi lần là **128 KiB**; khi văn bản rỗng hoặc quá giới hạn sẽ hiển thị thông báo.

<<<<<<< origin/mcp
Ở chế độ chuột, có thể chụm ngón tay để thu phóng hình ảnh trên máy này, rồi dùng hai ngón tay di chuyển khung nhìn sau khi phóng to. Khi thiết bị hỗ trợ hình trong hình và hệ thống cho phép, sau khi nhận khung hình đầu tiên, chuyển sang ứng dụng khác vẫn có thể tiếp tục xem màn hình từ xa trong cửa sổ nhỏ; nhấn cửa sổ nhỏ để quay lại phiên hiện tại. Ứng dụng theo ngôn ngữ hệ thống hoặc ngôn ngữ ứng dụng đặt riêng; xem phạm vi hỗ trợ trong [tài liệu ngôn ngữ](../localization/README.md).
=======
使用鼠标模式时，双指滑动可滚动远端内容，捏合可缩放本机画面，三指拖动可平移已放大的画面。支持画中画且系统允许时，收到首帧后切换应用可在小窗中继续查看远端画面，点小窗可返回当前会话。应用跟随系统或单独设置的应用语言，支持范围见 [语言说明](../localization/README.md)。
>>>>>>> a427a022

<a id="android"></a>

## Ứng dụng điều khiển Android native

Ứng dụng Android hỗ trợ điện thoại và máy tính bảng arm64 dùng Android 8.0+; có thể tải APK đã ký từ [trang web chính thức](https://www.crossdesk.cn/) hoặc [GitHub Releases](https://github.com/kunkundi/crossdesk/releases) để cài. Để tự biên dịch, xem [hướng dẫn sử dụng và biên dịch Android](../apps/android/README.md).

<<<<<<< origin/mcp
1. Chạy CrossDesk trên máy tính, nhập ID thiết bị của máy tính ở trang chủ điện thoại, nhập mật khẩu sau khi kết nối.
2. Chọn chế độ bàn di chuột (touchpad) hoặc chạm trực tiếp trong cài đặt. Hỗ trợ nhấn giữ để nhấp chuột phải, cuộn hai ngón tay, chụm để thu phóng, bàn phím và chuột ngoài.
3. Mở menu nổi để chuyển màn hình, điều chỉnh chất lượng hình ảnh và tốc độ khung hình, dùng chuột ảo, gửi nhận tệp, xem trạng thái mạng và gửi văn bản clipboard. Tệp nhận có thể xuất qua mục lưu.
4. Khi chuyển ứng dụng, phiên hiện có ưu tiên duy trì qua hình trong hình của hệ thống; nếu không khả dụng, thử dùng dịch vụ foreground có thông báo. Đóng cửa sổ hình trong hình hoặc không khởi động được cơ chế duy trì nền sẽ kết thúc phiên.
=======
1. 在电脑上运行 CrossDesk，在手机首页输入电脑端的设备 ID，连接后填写密码。
2. 在设置中选择相对鼠标（触控板）或绝对位置模式。双指同向滑动滚动远端内容，放大后仍可上下或左右滚动；捏合缩放本机画面，放大后的画面可用三指平移。支持长按右键和外接键鼠。
3. 展开悬浮菜单，可切换显示器、调节画质与帧率、使用虚拟鼠标、收发文件、查看网络状态，以及发送剪贴板文本。接收的文件可通过保存入口导出。
4. 切换应用时，已有会话优先通过系统画中画保持；画中画不可用时尝试使用带通知的前台服务。关闭画中画窗口或后台保活未能启动会结束会话。
>>>>>>> a427a022

Android nhận được hình ảnh H.264 và AV1; thiết bị có giải mã HEVC phần cứng còn có thể thương lượng H.265. Ứng dụng Android chỉ dùng làm máy điều khiển. Bạn có thể bật/tắt chế độ riêng tư của máy tính ngay trong menu nổi; nút hiển thị trạng thái được máy tính xác nhận; khi bật sẽ chặn bàn phím và chuột cục bộ của máy tính.

<a id="harmonyos"></a>

## Hỗ trợ HarmonyOS

HarmonyOS PC, điện thoại và máy tính bảng đều có bản phát triển, cần biên dịch và ký rồi mới cài. PC và thiết bị di động dùng gói khác nhau, hãy chọn đúng loại thiết bị.

| Ứng dụng | Hệ thống và kiến trúc | Tính năng |
| --- | --- | --- |
| HarmonyOS PC (`2in1`) | API 26, arm64 | Có thể làm máy điều khiển và máy được điều khiển, cung cấp giao diện máy tính, quản lý phiên, DeskHub và truyền tệp |
| Điện thoại / máy tính bảng HarmonyOS | API 20+, arm64 | Ứng dụng điều khiển di động native, hỗ trợ hình ảnh và âm thanh từ xa, cảm ứng và bàn phím, chuột ngoài, chuyển nhiều màn hình, clipboard văn bản và truyền tệp hai chiều |

Điện thoại và máy tính bảng dùng trình chọn tệp hệ thống để gửi và xuất tệp; PC có thể chọn thư mục nhận trong cài đặt.

Hiện là bản phát triển, cần dùng DevEco biên dịch và ký theo [hướng dẫn biên dịch HarmonyOS](../apps/harmony/README.md) rồi mới cài. Ghi màn hình và điều khiển nhập liệu PC cần quyền hệ thống tương ứng; việc nghiệm thu trên thiết bị thật và phiên dài hạn vẫn đang tiến hành; xem quyền cụ thể, khác biệt nền tảng và phạm vi kiểm chứng trong [tài liệu PC](../apps/harmony/desktop-port/README.md) và [tài liệu tính năng di động](../apps/harmony/MOBILE_PARITY.md).

## 连接时自动解锁 Linux

两端使用支持此功能的桌面版，Linux 被控端使用 GDM 登录 GNOME 桌面。控制端勾选 **保存密码** 后，连接到已锁定的本机图形会话时才会提示输入 Linux 账号密码。勾选 **下次直接登录** 后，GDM 验证通过且桌面解锁时，控制端才会把密码存入本机系统凭据库，供下次连接同一设备、同一账号时使用。

仅查看和后台桌面墙连接不会触发解锁。需要验证码或其他交互时，请在系统登录界面完成验证。开机首次登录、虚拟桌面和其他桌面环境暂不支持。

<a id="windows-service"></a>

## Màn hình khóa và đăng nhập Windows

Windows tự chọn cách ghi hình màn hình khả dụng, không cần đặt thủ công. Khi không có màn hình, ứng dụng thử dùng màn hình ảo; nếu không khả dụng, độ phân giải hoặc tốc độ khung hình có thể bị giới hạn.

**CrossDesk Service** (tên dịch vụ `CrossDeskService`) cung cấp báo cáo trạng thái màn hình khóa, đăng nhập, nhập thông tin xác thực và màn hình bảo mật, gửi `Ctrl+Alt+Del` và chuyển tiếp đầu vào bàn phím, chuột.

Bản cài đặt mặc định đăng ký dịch vụ khởi động theo yêu cầu; ứng dụng thử khởi động dịch vụ khi chạy; nếu chưa bật chế độ không giám sát, dịch vụ tự thoát khi máy này không còn tiến trình ứng dụng CrossDesk. Bản portable có thể cài dịch vụ trong hộp thoại nhắc hoặc “Cài đặt → Dịch vụ điều khiển khi khóa màn hình”, cần quyền quản trị viên.

<<<<<<< origin/mcp
Sau khi bật **Tự khởi động cùng hệ thống** trong bản cài đặt Windows, bạn có thể kết nối trước đăng nhập bằng cùng ID và mật khẩu; sau đăng nhập, ứng dụng tự khởi động vào khay hệ thống, kết nối hiện có được giữ. Lần đầu bật công tắc này, ứng dụng chưa gắn vào dịch vụ nền sẽ chuyển ID sang dịch vụ và kết thúc phiên CrossDesk hiện tại, nên khi đang có phiên, dòng dưới nhóm khởi động nói rõ không bật được lúc này. Tắt công tắc này sẽ tắt khởi động không giám sát. **Bật daemon** dùng để khôi phục sau khi giao diện thoát bất thường, là một tùy chọn khác. Bản portable và bản Debug không cung cấp công tắc tự khởi động không giám sát.
=======
Windows 安装版开启 **开机自启** 后，可在登录前通过已启用的连接方式远控本机；登录后客户端自动启动到系统托盘，已有连接继续保留。关闭该开关会停用无人值守启动。**启用守护进程** 用于界面异常退出后的恢复，是另一个选项。便携版和 Debug 构建不提供无人值守自启开关。
>>>>>>> a427a022

Nếu bản cũ đã bật “Tự khởi động cùng hệ thống”, khi nâng cấp ứng dụng giữ nguyên ID thiết bị, mật khẩu và lịch sử ghép đôi, đồng thời tự bật chế độ không giám sát trước đăng nhập. Nếu thông tin xác thực cũ cần chuyển đổi, ứng dụng sẽ hoàn tất ở lần chạy tiếp theo. Thiết lập đã tắt rõ ràng chế độ không giám sát trong bản mới được ưu tiên.

<<<<<<< origin/mcp
Trước lần bật đầu tiên, chạy ứng dụng và kết nối mạng để lấy ID máy này. Bật sẽ giữ ID, mật khẩu và lịch sử ghép đôi hiện tại; sau đó có thể dùng thông tin kết nối cũ truy cập màn hình đăng nhập.
=======
首次启用仅 IP 直连的无人值守时，无需获取设备 ID。使用 ID 连接时须先取得有效的本机 ID。

### 连接时自动解锁 Windows

控制端和 Windows 被控端都需要更新到支持该功能的桌面版。被控端使用与系统架构匹配的 Windows 安装包。在控制端连接设备时勾选 **保存密码**。连接到已锁定的 Windows 桌面时，控制窗口会提示输入远端 Windows 账号密码。可以取消弹窗，继续使用远端登录界面。

勾选 **下次直接登录** 后，Windows 验证成功才会将密码保存到控制端的系统凭据库，并绑定到该设备和 Windows 账号。以后连接该设备时，只要这个 Windows 账号已登录且屏幕已锁定，就能自动解锁。仅保存连接密码不会保存 Windows 密码。设备已解锁、仅查看或后台设备墙连接时不会提示。此功能沿用已有连接权限；只有被控端启用了「仅允许可信设备」时才需要配对。
>>>>>>> a427a022

<a id="windows-service-development-update"></a>

### Cập nhật dịch vụ Windows khi tự triển khai

<<<<<<< origin/mcp
Chạy trực tiếp ứng dụng vừa biên dịch chỉ thử khởi động dịch vụ đã đăng ký, không sửa đường dẫn chương trình của dịch vụ và không khởi động lại dịch vụ cũ đang chạy. Nếu bàn phím máy tính dùng được nhưng bộ gõ hệ thống không dùng được cả trong Notepad và màn hình khóa, đồng thời nhật ký hiển thị `Secure desktop text injection failed: error=unknown_command`, hãy cập nhật chương trình dịch vụ và đường dẫn đăng ký trước.

Mở **PowerShell với quyền quản trị viên** trong thư mục biên dịch đầy đủ chứa bản mới của `CrossDesk.exe`, `crossdesk_service.exe` và `crossdesk_session_helper.exe`, thực hiện:
=======
移动整个程序目录后，请从新目录手动打开 `CrossDesk.exe`。如果安装版使用共享设备 ID，且服务仍指向旧目录，客户端会显示新服务路径。确认修复后即可继续使用原设备 ID 和配对记录。便携版请一起移动 `data` 目录；使用过锁屏控制服务时，可在提示窗口中点“修复”。

如果日志显示 `Secure desktop text injection failed: error=unknown_command`，也可手动更新服务，恢复锁屏输入。在包含新版 `CrossDesk.exe`、`crossdesk_service.exe` 和 `crossdesk_session_helper.exe` 的完整构建目录中打开**管理员 PowerShell**，执行：
>>>>>>> a427a022

```powershell
$repair = Start-Process .\CrossDesk.exe -ArgumentList '--service-repair' -Wait -PassThru
if ($repair.ExitCode -ne 0) {
    throw "CrossDesk service repair failed ($($repair.ExitCode))"
}
```

Trong thời gian khởi động lại dịch vụ, điều khiển từ xa có thể gián đoạn ngắn. Sau khi xong, kết nối lại và kiểm tra riêng nhập liệu trên màn hình thông thường và màn hình khóa. Dịch vụ sẽ dùng chương trình trong thư mục biên dịch này, hãy giữ thư mục đó; khi quay lại bản cài đặt, cài lại gói đầy đủ để khôi phục đăng ký dịch vụ tương ứng.

<<<<<<< origin/mcp
Nếu đã bật “Tự khởi động cùng hệ thống”, sau khi đổi thư mục biên dịch còn cần dùng ứng dụng mới lưu lại cài đặt này một lần, hoặc chạy `--unattended-enable` của bản mới sau khi ứng dụng thông thường thoát để cập nhật tác vụ khởi động GUI sau đăng nhập. Chỉ sửa dịch vụ không cập nhật đường dẫn chương trình của tác vụ này.
=======
若已启用“开机自启”，修复服务后从新目录打开一次安装版客户端，以更新当前用户已有的登录启动任务。
>>>>>>> a427a022

### Điều khiển từ xa sau khi khởi động nhưng chưa đăng nhập

<<<<<<< origin/mcp
Bật trong “Cài đặt → Tự khởi động cùng hệ thống” rồi lưu; ID máy này và mật khẩu trên giao diện chính dùng chung trước và sau đăng nhập, không cần nhớ bộ thông tin kết nối khác. Bạn cũng có thể mở **PowerShell với quyền quản trị viên** trong thư mục cài đặt đầy đủ để bật cùng tính năng; trước khi bật bằng CLI lần đầu, đóng ứng dụng thông thường, hoặc dùng ngay công tắc cài đặt trong ứng dụng đang chạy:
=======
在“设置 → 开机自启”中开启并保存，登录前后可使用已配置的连接方式及其密码。也可以在完整安装目录中打开**管理员 PowerShell**启用同一功能；首次使用 CLI 启用前，先关闭普通客户端，或直接使用运行中客户端的设置开关：
>>>>>>> a427a022

```powershell
.\CrossDesk.exe --unattended-enable
# Xem ID thiết bị, mật khẩu dùng chung, trạng thái online và bên đang quản lý mode
.\CrossDesk.exe --unattended-status
```

<<<<<<< origin/mcp
Dùng `device_id` và `password` trả về để kết nối. Bật lại giữ danh tính dùng chung; chứng chỉ gốc của máy chủ tự triển khai cần được cài vào kho tin cậy của máy tính cục bộ.
=======
ID 连接使用返回的 `device_id` 和 `password`。IP 直连使用客户端显示的 IP、端口和直连密码。再次启用会保留共享身份；自建服务器的根证书需安装到本地计算机的信任存储。
>>>>>>> a427a022

Sau khi bật, dịch vụ khởi động cùng Windows, không cần đặt Windows tự đăng nhập hay lưu mật khẩu đăng nhập hệ thống. Thoát giao diện CrossDesk không dừng điều khiển từ xa nền; đăng xuất, chuyển người dùng, khởi động lại dịch vụ hoặc gián đoạn mạng vẫn có thể gây ngắt kết nối.

<<<<<<< origin/mcp
Trước đăng nhập có thể dùng hình ảnh, bàn phím, chuột, nhiều màn hình và điều khiển màn hình bảo mật. Âm thanh, tệp, clipboard và chế độ riêng tư cần người dùng đăng nhập và chạy giao diện CrossDesk; sau khi thoát giao diện, các tính năng này tạm không khả dụng. Dữ liệu dùng chung nằm ở `%ProgramData%\CrossDeskUnattended`, chỉ quản trị viên và SYSTEM truy cập được; nhật ký của tiến trình chủ không giám sát nằm ở `CrossDesk\logs\unattended` trong thư mục AppData cục bộ của tài khoản SYSTEM.
=======
被控记录保存在当前 Windows 用户的近期连接中。登录前建立的连接如果在桌面客户端启动时仍然在线，也会按实际建立时间记录。

登录前可使用画面、键鼠、多屏及安全桌面控制。声音、文件、剪贴板和隐私屏需要用户登录并运行 CrossDesk 界面，退出界面后这些功能暂时不可用。共享资料位于 `%ProgramData%\CrossDeskUnattended`，仅管理员和 SYSTEM 可访问，无人值守宿主的日志位于 SYSTEM 账户本地 AppData 下的 `CrossDesk\logs\unattended`。
>>>>>>> a427a022

Khi không có màn hình vật lý, ứng dụng thử tạo màn hình ảo, ưu tiên độ phân giải đã ghi nhận, nếu chưa có thì dùng 1920×1080. Kết quả thực tế phụ thuộc trình điều khiển có khả dụng hay không; sau khi kết nối màn hình vật lý ổn định, ứng dụng thử chuyển lại.

```powershell
# Dừng máy được điều khiển không giám sát và khôi phục khởi động dịch vụ theo yêu cầu
.\CrossDesk.exe --unattended-disable
```

<<<<<<< origin/mcp
Tắt “Tự khởi động cùng hệ thống” trong cài đặt tương đương tắt chế độ không giám sát; kết quả bật/tắt bằng CLI cũng phản ánh trên công tắc này. Chỉ tắt hoặc gỡ dịch vụ thì vẫn giữ danh tính của máy. Khi gỡ toàn bộ ứng dụng, có thể chọn xóa ID thiết bị của máy, mật khẩu đã lưu và danh sách thiết bị đáng tin cậy để đăng ký lại sau khi cài lại. Gỡ cài đặt im lặng mặc định giữ danh tính của máy.
=======
关闭设置中的“开机自启”等同于禁用无人值守模式；CLI 的启停结果也会反映在该开关中。单独禁用或卸载服务会保留机器身份。卸载客户端时，勾选“同时删除 CrossDesk 本地数据”会清除机器设备 ID 和本机访问密码、可信设备、当前用户的设置和连接记录，以及应用和 Windows 服务日志。保存在 Windows 凭据管理器中的远端连接密码和锁屏密码可能仍会保留。清理后，重新安装并成功注册会获得新的设备 ID 和密码。默认不勾选，静默卸载也会保留这些数据。
>>>>>>> a427a022

Khi máy chủ self-host từ chối ID của máy này, nhấn **Kết nối lại** trên thanh trạng thái để thử lại ID cũ hoặc chọn **Đăng ký ID thiết bị mới**. Sau khi đăng ký thành công, ứng dụng lưu ID và mật khẩu mới do máy chủ đó cấp; máy điều khiển cần dùng chúng để kết nối lại. Khi máy chủ nền đang giữ kết nối signaling, máy chủ nền sẽ thực hiện kết nối lại và đăng ký.

<details>
<summary>Triển khai thủ công và lệnh quản lý dịch vụ</summary>

Giữ thư mục cài đặt đầy đủ; khi tự triển khai sản phẩm biên dịch, đặt `CrossDesk.exe`, `crossdesk_service.exe`, `crossdesk_session_helper.exe` và toàn bộ `.dll` của cùng lần biên dịch vào cùng thư mục. Mở PowerShell với quyền quản trị viên tại đó, thực hiện theo nhu cầu:

```powershell
.\CrossDesk.exe --service-install
.\CrossDesk.exe --service-start
.\CrossDesk.exe --service-status
.\CrossDesk.exe --service-ping
# Dừng hoặc gỡ dịch vụ
.\CrossDesk.exe --service-stop
.\CrossDesk.exe --service-uninstall
```

</details>

Khi gặp “Dịch vụ Windows từ xa không khả dụng”, kiểm tra cài đặt và trạng thái dịch vụ trên máy tính được điều khiển; kết nối màn hình thông thường vẫn dùng được, khả năng điều khiển giao diện được bảo vệ sẽ bị giới hạn.

<a id="self-hosting"></a>

## Máy chủ self-host

Bạn có thể tự triển khai dịch vụ signaling và TURN relay, rồi nhập thông tin kết nối trong **☰ → Cài đặt → Chung → Cấu hình máy chủ self-host** của ứng dụng máy tính. Máy điều khiển và máy được điều khiển đều cần bật cùng bộ cấu hình.

- [Hướng dẫn self-host](SELF_HOSTING.md): cách triển khai Compose hiện tại, cài đặt ứng dụng, tin cậy chứng chỉ và khắc phục sự cố.
- [CrossDesk Server](https://github.com/kunkundi/crossdesk-server): mã nguồn máy chủ và cấu hình phát hành.
- [CrossDesk Web Client](https://github.com/kunkundi/crossdesk-web-client): mã nguồn trình duyệt và tài liệu self-host.

<p align="center">
  <img src="images/desktop-self-hosted-zh.png" width="720" alt="Cài đặt máy chủ self-host" />
</p>
