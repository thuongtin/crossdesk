# Hướng dẫn sử dụng CrossDesk

[Về trang chủ dự án](../README.md) · [English](USER_GUIDE_EN.md)

Lần đầu sử dụng, hãy xem [tải xuống và cài đặt](../README.md#download) trước. Tài liệu này giới thiệu ứng dụng theo trình tự cài đặt, kết nối và thao tác hằng ngày; một số tính năng mới có thể chưa nằm trong gói đã phát hành, hãy xem thêm ghi chú phiên bản tương ứng.

[Cài đặt và quyền](#installation) · [Kết nối nhanh](#quick-start) · [Kết nối IP trực tiếp](#lan-direct) · [Thiết bị đáng tin cậy](#trusted-devices) · [Đánh thức máy](#wake-on-lan) · [DeskHub](#deskhub) · [Thao tác phiên](#session) · [Cài đặt và cập nhật](#settings) · [Cảm ứng trên di động](#mobile-input) · [iOS](#ios) · [Android](#android) · [HarmonyOS](#harmonyos) · [Windows không giám sát](#windows-service) · [Self-host](#self-hosting)

<a id="installation"></a>

## Thông tin cài đặt bổ sung và quyền hệ thống

Bộ cài Windows chuẩn bị driver màn hình ảo Amyuni và VB-CABLE bản tiêu chuẩn, dùng lại driver đã có sẵn trên máy. CrossDesk gắn thêm một màn hình ảo khi phiên không có màn hình (headless) hoặc chế độ riêng tư cần đến. Bản portable chuẩn bị các driver này ở lần dùng đầu tiên.

<<<<<<< db5712e7
Linux cung cấp hai gói có thể cài độc lập cho mỗi kiến trúc; **chọn một trong hai**:
=======
安装 VB-CABLE 时，Windows 可能把默认播放设备切到虚拟声卡。CrossDesk 会尝试恢复安装前的输出设备。如果驱动要求重启，请在重启后用原账户打开 CrossDesk 完成检查。如果使用另一个管理员账户运行安装包，请手动确认当前账户的声音输出。

**安装或更新后本机没有声音？** 打开 Windows **设置 → 系统 → 声音 → 输出**。如果输出变成了 `CABLE Input` 或 `CABLE In 16ch`，请选回常用的耳机或扬声器。若只有通话没有声音，请在 **更多声音设置 → 播放** 中右键单击常用设备，选择 **设置为默认通信设备**。

Linux 每个架构提供两个可独立安装的包，**选择其中一个**：
>>>>>>> upstream-v1.7.11-2-20261215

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

**Tăng tốc phần cứng NVIDIA trên Linux:** Đường mã hóa và giải mã NVIDIA trong gói amd64 dựng sẵn cần phần cứng tương thích, driver và thư viện thời gian chạy của driver (`libcuda.so.1`, `libnvidia-encode.so.1` và `libnvcuvid.so.1`), không cần bộ công cụ phát triển `nvidia-cuda-toolkit` đầy đủ. Hãy cài thư viện thời gian chạy khớp với driver qua bản phân phối hoặc nhà sản xuất GPU; tên gói khác nhau tùy bản phân phối và phiên bản driver. Gói mới không còn đề xuất cài CUDA Toolkit, nhưng không tự gỡ các thành phần đã cài trước đó.

**Lần chạy đầu trên macOS:** Theo lời nhắc của ứng dụng, cấp cho CrossDesk quyền **Ghi màn hình** (hệ thống mới có thể hiển thị là “Ghi màn hình và âm thanh hệ thống”) và **Trợ năng** trong “Cài đặt hệ thống → Quyền riêng tư & Bảo mật”, rồi mở lại ứng dụng theo lời nhắc hệ thống. Quyền thứ nhất dùng để ghi hình màn hình, quyền thứ hai dùng cho nhập liệu bàn phím và chuột từ xa.

Để xem trạng thái cấp quyền ngay trong CrossDesk, mở **Cài đặt → Chung → Bảo vệ quyền riêng tư → Quản lý quyền hệ thống**. Nếu sau khi nâng cấp vẫn bị màn hình đen hoặc không thao tác được bàn phím và chuột, xem [sửa quyền macOS](FAQ.md#macos-đã-kết-nối-nhưng-màn-hình-đen-hoặc-không-thao-tác-được-bàn-phím-và-chuột).

Cùng hộp thoại này cho biết micrô ảo tích hợp đã được cài trên máy Mac được điều khiển hay chưa. [Thiết lập micrô trên macOS](#macos-virtual-microphone)

**Cập nhật và gỡ cài trên macOS:** Từ v1.7.7-7, bộ cài PKG cài thêm một helper cập nhật chạy nền, nhờ đó các lần cập nhật trong ứng dụng không hỏi mật khẩu quản trị viên nữa. macOS hiện thông báo “Background Items Added”, và helper nằm trong “Cài đặt hệ thống → Cài đặt chung → Mục đăng nhập” (Login Items), phần **Cho phép trong nền** (Allow in the Background), dưới tên CrossDesk. Các bản sau v1.7.10-2 không bao giờ hỏi mật khẩu khi cập nhật: nếu helper bị tắt ở mục này hoặc bị ứng dụng dọn dẹp như Mole gỡ, CrossDesk tự thay ứng dụng khi làm được mà không cần quyền quản trị, còn không thì hiện hướng dẫn: bật lại CrossDesk trong **Cho phép trong nền**, hoặc tải gói `.pkg` mới từ trang Releases và cài tay. Lần cập nhật từ bản cũ hơn vẫn do bản cũ thực hiện, nên có thể hỏi mật khẩu một lần: khi bản đang cài là v1.7.7-6 trở về trước, hoặc khi helper đã bị gỡ (lần cài đó cài lại helper); nếu helper đang bị tắt thì bản cũ hỏi ở mọi lần cập nhật cho tới khi bạn bật lại. Để gỡ CrossDesk hoàn toàn, chạy trong Terminal:

```bash
sudo /Library/PrivilegedHelperTools/cn.crossdesk.app.uninstall
```

Lệnh này thoát CrossDesk nếu đang chạy, rồi gỡ ứng dụng, helper cập nhật, mục tự khởi động cùng hệ thống của mọi người dùng, micrô ảo CrossDesk Microphone và cuối cùng là chính trình gỡ cài; cài đặt trong thư mục người dùng được giữ lại. Thiết bị CrossDesk Microphone còn hiện trong danh sách âm thanh tới lần khởi động lại máy kế tiếp. Nếu macOS chặn Terminal xóa ứng dụng, hãy cho phép Terminal trong “Cài đặt hệ thống → Quyền riêng tư & Bảo mật → Quản lý ứng dụng” (App Management), hoặc kéo CrossDesk.app vào Thùng rác, rồi chạy lại lệnh. Nếu chỉ kéo CrossDesk.app vào Thùng rác, helper cập nhật tự gỡ chính nó trong vòng khoảng một phút (trừ khi bạn đã tắt helper trong Mục đăng nhập), còn mục tự khởi động và trình gỡ cài vẫn ở lại; chạy lệnh trên, kể cả sau khi đã kéo ứng dụng vào Thùng rác, để gỡ hết.

<a id="quick-start"></a>

## Kết nối nhanh

### Kết nối từ máy tính khác bằng ID thiết bị

1. **Chuẩn bị máy tính được điều khiển.** Cài đặt và chạy CrossDesk, chuyển sang chế độ kết nối ID, chờ phía dưới hiển thị “Đã kết nối máy chủ”. Xem **ID máy này** và **Mật khẩu** trong “Màn hình máy này” bên trái rồi cung cấp cho máy điều khiển.
2. **Nhập ID máy từ xa.** Tại “Máy tính từ xa → ID máy từ xa” bên phải máy điều khiển, nhập **ID gồm 9 chữ số** của máy được điều khiển, nhấn **Kết nối**.
3. **Hoàn tất xác minh mật khẩu.** Nhập mật khẩu kết nối hiện tại của máy được điều khiển theo hộp thoại, xác nhận rồi chờ hình ảnh từ xa xuất hiện. Khi cần lưu mật khẩu, chọn “Nhớ mật khẩu”.
4. **Xem kết nối gần đây.** Dùng các nút bên cạnh **Kết nối gần đây** để chuyển giữa kết nối đi và kết nối đến. Danh sách kết nối đi mở mặc định, cho phép kết nối lại, sửa tên thiết bị, đổi nhóm hoặc xóa lịch sử. Danh sách kết nối đến cho biết ai đã kết nối tới máy này và vào lúc nào. Mỗi thẻ hiển thị ID của máy điều khiển, hoặc địa chỉ IP nguồn với kết nối IP trực tiếp. Kết nối mới từ cùng một nguồn sẽ cập nhật thẻ của nguồn đó. Dùng **…** để sửa tên hoặc xóa bản ghi.

Nút mắt bên cạnh mật khẩu cố định của máy này dùng để hiện / ẩn mật khẩu, nút làm mới tạo mật khẩu ngẫu nhiên mới, nút bút chì cho phép đổi thủ công. Mật khẩu cố định gồm **6 chữ số hoặc chữ cái tiếng Anh**. Khi đổi hoặc làm mới, cần giữ kết nối máy chủ; chờ đổi thành công và ứng dụng kết nối lại rồi mới sao chép mật khẩu hiện tại. Máy điều khiển đã lưu mật khẩu cũ cần nhập lại.

Ứng dụng máy tính lưu các mật khẩu kết nối đã nhớ trong kho thông tin xác thực của hệ thống, gắn với người dùng hiện tại. Sau khi nâng cấp, lần đầu mở danh sách kết nối gần đây của một máy chủ, ứng dụng chuyển mật khẩu đã lưu sang kho mới lần lượt từng thiết bị. CrossDesk chỉ xóa bản mã hóa cũ sau khi đọc lại và xác minh mật khẩu đã lưu vào kho. Nếu kho không khả dụng, ứng dụng giữ bản ghi cũ và thử lại ở lần tải lịch sử sau. Sau khi hạ cấp, ứng dụng bản cũ có thể hỏi lại mật khẩu. Muốn lưu mật khẩu màn hình khóa, cần chọn riêng trong hộp thoại mở khóa.

Trên macOS, CrossDesk chuẩn bị một mục Keychain dùng chung tên `CrossDesk Saved Passwords` ở lần đầu bạn mở cửa sổ chính. Nếu macOS xin quyền truy cập, hãy chọn **Luôn cho phép** (Always Allow) để dùng lại sự chấp thuận đó khi lưu mật khẩu kết nối, mật khẩu màn hình khóa và khi thêm thiết bị. Khi CrossDesk khởi động ở thanh menu, ứng dụng chờ tới khi bạn mở cửa sổ chính. Nếu danh tính ký của ứng dụng thay đổi, macOS có thể hỏi lại quyền truy cập.

Mật khẩu kết nối do các bản phát hành cũ lưu được chuyển thẳng vào mục dùng chung. Nếu bạn từng dùng bản dựng phát triển lưu mỗi thiết bị một mục Keychain, CrossDesk cũng chuyển các mật khẩu kết nối đọc được của máy chủ hiện tại ở lần đầu mở cửa sổ. Các mục được bảo vệ riêng lẻ được giữ nguyên cho tới khi bạn kết nối thủ công tới thiết bị đó, lúc macOS có thể xin quyền truy cập.

Để cập nhật mật khẩu đã nhớ trên máy điều khiển, mở **…** trên thẻ kết nối đi gần đây của thiết bị rồi chọn **Sửa mật khẩu kết nối** hoặc **Sửa mật khẩu màn hình khóa**. Nếu tài khoản hệ thống từ xa chưa được liên kết, hãy xác nhận mật khẩu ở lần kết nối tiếp theo khi máy đang khóa. Chọn **Tự đăng nhập lần sau** để liên kết tài khoản sau khi mở khóa thành công.

**Mật khẩu tạm thời.** Trên máy tính được điều khiển, trong thẻ **Màn hình máy này**, mở danh sách **Mật khẩu cố định** rồi chọn **Mật khẩu tạm thời**. Trong danh sách **Thời hạn**, chọn 5 phút, 10 phút (mặc định), 30 phút, 1 giờ, 1 ngày hoặc 7 ngày. Trong danh sách **Giới hạn số lần kết nối**, chọn **Không giới hạn** (mặc định), 1, 3, 5, 10, hoặc chọn **Tùy chỉnh** rồi nhập một số nguyên từ 1 đến 9999. Mỗi lần chấp nhận một kết nối mới sẽ trừ một lượt; nhập sai mật khẩu không bị trừ lượt. Sau khi nhấn **Tạo**, nút **Sao chép lời mời** sao chép cùng lúc ID thiết bị hoặc địa chỉ IP trực tiếp của chế độ hiện tại và mật khẩu tạm thời. Người nhận chỉ cần nhập vào ô mật khẩu kết nối quen thuộc trên ứng dụng máy tính, có hoặc không có dấu gạch ngang ở giữa đều được.

Máy được điều khiển hiển thị thời gian còn lại và số lượt còn lại; nhấn **Thu hồi** để kết thúc lời mời sớm. Khi mật khẩu hết hạn, hết lượt hoặc bị thu hồi, các phiên đã thiết lập vẫn tiếp tục. Mật khẩu tạm thời chỉ dùng cho lời mời này; máy điều khiển không lưu mật khẩu tạm thời và giữ nguyên mật khẩu cố định đã nhớ trước đó. Chế độ ID cần dịch vụ signaling hỗ trợ mật khẩu tạm thời. Với IP trực tiếp, chính máy tính được điều khiển cấp và kiểm tra mật khẩu, nên đóng ứng dụng trên máy được điều khiển hoặc tắt IP trực tiếp cũng kết thúc lời mời.

<a id="lan-direct"></a>

### Kết nối IP trực tiếp qua mạng LAN

Ứng dụng máy tính thông thường trên Windows, macOS, Linux có thể khởi tạo hoặc nhận kết nối IP trực tiếp. Điện thoại hoặc máy tính bảng Android, iOS và HarmonyOS có thể khởi tạo kết nối. Địa chỉ IPv4 hoặc IPv6 của máy điều khiển và máy tính cần truy cập được nhau; kết nối vẫn thiết lập được khi không có Internet.

**Kết nối từ điện thoại hoặc máy tính bảng.** Trên máy tính, bật IP trực tiếp và sao chép địa chỉ đang hiển thị. Trên màn hình chính của ứng dụng di động, dán địa chỉ vào ô **ID thiết bị, IP hoặc tên miền**, nhấn **Kết nối**, rồi nhập **Mật khẩu kết nối IP trực tiếp** của máy tính. Lần đầu iOS hỏi quyền truy cập mạng cục bộ, hãy chọn cho phép.

1. **Chọn chế độ kết nối.** Trong **Cài đặt → Chung → Kết nối mạng**, chọn **Chỉ kết nối IP trực tiếp** hoặc **ID và IP trực tiếp**. Ở chế độ kép, dùng nút góc trên bên trái để mở giao diện kết nối IP trực tiếp.
2. **Lấy địa chỉ bên kia.** Máy được điều khiển xem địa chỉ trong “IP / cổng máy này”; nút sao chép sẽ sao chép đầy đủ `IP:cổng`. Khi có nhiều địa chỉ, chọn địa chỉ mà máy điều khiển truy cập được.
3. **Kết nối và xác minh.** Máy điều khiển nhập ví dụ `192.168.1.20:52888` hoặc `[2001:db8::20]:52888` trong “IP hoặc tên miền máy từ xa”, nhấn “Kết nối”, rồi nhập mật khẩu cố định hoặc mật khẩu tạm thời của máy được điều khiển trong chế độ này. Nếu bỏ cổng, dùng **52888**. Cũng có thể nhập `home.example.net` hoặc `home.example.net:55001`. Tên DDNS IPv6 công cộng chỉ có bản ghi AAAA có thể nhập trực tiếp; tường lửa công cộng cần mở cổng TCP dùng để thương lượng và đường UDP thực tế được dùng. Trong cùng mạng LAN, có thể nhập tên mà máy được điều khiển công bố, ví dụ `mini.local`. Máy điều khiển Windows và Linux hỗ trợ tìm các tên này qua multicast trong mạng LAN.
4. **Lưu và kết nối lại.** Bạn có thể chọn “Nhớ mật khẩu” trong hộp thoại mật khẩu. Trên máy tính, kết nối gần đây hiển thị riêng theo chế độ ID / IP; không chọn vẫn lưu lịch sử thiết bị, nhưng lần sau cần nhập lại mật khẩu. Bạn có thể kết nối lại, sửa tên gợi nhớ hoặc xóa lịch sử từ thẻ.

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

**Chỉ kết nối ID** đóng các phiên IP và giải phóng cổng lắng nghe của chúng. Chuyển lại **ID và IP trực tiếp** sẽ khôi phục mật khẩu IP và cổng đã lưu. Ở chế độ kép, nút góc trên bên trái chọn giao diện kết nối.

**Chỉ kết nối IP trực tiếp** đóng các phiên ID đang chạy và dừng kết nối máy chủ tín hiệu ID, cả máy chủ công cộng lẫn máy chủ self-host. Phiên IP tiếp tục dùng mật khẩu IP trực tiếp và chính sách thiết bị đáng tin cậy đã cấu hình. Chọn chế độ khác để dùng lại kết nối ID.

- Trên **Windows**, để truy cập một máy không có Internet ngay từ trước khi đăng nhập, chọn **Chỉ kết nối IP trực tiếp**, bật **Tự khởi động cùng hệ thống** trong ứng dụng Release đã cài rồi lưu. Dùng địa chỉ LAN, cổng và mật khẩu IP trực tiếp của máy được điều khiển. Máy được điều khiển chạy thường trực nhận kết nối trước cả khi ứng dụng máy tính khởi động. Khi đổi chế độ của một máy đã thiết lập, chờ cửa sổ chính xác nhận chế độ mới.
- **Linux:** Cơ chế giám sát desktop đồ họa khởi động lại đúng hồ sơ đó và giữ cài đặt. Chế độ headless trên Linux thoát cùng hồ sơ đó chứ không quay về kết nối ID. Người dùng khác hoặc hồ sơ XDG riêng có cài đặt riêng.
- **Đây không phải tường lửa mạng.** Đổi mật khẩu ID, trạng thái online của thiết bị và thông báo đều cần máy chủ tín hiệu nên không dùng được ở chế độ chỉ IP. Mật khẩu IP và xác thực thiết bị đáng tin cậy vẫn hoạt động cục bộ. Việc kiểm tra cập nhật ứng dụng và các liên kết độc lập vẫn có thể dùng mạng.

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

网格、顶部缩略图和只读放大视图都会显示各台电脑的鼠标光标。接管操控后，放大画面中的光标跟随本机鼠标。释放操控后，光标恢复跟随远端鼠标。

<p align="center">
  <img src="images/desktop-deskhub-focus-zh.png" width="960" alt="Chế độ phóng to DeskHub: hình thu nhỏ thiết bị phía trên, hình ảnh chính phía dưới, nút chỉ xem, bật điều khiển nhóm và tiếp quản điều khiển; hình ảnh minh họa" />
</p>

**Điều khiển nhóm:** Trong chế độ phóng to, nhấn “Bật điều khiển nhóm” để đồng bộ thao tác bàn phím và chuột của thiết bị hiện tại đến **tất cả thiết bị đã kết nối**, kể cả nhóm khác, trang khác và kết nối không hiển thị trong bức tường; phạm vi không bị giới hạn bởi lựa chọn hàng loạt. Các thiết bị nhận cùng tọa độ và phím; không điều chỉnh tỷ lệ riêng khi kích thước màn hình khác nhau. Nhả điều khiển đồng thời kết thúc điều khiển nhóm.

Kết nối DeskHub mặc định tắt tiếng; khi cần âm thanh, bật qua “Chọn → Thêm → Bật tiếng”. **Trạng thái mạng** phía dưới cho phép xem kết nối trực tiếp / relay, trạng thái mã hóa, tốc độ truyền nhận, độ trễ video, tỷ lệ mất gói, độ phân giải và tốc độ khung hình của tất cả thiết bị đã kết nối. Khi cần bộ công cụ đầy đủ cho một phiên như chuyển màn hình, chế độ riêng tư, bạn có thể nhấn thiết bị đã kết nối trong “Kết nối gần đây” của cửa sổ chính để mở cửa sổ phiên riêng.

**Đóng DeskHub sẽ ngắt toàn bộ kết nối thiết bị từ xa và đóng các cửa sổ phiên riêng dùng chung kết nối; thu nhỏ không ngắt kết nối.** Nhóm, trang và phạm vi lựa chọn không giới hạn phạm vi ngắt khi đóng. Xem thêm thao tác, chiến lược xem trước và tương thích phiên bản trong [tài liệu DeskHub](deskhub.md).

<a id="session"></a>

## Thao tác thường dùng trong phiên

Mỗi kết nối từ xa có cửa sổ điều khiển riêng, bạn có thể xem nhiều thiết bị cùng lúc. Lần đầu kết nối đến một thiết bị, cửa sổ dùng kích thước mặc định. Khi kết nối lại, cửa sổ trở về kích thước cửa sổ thường lần gần nhất trước khi đóng của thiết bị đó. Chuyển cửa sổ là chuyển đích điều khiển bàn phím và chuột. Đóng cửa sổ của một kết nối thường sẽ ngắt thiết bị đó, các kết nối khác vẫn chạy. Nếu DeskHub vẫn đang dùng thiết bị, đóng cửa sổ riêng vẫn giữ hình xem trước trong DeskHub. Nhấn nút mở rộng để mở thanh điều khiển đang thu gọn. Di chuột lên biểu tượng để xem gợi ý.

Khi phiên ID đang chạy mà mạng chập chờn (đổi Wi-Fi, bật hoặc tắt VPN, máy này vừa ngủ dậy) hoặc máy được điều khiển thoát rồi mở lại CrossDesk, cửa sổ điều khiển vẫn mở và báo “Đang kết nối lại...” thay vì đóng ngay. Nếu kết nối không tự hồi, ứng dụng thử nối lại trong tối đa 2 phút, giãn dần khoảng cách giữa các lần thử, và chỉ báo “Không thể kết nối lại với thiết bị từ xa.” khi vẫn không được. Chỉ phiên dùng mật khẩu bạn đã chọn “Nhớ mật khẩu” mới tự kết nối lại; mã mời, mật khẩu tạm thời và mật khẩu không lưu không bao giờ được dùng lại, khi đó cửa sổ báo lỗi như trước. Ứng dụng không thử lại khi máy được điều khiển chủ động ngắt bạn, khi mật khẩu bị đổi, hoặc khi bạn đóng cửa sổ. Kết nối IP trực tiếp và DeskHub không tự kết nối lại. Để cửa sổ chờ được qua lần máy kia thoát và mở lại, máy đó cần chạy bản CrossDesk có báo trước khi khởi động lại; với bản cũ, bản upstream hay ứng dụng di động, phiên vẫn tự nối lại khi mạng chập chờn, còn khi máy đó thoát thì cửa sổ đóng như trước.

| Mục | Công dụng |
| --- | --- |
| Thẻ màn hình trên thanh tiêu đề | Chọn một thẻ để chuyển màn hình. Dùng nút tách của thẻ để đưa màn hình đó ra cửa sổ riêng. Cửa sổ chính luôn giữ ít nhất một màn hình. Đóng cửa sổ đã tách để trả thẻ về. Nhấn, kéo, cuộn hoặc gõ phím trong cửa sổ đã tách để điều khiển màn hình đó. Chế độ chỉ xem áp dụng cho mọi cửa sổ của phiên. |
| Chỉ xem | Trước khi kết nối, có thể bật **Chỉ xem** trong “Máy tính từ xa”. Cũng có thể nhấn hình tam giác phát ở nửa trái của nút hai nửa dưới thẻ kết nối gần đây; khi di chuột lên sẽ hiện gợi ý **Chỉ xem**. Mũi tên ở nửa phải dùng để kết nối bình thường. Phiên khi đó không gửi thao tác bàn phím, chuột tới máy từ xa ngay từ lúc thiết lập. Trong phiên, nhấn biểu tượng màn hình có hình con mắt trên thanh công cụ phiên để chuyển chế độ. Khi chỉ xem, bạn vẫn có thể nghe âm thanh, chuyển màn hình và chỉnh chất lượng hình ảnh. |
| Phím tắt Windows | Nhấn biểu tượng Windows để mở menu. `Ctrl+Alt+Del` mở màn hình bảo mật của Windows từ xa, cần máy được điều khiển bật dịch vụ điều khiển màn hình khóa. `Win+L` khóa máy từ xa, `Win` mở hoặc đóng menu Start của máy từ xa. Nhấn `Ctrl+Alt+Del` trên bàn phím vật lý của máy điều khiển Windows sẽ mở màn hình bảo mật của chính máy này. |
| Loa | Phát âm thanh / tắt tiếng |
| Micrô | Gửi micrô mặc định của máy điều khiển tới ứng dụng trên máy được điều khiển. Xem [Chuyển tiếp micrô](#microphone-forwarding). |
| Thư mục | Mở cửa sổ duyệt tệp hai khung, duyệt thư mục máy này và máy từ xa, truyền tệp và thư mục hai chiều |
| Chế độ chơi game | Nhấn biểu tượng tay cầm, rồi đưa chuột vào hình ảnh từ xa để xoay góc nhìn liên tục. Muốn hủy, nhấn lại tay cầm khi con trỏ đang ở trên thanh công cụ. Khi đang chơi, nhấn **Esc** hoặc chuyển cửa sổ để thoát. Chỉ có khi máy được điều khiển hỗ trợ nhập chuột tương đối. |
| Cài đặt hình ảnh | Điều chỉnh chất lượng hình ảnh, tốc độ khung hình ghi hình, độ phân giải từ xa được hỗ trợ và tùy chọn hình ảnh trong phiên hiện tại |
| Trạng thái mạng | Xem lưu lượng, tỷ lệ mất gói, tốc độ khung hình, độ phân giải, trực tiếp / relay, trạng thái mã hóa, bộ mã hóa máy được điều khiển và bộ giải mã máy điều khiển |
| Chế độ riêng tư | Bật hoặc tắt chế độ riêng tư của máy tính được điều khiển; di chuột để xem trạng thái hiện tại và thao tác khả dụng |
| Toàn màn hình | Bật / tắt toàn màn hình cho cửa sổ phiên hiện tại bằng `Globe+F` trên macOS hoặc `Ctrl+Alt+F` trên Windows, kể cả ở chế độ chỉ xem. Khi điều khiển Windows từ xa, Ctrl và Alt vẫn được gửi đi bình thường, còn phím F được xử lý trên máy này. |
| Ngắt kết nối | Kết thúc phiên từ xa hiện tại |

<<<<<<< db5712e7
**Toàn màn hình cho cửa sổ đã tách.** Trên máy điều khiển Windows, macOS, Linux và máy tính HarmonyOS, nhấn nút toàn màn hình cạnh thẻ màn hình của cửa sổ đã tách để xem toàn màn hình trên màn hình chứa cửa sổ đó. Nút “Thoát toàn màn hình” ở giữa cạnh trên màn hình hiển thị trong 3 giây rồi thu lại thành một vạch ngắn. Đưa chuột lên vạch ngắn và giữ một lúc, rồi nhấn “Thoát toàn màn hình” để trở lại cửa sổ. Chế độ chỉ xem cũng dùng được.
=======
桌面控制端会按设备记住控制栏中的**隐私屏、声音和全屏**选择。重连时，主会话窗口会恢复上次的声音和全屏设置。隐私屏以被控端确认的选择为准。若上次选择开启，控制端会在收到画面并确认隐私屏可用后请求开启。仅观看和桌面墙预览不会发起此请求。若上次选择关闭，被控端仍可按自己的设置自动开启隐私屏。

**独立显示窗口全屏。** 在 Windows、macOS、Linux 和鸿蒙 PC 控制端，点击独立窗口显示屏标签旁的全屏按钮，可在该窗口所在的显示器上全屏观看。屏幕顶部中央的“退出全屏”会显示 3 秒，然后收成短横线。将鼠标移到短横线上稍作停留，再点击“退出全屏”即可恢复窗口。仅观看模式也可使用。
>>>>>>> upstream-v1.7.11-2-20261215

**Bàn phím vật lý và phím tắt cục bộ.** Nhấn vào hình ảnh từ xa và giữ cửa sổ phiên ở phía trước. Khi đang bắt phím, Windows, macOS có quyền Trợ năng, và máy tính HarmonyOS có quyền chặn bàn phím có thể chặn và chuyển tiếp các phím F1–F12 tiêu chuẩn, phím điều hướng và các phím tắt được gửi tới ứng dụng. Nếu hàng phím trên cùng của máy Mac đang chỉnh độ sáng hoặc âm lượng, giữ Fn hoặc Globe để gửi phím chức năng tiêu chuẩn. Trên X11, CrossDesk không chiếm giữ bàn phím. Trên Wayland, ứng dụng chỉ nhận các phím được gửi tới cửa sổ. Super và Alt+Tab vẫn có thể tác động lên desktop Linux cục bộ.

Trên macOS, toàn màn hình đưa phiên sang một Space riêng. Vuốt ba ngón sang trái hoặc phải trên trackpad để chuyển giữa Space đó và desktop.

**Cài đặt → Chung → Giao diện → Toàn màn hình chìm đắm** được bật mặc định. Thanh menu và Dock của máy này luôn ẩn, thanh công cụ phiên bắt đầu ở cạnh dưới. Muốn chuyển màn hình hoặc mở cửa sổ màn hình riêng, hãy thoát chế độ toàn màn hình chìm đắm rồi dùng các thẻ màn hình trên thanh tiêu đề. Muốn dùng Split View cùng một ứng dụng trên máy này, hãy tắt toàn màn hình chìm đắm rồi lưu. Nếu phiên đang ở toàn màn hình, hãy thoát toàn màn hình trước, sau đó chọn Split View từ nút cửa sổ màu xanh lá. Thanh menu và Dock trở lại hành vi thông thường ở lần tiếp theo phiên vào toàn màn hình.

Bật **Chỉ xem** sẽ nhả các phím và nút chuột đang giữ, dừng chuyển tiếp micrô và tạm dừng đồng bộ clipboard của kết nối này. Điều khiển lại để bật lại micrô, bắt đầu truyền tệp hoặc đổi độ phân giải màn hình từ xa.

Khi có máy điều khiển kết nối, máy tính được điều khiển hiển thị **Đang được điều khiển** và số thiết bị đang kết nối ở bên trái menu **☰** góc trên bên phải cửa sổ chính. Nhấn **Đang được điều khiển** để mở danh sách thiết bị, chọn một máy điều khiển để gửi tệp hoặc ngắt kết nối. Nhấn ra ngoài bảng hoặc nhấn Esc để thu gọn danh sách.

<<<<<<< db5712e7
Theo mặc định, ứng dụng máy tính đồng bộ văn bản và tệp đã sao chép theo cả hai chiều. **Cài đặt → Chung → Bảo vệ quyền riêng tư → Đồng bộ clipboard** quyết định quyền truy cập clipboard cho mọi kết nối trên máy này. Khi tùy chọn này bật, dùng thanh công cụ phiên để bật hoặc tắt đồng bộ cho thiết bị hiện tại; CrossDesk ghi nhớ lựa chọn này khi bạn kết nối lại. Tắt đồng bộ cho một thiết bị sẽ thu hồi các tệp đang chờ thiết bị đó nhận. Bật lại để chia sẻ lần sao chép tiếp theo mà không cần kết nối lại. Bạn có thể đổi nơi nhận tệp trong “Cài đặt → Chung → Đường dẫn lưu tệp”. Đóng cửa sổ chính sẽ ẩn cửa sổ và giữ chương trình chạy; để thoát hoàn toàn, dùng mục thoát trong khay hệ thống hoặc thanh menu.
=======
桌面端默认双向同步剪贴板中的文本、图片和文件。文本和截图静默同步，仅在接收文件或文件夹时显示传输通知。“设置 → 常规 → 隐私保护 → 剪贴板同步”是本机所有连接的总开关。总开关开启时，可在串流窗口的控制栏单独开启或关闭当前设备的同步，重连时会沿用该设备的选择。关闭某台设备的同步会撤销该设备待粘贴的图片和文件。重新开启后，从下一次复制开始同步，无需重连。接收文件的位置可在“设置 → 常规 → 文件保存路径”调整。关闭主窗口会隐藏窗口并保持程序运行；需要完全退出时使用系统托盘或菜单栏中的退出入口。

要**粘贴截图**，请先将两端的 Windows、macOS 或 Linux 客户端更新到支持图片剪贴板的版本。在一端将截图复制到剪贴板，在另一端支持图片的输入框或编辑器中按 `Ctrl+V`（macOS 使用 `⌘V`）。无需先保存文件。CrossDesk 先同步图片信息，粘贴或应用读取图片时再传输 PNG。剪贴板管理器也可能主动读取图片。Linux 粘贴图片无需 FUSE。在文件管理器中复制的 PNG 仍按文件传输。
>>>>>>> upstream-v1.7.11-2-20261215

Ứng dụng máy tính Windows, macOS và Linux hỗ trợ sao chép dán tệp hai chiều; cả hai bên đều cần phiên bản hỗ trợ dán theo yêu cầu. Sao chép tệp trong trình quản lý tệp hệ thống rồi chuyển về cửa sổ điều khiển từ xa hiện tại chỉ đồng bộ danh sách tệp; chỉ bắt đầu truyền khi dán ở đầu kia (menu chuột phải hoặc phím tắt: Windows/Linux dùng `Ctrl+V`, macOS Finder dùng `⌘V`). Góc dưới bên phải bên nhận hiển thị tiến độ nhận lô tệp này; khi hoàn tất, thao tác dán tự tiếp tục, không cần dán lại. Bạn cũng có thể sao chép tệp ở máy từ xa rồi về máy này để dán, không cần mở cửa sổ truyền tệp.

<<<<<<< db5712e7
Mỗi lần sao chép tối đa 128 tệp thông thường; với thư mục, hãy dùng truyền tệp hai khung. Truyền qua clipboard được xử lý như sao chép, không xóa tệp nguồn; bên nhận có thể hủy cả lô. Thông báo tiến độ tự thu gọn sau khi hoàn tất hoặc hủy; bên gửi không mở hộp tiến độ gửi tệp. Hãy giữ kết nối và CrossDesk trên cả hai bên chạy cho đến khi dán xong. Bộ nhớ đệm tải xuống được dọn khi thay clipboard, ngắt kết nối hoặc thoát; dán lại cùng lô tệp có thể dùng bộ nhớ đệm. Sao chép lại văn bản hoặc tệp làm danh sách cũ mất hiệu lực, lô cũ không ghi đè clipboard mới. Phiên nền và xem trước DeskHub không nhận các tệp được sao chép trên máy này.
=======
两端都升级后，可同时复制文件和文件夹，粘贴时保留子目录和空文件夹。每次最多选择 128 项，展开后最多 1024 项、32 层目录，清单大小上限为 60,000 字节。该限制只计算文件名、大小等信息。超出限制或有一端使用旧版时，请用双栏文件传输。所选内容不能包含符号链接或 Windows 重解析点（包括目录联接）。在 Windows 上粘贴时，清单中每项的相对路径须短于 260 个 UTF-16 代码单元。

剪贴板传输按复制处理，不删除源文件，接收端可取消整批传输。进度提示在完成或取消后自动收起；发送端不弹出文件发送进度框。粘贴完成前请保持连接及两端 CrossDesk 运行。下载缓存随剪贴板替换、断开连接或退出清理；同一批文件再次粘贴可使用缓存。重新复制文本或文件会使旧清单失效，旧批次不会覆盖新的剪贴板。后台会话和桌面墙预览不会接收本机复制的文件。
>>>>>>> upstream-v1.7.11-2-20261215

Bên nhận Linux tương thích FUSE 2 và FUSE 3, dùng thư viện thời gian chạy và công cụ mount hiện có của hệ thống để cung cấp tệp đọc theo yêu cầu. Khi chạy, thử FUSE 3 trước (`libfuse3.so.3` hoặc `libfuse3.so.4`), nếu không khả dụng thì thử FUSE 2 (`libfuse.so.2`). Người dùng hiện tại vẫn cần truy cập được `/dev/fuse` và mount hệ thống tệp FUSE.

Gói Debian khai báo phụ thuộc chọn một trong hai: `fuse3 (>= 3.2) | fuse (>= 2.9)`. Khi cài qua APT hoặc nâng cấp trong ứng dụng, có sẵn bất kỳ phiên bản nào đều đáp ứng phụ thuộc, không bắt buộc thay bằng phiên bản kia; nếu chưa có cả hai, trình quản lý gói cài FUSE 3 và thư viện thời gian chạy của nó. Nâng cấp trong ứng dụng giữ biện pháp bảo vệ không cho tự xóa gói. Dùng trực tiếp `dpkg -i` không tải phụ thuộc còn thiếu; nên dùng `sudo apt install ./ten-goi-cai-dat.deb`.

Nếu môi trường triển khai thủ công thiếu FUSE, hoặc container hay quyền hệ thống ngăn mount, bên nhận nhắc kiểm tra cài đặt FUSE và quyền mount, bạn vẫn có thể dùng cửa sổ truyền tệp; điều khiển từ xa, clipboard văn bản và sao chép tệp đến thiết bị khác không chịu giới hạn này.

Trên macOS, dùng Finder để dán vào thư mục cục bộ; tệp trùng tên được giữ lại và tệp mới được lưu bằng tên có số thứ tự.

Thanh tác vụ Windows hiển thị cửa sổ chính và cửa sổ điều khiển từ xa thành các nhóm riêng, cho phép chuyển và thu nhỏ riêng. Sau khi đóng cửa sổ chính, cửa sổ điều khiển từ xa và kết nối vẫn được giữ; khi cần cửa sổ chính, mở lại từ khay hệ thống. Biểu tượng thanh tác vụ của cửa sổ điều khiển từ xa chỉ xuất hiện khi có cửa sổ phiên; để ghim ứng dụng, hãy dùng biểu tượng cửa sổ chính.

Trên Linux, cửa sổ chính và cửa sổ điều khiển từ xa dùng mã nhóm ứng dụng khác nhau, hỗ trợ X11, XWayland và Wayland native; cách hiển thị thực tế trên thanh tác vụ do môi trường desktop và cài đặt nhóm quyết định. Đóng cửa sổ chính không ảnh hưởng kết nối từ xa; bạn có thể mở lại từ khay hệ thống. Để ghim ứng dụng, hãy dùng trình khởi chạy cửa sổ chính.

macOS giữ một biểu tượng ứng dụng CrossDesk trên Dock; cửa sổ chính và cửa sổ điều khiển từ xa có thể chuyển và thu nhỏ độc lập, không tự gộp thành thẻ cửa sổ hệ thống. Sau khi đóng cửa sổ chính, miễn còn cửa sổ hiển thị hoặc đã thu nhỏ, biểu tượng Dock vẫn được giữ và kết nối từ xa tiếp tục chạy; khi mọi cửa sổ đóng, ứng dụng ở lại thanh menu. Bạn có thể mở lại cửa sổ chính từ thanh menu.

Với H.265, Windows có thể dùng Media Foundation hoặc codec NVIDIA khi bật CUDA, macOS dùng VideoToolbox, Linux x86-64 bật CUDA dùng codec NVIDIA. Bản dựng Linux arm64 hỗ trợ mã hóa và giải mã phần mềm H.264 và AV1.

“Máy điều khiển” và “Máy được điều khiển” trong trạng thái mạng lần lượt hiển thị nền tảng và số phiên bản CrossDesk của mỗi bên. “Phương thức ghi hình” hiển thị backend ghi màn hình mà máy được điều khiển đang dùng, ví dụ DXGI hoặc ScreenCaptureKit. “Bộ mã hóa máy được điều khiển” và “Bộ giải mã máy điều khiển” hiển thị cách xử lý video thực tế đang dùng, giúp xác định có dùng tăng tốc phần cứng hay không. Thiết bị cũ không hỗ trợ hoặc chưa nhận dữ liệu sẽ hiển thị một dấu gạch ngang. Khi báo cáo hình ảnh giật, bạn có thể đính kèm các thông tin này.

<<<<<<< db5712e7
Trên máy được điều khiển chạy Windows 11, bật loa trên thanh công cụ phiên của máy điều khiển để nghe âm thanh của các ứng dụng, kể cả ứng dụng xuất riêng ra VB-CABLE. Khi bật **Chỉ phát âm thanh trên máy điều khiển**, không cần đổi đầu ra mặc định của Windows. CrossDesk tắt tiếng các thiết bị phát như loa và tai nghe, đồng thời giữ lại VB-CABLE tiêu chuẩn cho micrô từ xa. Nếu hệ thống không khởi động được việc thu âm từ nhiều thiết bị, bạn chỉ nghe được đầu ra mặc định.
=======
在控制端打开会话工具栏的扬声器，即可收听 Windows 被控端的默认播放设备。需要收听单独输出到耳机或 VB-CABLE 等其他设备的应用时，在被控端打开 **设置 → 常规 → 隐私保护 → 采集所有音频输出设备** 并保存。支持跨设备采集的 Windows 系统会显示此选项。保存后当前会话也会切换，跨设备采集启动失败时会回退到默认输出。

混音软件可能将麦克风声音送到某个播放设备。即使没有开启麦克风透传，控制端也能听到该设备被采集的声音。如果听到意外的麦克风声音，请关闭“采集所有音频输出设备”并保存。如果仍能听到，请检查混音软件是否把麦克风送到了默认播放设备。要立即停止收听所有远端声音，请关闭控制端工具栏的扬声器。
>>>>>>> upstream-v1.7.11-2-20261215

<a id="microphone-forwarding"></a>

### Chuyển tiếp micrô

Dùng micrô của bạn trong ứng dụng gọi điện, ghi âm hoặc trình duyệt trên máy tính từ xa. Máy được điều khiển cần ứng dụng CrossDesk cho Windows, macOS hoặc Linux có hỗ trợ chuyển tiếp micrô. Bạn cũng có thể chia sẻ micrô từ điện thoại hoặc máy tính bảng Android, iOS hoặc HarmonyOS.

<<<<<<< db5712e7
1. **Trên máy điều khiển**, kết nối rồi nhấn biểu tượng micrô trên thanh công cụ phiên. Trên di động, mở menu nổi của phiên và chạm **Chia sẻ micrô**. Cho phép CrossDesk dùng micrô nếu được hỏi. CrossDesk dùng đầu vào âm thanh mặc định của máy điều khiển.
2. **Trên máy được điều khiển**, mở ứng dụng bạn muốn dùng. Khi máy điều khiển đầu tiên kết nối tới máy Windows, CrossDesk chọn `CABLE Output` làm micrô mặc định cho ghi âm và liên lạc. Ứng dụng có thể dùng micrô mặc định của hệ thống. Với ứng dụng đã cấu hình một micrô cụ thể, hãy chọn thiết bị nêu trong bảng dưới đây. Sau khi bật chia sẻ trên máy điều khiển, hãy nói vào micrô và kiểm tra thanh mức âm đầu vào của ứng dụng trên máy được điều khiển có chuyển động hay không.
3. **Để dừng chia sẻ**, nhấn lại biểu tượng micrô hoặc ngắt kết nối. Trên di động, chuyển ứng dụng xuống nền hoặc bật chế độ chỉ xem cũng dừng chia sẻ; chạm nút micrô để chia sẻ lại. Mỗi phiên mới đều bắt đầu với chia sẻ micrô đang tắt. Mỗi lúc chỉ một máy điều khiển được chia sẻ micrô với một máy được điều khiển. Nút loa điều khiển riêng phần âm thanh bạn nghe từ máy được điều khiển.

Khi máy điều khiển cuối cùng ngắt kết nối, CrossDesk khôi phục các micrô mặc định trước đó của máy Windows được điều khiển. Nếu bạn đã chọn micrô mặc định khác trong lúc phiên chạy, CrossDesk giữ lựa chọn của bạn.
=======
1. **在控制端**连接被控电脑，点击会话工具栏上的麦克风图标。移动端打开悬浮菜单，选择 **共享麦克风**。首次出现权限提示时，允许 CrossDesk 访问麦克风。CrossDesk 使用控制端的系统默认输入设备。
2. **在被控端**打开要使用的应用。建立连接时，Windows 会保留原来的默认麦克风。开启共享后，CrossDesk 收到麦克风音频时才会将默认录音和通话麦克风切到 `CABLE Output`。应用可选择“系统默认”，也可手动选择下表中的设备。对着控制端麦克风说话，确认被控端应用的输入电平随之变化。
3. **结束共享**时，再次点击控制端的麦克风图标，或断开会话。移动端切到后台或开启仅观看也会停止共享，返回后可手动重新开启。新会话默认关闭共享，同一台被控电脑同时只接收一个控制端的麦克风。工具栏上的扬声器按钮单独控制回传给你的被控端声音。

关闭共享或正在共享麦克风的控制端断开后，Windows 被控端会恢复共享前的默认麦克风，即使其他控制端仍保持连接。如果你在共享期间改选了其他默认麦克风，CrossDesk 会保留你的选择。
>>>>>>> upstream-v1.7.11-2-20261215

| Máy được điều khiển | Micrô cần chọn trong ứng dụng trên máy được điều khiển | Thiết lập lần đầu |
| --- | --- | --- |
| macOS | `CrossDesk Microphone` | Bộ cài CrossDesk đã kèm micrô ảo. |
| Windows | `CABLE Output (VB-Audio Virtual Cable)` | Bộ cài Windows chuẩn bị driver. Bạn có thể chia sẻ micrô ngay khi các thiết bị âm thanh của driver sẵn sàng. Bản portable cài driver còn thiếu ở lần dùng đầu tiên. Để cài trước hoặc thử lại, mở **Cài đặt → Chung → Bảo vệ quyền riêng tư → Nhận micrô từ máy từ xa**. Nếu vừa gỡ VB-CABLE, hãy khởi động lại máy trước khi cài lại. VB-CABLE là phần mềm donationware của VB-Audio. [Ủng hộ tác giả hoặc mua giấy phép](https://vb-audio.com/Cable/). |
| Linux | `CrossDesk-Microphone` | CrossDesk tạo thiết bị trong phiên âm thanh của người dùng desktop khi bắt đầu chia sẻ. |

<a id="macos-virtual-microphone"></a>

#### Kiểm tra micrô ảo trên máy Mac được điều khiển

Mở **Cài đặt hệ thống → Âm thanh → Đầu vào** của macOS. Nếu thấy `CrossDesk Microphone` trong danh sách, hãy chọn thiết bị này trong ứng dụng họp hoặc ghi âm. **Khi kết nối vào chính máy Mac này để thử**, hãy giữ micrô vật lý làm đầu vào mặc định của hệ thống và chỉ chọn `CrossDesk Microphone` trong ứng dụng ghi âm.

- **Micrô chưa được cài.** Khi khởi động, CrossDesk mở hộp thoại quyền hệ thống. Nhấn **Cài đặt** bên cạnh **Micrô ảo tích hợp** và xác nhận cho trình cài đặt. Bạn có thể chọn **Để sau** rồi quay lại **Cài đặt → Chung → Bảo vệ quyền riêng tư → Quản lý quyền hệ thống** trong CrossDesk.
- **CrossDesk báo “Đã cài đặt” nhưng Âm thanh → Đầu vào không có thiết bị.** Hãy thử khởi động lại dịch vụ âm thanh trên máy Mac được điều khiển. Việc này làm gián đoạn mọi âm thanh trên máy Mac đó trong chốc lát, vì vậy hãy kết thúc các cuộc gọi hoặc bản ghi âm trước khi chạy lệnh sau trong Terminal.

  ```sh
  sudo killall coreaudiod
  ```

  Khi thiết bị đã xuất hiện trong **Âm thanh → Đầu vào**, mở lại ứng dụng ghi âm và chọn `CrossDesk Microphone`. Nếu hệ thống vẫn không có thiết bị, hãy khởi động lại máy Mac.

#### Chọn micrô trên máy Linux được điều khiển

Máy được điều khiển cần có phiên PulseAudio hoặc PipeWire-Pulse đang chạy. Bắt đầu chia sẻ trên máy điều khiển, rồi chọn `CrossDesk-Microphone` trong danh sách thiết bị đầu vào của ứng dụng trên máy được điều khiển. Nếu ứng dụng đã mở từ trước, hãy làm mới danh sách thiết bị hoặc mở lại phần cài đặt âm thanh của ứng dụng.

Khi dừng chia sẻ hoặc máy điều khiển ngắt kết nối, CrossDesk xóa các thiết bị mà nó đã tạo. Nếu bạn từng tự tạo micrô ảo theo hướng dẫn cũ, CrossDesk dùng lại thiết bị đó và giữ nguyên cho bạn dùng tiếp.

### Duyệt thư mục và truyền tệp

Đặt cửa sổ thư mục trên máy này cạnh cửa sổ chính của phiên CrossDesk. Ở một bên, chọn một hoặc nhiều tệp hay thư mục, nhấn giữ một mục rồi kéo sang bên kia. Thả **lên biểu tượng thư mục** để sao chép vào thư mục đó, hoặc **lên chỗ trống trong thư mục** để sao chép vào thư mục đang mở. Tệp nguồn được giữ nguyên, tệp trùng tên được lưu thành bản sao riêng. Khi kéo từ máy từ xa về máy này, nhấn trong hình ảnh từ xa, kéo ra ngoài cửa sổ phiên rồi mới thả. Nhấn Esc để hủy.

<<<<<<< db5712e7
Kéo thả hai chiều cần cập nhật cả hai bên. Các vị trí nhận diện được gồm File Explorer và desktop của Windows, Finder và desktop của macOS, cùng cửa sổ GNOME Files một thẻ trên X11 khi đã bật trợ năng. Cửa sổ điều khiển trên Linux có thể chạy trên X11 hoặc XWayland, và đích kéo ra trên máy này cũng phải nhận diện được qua X11. macOS cần cấp quyền Trợ năng cho CrossDesk và có thể cần thêm quyền tự động hóa để đọc thư mục của cửa sổ Finder. Khi dùng Wayland gốc hoặc trình quản lý tệp khác, hãy chọn thư mục trong cửa sổ duyệt tệp hai khung trên thanh công cụ phiên.
=======
双向拖放需要两端都升级。在 Windows 上，如果 CrossDesk 以管理员身份运行，从资源管理器拖入文件后，请核对目标设备和文件清单，再确认发送。可识别的位置包括 Windows 文件资源管理器和桌面、macOS 访达和桌面，以及 X11 上启用辅助功能的 GNOME 文件管理器单标签窗口。Linux 控制窗口可运行于 X11 或 XWayland，本机拖出目标也须可通过 X11 识别。macOS 需要授予 CrossDesk 辅助功能权限，读取访达窗口的目录时还可能需要自动化权限。使用原生 Wayland 或其他文件管理器时，可在会话工具栏的双栏文件管理器中指定目录。
>>>>>>> upstream-v1.7.11-2-20261215

Nhấn nút thư mục trên thanh công cụ phiên để xem đồng thời danh sách tệp máy này và máy từ xa. Bạn có thể nhập đường dẫn, về thư mục cha, lọc theo tên, chọn nhiều tệp hoặc thư mục rồi nhấn **Gửi đến máy từ xa** / **Gửi đến máy này**, hoặc kéo thả giữa hai khung. Thư mục đích cần tồn tại; tệp trùng tên được lưu riêng theo quy tắc đặt tên khi xung đột; duyệt thư mục từ xa cần máy được điều khiển tương thích.

Danh sách tác vụ phía dưới hiển thị trạng thái và tiến độ truyền, hỗ trợ hủy tác vụ chưa hoàn tất và xóa lịch sử đã hoàn tất. Đường dẫn, tên tệp và trạng thái hoàn tất trong hình đều là dữ liệu minh họa.

Trong lúc truyền tệp và thư mục, CrossDesk theo dõi độ trễ của chính luồng tệp. Khi đường mạng bắt đầu nghẽn, tốc độ gửi tệp được hạ xuống để hình ảnh và thao tác chuột phím vẫn mượt; khi mạng thông trở lại, tốc độ tự tăng lên. Vì vậy trên mạng chậm, truyền tệp trong lúc điều khiển có thể lâu hơn một chút. Tệp dán qua clipboard chưa được điều tốc theo cách này.

<p align="center">
  <img src="images/desktop-files-zh.png" width="960" alt="Cửa sổ truyền tệp: danh sách tệp máy này và máy từ xa, hướng gửi và trạng thái tác vụ; dữ liệu minh họa" />
</p>

### Điều chỉnh hình ảnh trong phiên

Sau khi kết nối thành công, nhấn **Cài đặt hình ảnh** (biểu tượng thanh trượt) trên thanh công cụ để đổi ngay trong phiên chất lượng thấp / trung bình / cao, tốc độ khung hình mục tiêu, cùng ưu tiên độ mượt / ưu tiên chất lượng / cân bằng. Máy được điều khiển hỗ trợ tốc độ khung hình cao cho phép chọn **30 / 60 / 120 / 144 FPS**. Máy được điều khiển phiên bản cũ có hỗ trợ cài đặt hình ảnh cho phép chọn 30 / 60 FPS. Tốc độ khung hình thực tế nhìn thấy phụ thuộc vào tốc độ cập nhật hình ảnh, tần số quét màn hình hai bên, hiệu năng mã hóa và giải mã, và điều kiện mạng.

Ứng dụng máy tính điều khiển nhớ theo từng thiết bị chất lượng hình ảnh, tốc độ khung hình mục tiêu và ưu tiên hình ảnh mà máy được điều khiển đã xác nhận. Ví dụ, sau khi chọn 120 FPS cho một thiết bị, kết nối lại hoặc khởi động lại máy điều khiển đều sẽ yêu cầu lại 120 FPS. Nếu máy được điều khiển chỉ hỗ trợ 30 / 60 FPS, lần kết nối đó yêu cầu tối đa 60 FPS.

Trong **Trạng thái mạng**, “FPS hiển thị” cho biết mỗi giây cửa sổ hiển thị bao nhiêu khung hình mới. Di chuột lên nhãn hoặc giá trị của mục này để xem tốc độ khung hình mục tiêu được máy được điều khiển xác nhận và tốc độ máy điều khiển nhận khung hình đã giải mã. Khi màn hình đứng yên, số đo có thể giảm xuống từ 0 đến vài khung hình mỗi giây. Khi thử tần số quét cao, hãy để hình ảnh bên máy được điều khiển thay đổi liên tục. Ví dụ mục tiêu là 120, giải mã gần 120 nhưng hiển thị khoảng 60, trước tiên hãy kiểm tra tần số quét và hiệu năng hiển thị của màn hình máy điều khiển.

<<<<<<< db5712e7
Điều chỉnh tốc độ cuộn ngang và dọc trong **Cài đặt hình ảnh → Độ nhạy con lăn**. Máy điều khiển ghi nhớ giá trị này cho từng máy được điều khiển và tự khôi phục ở lần kết nối sau. Khi điều khiển nhóm trong DeskHub, mỗi thiết bị dùng độ nhạy con lăn riêng của nó.

Khi điều khiển macOS từ Windows hoặc Linux, bạn có thể bật **Hoán đổi Ctrl và Command** trong **Cài đặt hình ảnh** (hoặc **Cài đặt → Bàn phím** ở cửa sổ chính) để `Ctrl` trên máy này thành `Command` trên máy từ xa, và phím `Win` của Windows hoặc `Super` của Linux thành `Control` trên máy từ xa. Khi điều khiển Windows hoặc Linux từ macOS, cùng tùy chọn này biến `Command` trên máy này thành `Ctrl` trên máy từ xa, và `Control` trên máy này thành `Win` hoặc `Super` trên máy từ xa.
=======
Windows、macOS、Linux（X11 和 Wayland）及鸿蒙 PC 之间远控时，可用鼠标的后退、前进侧键操作远端应用。两端都需要支持侧键，具体行为由远端应用决定。桌面墙群控时，只有支持侧键的被控设备会收到这些按键。

在控制栏打开 **画面设置**，通过 **滚轮灵敏度** 调整水平和垂直滚动速度。如果上下滚动方向与习惯相反，开启下方的 **翻转滚轮方向**。开关默认关闭，切换后立即生效，水平滚动保持不变。控制端会按被控设备记住这两项设置，重连和桌面墙群控时各自生效。

Windows 控制端默认开启控制栏中的 **画面设置 → 转发系统快捷键（全局键盘钩子）**。关闭后，普通按键仍通过会话窗口发送，`Alt+Tab`、`Win+D` 等系统快捷键由本机处理。此选项适用于所有会话，重启后仍然有效。

macOS 与 Windows 或 Linux 互控时，控制栏 **画面设置 → 互换 Ctrl 与 Command** 默认开启。从 Windows 或 Linux 控制 macOS 时，`Ctrl` 对应 `Command`，`Win` 或 `Super` 对应 `Control`。反向控制时，`Command` 对应 `Ctrl`，`Control` 对应 `Win` 或 `Super`。切换后，所有适用的会话会同步更新，重启后保留选择。
>>>>>>> upstream-v1.7.11-2-20261215

Khi máy được điều khiển dùng Windows, macOS hoặc Linux X11, bạn còn có thể chọn độ phân giải màn hình nền được màn hình hiện tại hỗ trợ trong **Cài đặt hình ảnh → Độ phân giải**. Điều chỉnh không cần kết nối lại; khi máy điều khiển cuối cùng ngắt kết nối, chế độ hiển thị trước lần điều chỉnh đầu tiên trong thời gian kết nối được khôi phục. Linux cần ghi hình X11 và máy chủ hiển thị hỗ trợ RandR; Wayland, XWayland và cấu hình hiển thị dùng thu phóng hoặc di chuyển khung nhìn tùy chỉnh hiện chưa được hỗ trợ. Độ phân giải khả dụng do màn hình hoặc máy chủ hiển thị ảo cung cấp; màn hình ảo chỉ có một chế độ sẽ không được tạo thêm chế độ.

Bật **Cài đặt hình ảnh → Khớp với màn hình của tôi** để màn hình máy từ xa tự theo cửa sổ phiên, thay vì tự chọn độ phân giải. CrossDesk chọn chế độ được hỗ trợ gần với hình dạng và kích thước cửa sổ nhất, rồi chọn lại sau khi bạn đổi cỡ cửa sổ hoặc chuyển màn hình. Màn hình trở về chế độ trước đó khi bạn tắt công tắc, đóng cửa sổ phiên hoặc ngắt kết nối; nếu CrossDesk trên máy từ xa thoát đột ngột, nó khôi phục chế độ đó ở lần chạy kế tiếp. Công tắc mặc định tắt và được nhớ riêng cho từng thiết bị. Với máy Mac không cắm màn hình, dùng màn hình ảo do CrossDesk tạo, màn hình nền lấy đúng kích thước cửa sổ của bạn, sắc nét cả trên màn hình Retina và HiDPI, tối đa 3840 × 2160 pixel. Nếu máy Mac đó không dựng được kích thước này, CrossDesk dùng chế độ được hỗ trợ gần nhất.

<p align="center">
  <img src="images/desktop-stream-video-settings-zh.png" width="800" alt="Menu cài đặt hình ảnh của phiên từ xa hiện tại: độ phân giải, chất lượng hình ảnh, tốc độ khung hình ghi hình và tùy chọn hình ảnh; nền là ảnh minh họa trang công khai" />
</p>

Ứng dụng máy tính và di động native ghi nhớ độ phân giải đã được xác nhận thành công theo thiết bị từ xa và màn hình. Khi kết nối lại, nếu màn hình đó vẫn hỗ trợ chế độ đã lưu, ứng dụng yêu cầu áp dụng lại; hành vi khôi phục chế độ hiển thị ban đầu của máy được điều khiển khi máy điều khiển cuối cùng ngắt kết nối không thay đổi.

#### Bitrate tham khảo khi stream màn hình máy tính

Mỗi ô ghi **ngân sách khuyến nghị / mức trần bitrate mục tiêu của video**, đơn vị Mbps, đã làm tròn. Ngân sách khuyến nghị áp dụng cho màn hình SDR có chuyển động liên tục. Với chữ tĩnh, mạng yếu hoặc bộ giải mã chậm, bitrate thực tế có thể thấp hơn. Cột 15 FPS là mức xem trước của DeskHub; máy được điều khiển bản mới hỗ trợ cả ba ưu tiên hình ảnh ở mức này.

| Độ phân giải | 15 FPS | 30 FPS | 60 FPS | 120 FPS | 144 FPS |
|---|---:|---:|---:|---:|---:|
| 320 × 180 | 0.09 / 0.12 | 0.17 / 0.25 | 0.35 / 0.5 | 0.49 / 0.71 | 0.54 / 0.77 |
| 480 × 270 | 0.2 / 0.28 | 0.4 / 0.56 | 0.8 / 1.1 | 1.1 / 1.6 | 1.2 / 1.7 |
| 640 × 360 | 0.4 / 0.5 | 0.8 / 1 | 1.6 / 2 | 2.3 / 2.8 | 2.5 / 3.1 |
| 960 × 540 | 0.9 / 1.2 | 1.8 / 2.5 | 3.6 / 5 | 5.1 / 7.1 | 5.6 / 7.7 |
| 1280 × 720 | 2 / 2.5 | 4 / 5 | 8 / 10 | 11.3 / 14.1 | 12.4 / 15.5 |
| 1920 × 1080 | 4.2 / 5 | 8.5 / 10 | 17 / 20 | 24 / 28.3 | 26.3 / 31 |
| 2560 × 1440 | 8.5 / 10 | 17 / 20 | 34 / 40 | 48.1 / 56.6 | 52.7 / 62 |
| 3840 × 2160 | 12.5 / 16 | 25 / 32 | 50 / 64 | 70.7 / 90.5 | 77.5 / 99.1 |

<<<<<<< db5712e7
**Ưu tiên chất lượng** cố giữ độ phân giải mà chất lượng đã chọn và khung nhìn cho phép, rồi điều chỉnh tốc độ khung hình theo ngân sách của luồng video, thấp nhất là 5 FPS. **Ưu tiên độ mượt** giữ tốc độ khung hình mục tiêu; với màn hình thông thường, đạt 60% ngân sách khuyến nghị trong bảng là đủ để thử độ phân giải tương ứng. **Cân bằng** khôi phục độ phân giải ở 30 FPS trước (hoặc ở giá trị đã đặt nếu thấp hơn 30 FPS), rồi dùng băng thông dư để tăng tốc độ khung hình. Với màn hình thông thường, chế độ cân bằng thử độ phân giải khi đạt 48% ngân sách khuyến nghị ở tốc độ khung hình đó; HEVC chất lượng cao trên kết nối native dùng một ngân sách riêng cho chữ. Việc tăng mức thực tế còn phụ thuộc vào hàng đợi bộ mã hóa, kích thước khung hình chính (keyframe) và phản hồi từ đường truyền. Phiên trên trình duyệt còn chịu giới hạn bộ giải mã đã thương lượng và mức trần tốc độ khung hình theo mạng. Mức trần trong bảng tính theo độ phân giải và tốc độ khung hình đã chọn; DeskHub còn bị giới hạn bởi tổng băng thông của nhiều phiên. Âm thanh, RTP và lưu lượng sửa lỗi làm giảm ngân sách còn lại cho video.
=======
**画质优先**尽量保留所选画质和视口允许的分辨率，随单路视频预算调整帧率，最低目标为 5 FPS。原生连接中，如果只有时钟、光标等小范围画面在变化，网络稳定且码率有余量，发送端会根据近期实际编码大小尝试提高帧率，最多按这种方式提高到 30 FPS，且不会超过设置值。

**帧率优先**保留目标帧率，普通桌面达到表中推荐预算的 60% 即可尝试对应分辨率。**平衡**先在 30 FPS 下恢复像素，再用富余带宽提高帧率（设置低于 30 FPS 时使用设置值）。普通桌面的平衡模式按该帧率推荐预算的 48% 尝试分辨率，原生连接的高画质 HEVC 使用专门的文字预算。实际升档还取决于编码队列、关键帧大小和传输反馈。浏览器接收端还有协商出的解码限制和网络帧率上限。表中上限按所选分辨率和帧率计算，桌面墙还受多会话总带宽约束。音频、RTP 和修复流量会减少可用的视频预算。
>>>>>>> upstream-v1.7.11-2-20261215

Để so sánh, preset chia sẻ màn hình của LiveKit dùng 1,5 Mbps cho 720p15, 2 Mbps cho 720p30 và 5 Mbps cho 1080p30. CrossDesk tính riêng ngân sách khuyến nghị cho chuyển động liên tục và ngưỡng để thử tăng độ phân giải; cả hai đều thay đổi theo tốc độ khung hình. [Preset chia sẻ màn hình của LiveKit](https://github.com/livekit/client-sdk-js/blob/main/src/room/track/options.ts#L514-L524)

Giá trị khuyến nghị ở 60 FPS cho 720p, 1080p, 1440p và 4K dựa theo thông số stream H.264 của YouTube. Mức trần cho chuyển động mạnh dựa theo mặc định stream tương tác của Moonlight, với 4K60 là 64 Mbps, nên mức trần của một luồng video 144 FPS vào khoảng 99 Mbps. Khi DeskHub bật sửa lỗi mất gói hoặc hiển thị nhiều luồng video cùng lúc, bitrate video thực tế được cấp sẽ thấp hơn. Các độ phân giải khác được nội suy theo số điểm ảnh; từ 60 FPS trở xuống tính theo tỷ lệ tốc độ khung hình, trên 60 FPS tăng theo căn bậc hai của tỷ lệ đó. Các mức độ phân giải thấp và mức trần 4K là giá trị kỹ thuật do CrossDesk chọn. [Khuyến nghị bộ mã hóa của YouTube](https://support.google.com/youtube/answer/2853702?hl=en) · [Cách Moonlight tính bitrate mặc định](https://github.com/moonlight-stream/moonlight-qt/blob/master/app/settings/streamingpreferences.cpp#L347-L397)

<a id="settings"></a>

## Cài đặt và cập nhật ứng dụng

<<<<<<< db5712e7
Nhấn **☰ → Cài đặt** ở góc trên bên phải cửa sổ chính, chuyển **Chung / DeskHub** ở phía trên, sau khi sửa nhấn **Lưu**. Chuyển thẻ vẫn giữ thay đổi chưa lưu; nhấn “Hủy” để bỏ thay đổi. “Chung” sắp xếp tùy chọn theo các mục giao diện, video, kết nối mạng; bạn có thể cuộn xuống để xem cài đặt còn lại. Nên điều chỉnh tùy chọn mã hóa và kết nối trước khi thiết lập kết nối; một số tùy chọn không thể sửa khi phiên đang chạy. Chất lượng hình ảnh, tốc độ khung hình và tùy chọn hình ảnh của phiên thông thường được điều chỉnh trên thanh công cụ phiên từ xa.
=======
桌面端在 **设置 → 常规 → 主题模式** 中可选择 **跟随系统**（默认）、**亮色** 或 **暗色**。保存后，已打开的 CrossDesk 窗口会同步切换，重启后仍保留选择。

点击主窗口右上角 **☰ → 设置**，顶部切换 **常规 / 桌面墙**，修改后点击 **保存**。切换选项卡会保留未保存的修改，点击“取消”放弃修改。“常规”按界面、视频、网络连接等类别组织选项，可向下滚动查看其余设置。编码与连接选项建议在建立连接前调整；会话进行中部分选项不可修改。普通会话的画质、帧率和画面偏好在远程会话工具栏中调整。
>>>>>>> upstream-v1.7.11-2-20261215

<p align="center">
  <img src="images/desktop-settings-zh.png" width="720" alt="Cài đặt chung mới: thẻ Chung và DeskHub, ngôn ngữ, mã hóa video và cài đặt kết nối mạng" />
</p>

| Cài đặt | Giải thích |
| --- | --- |
<<<<<<< db5712e7
| Ngôn ngữ | Bản cài đặt mới mặc định dùng tiếng Anh. Bạn có thể chọn thủ công một trong 13 ngôn ngữ: tiếng Trung giản thể, tiếng Anh, tiếng Nga, tiếng Trung phồn thể, tiếng Nhật, tiếng Hàn, tiếng Đức, tiếng Pháp, tiếng Tây Ban Nha, tiếng Bồ Đào Nha Brazil, tiếng Thổ Nhĩ Kỳ, tiếng Hebrew và Tiếng Việt, hoặc chọn “Theo hệ thống”. Ở chế độ “Theo hệ thống”, nếu không có ngôn ngữ hệ thống phù hợp, ứng dụng dùng tiếng Việt; lựa chọn trong cấu hình hiện có được giữ nguyên. Xem [tài liệu bản địa hóa](../localization/README.md) |
| Codec video | Chọn H.264, H.265 hoặc AV1. Mặc định là H.265, tự chuyển về H.264 khi một trong hai bên không hỗ trợ. Chọn H.264 nếu chỉ muốn dùng H.264. Khi nâng cấp, tùy chọn gộp H.264 / H.265 cũ được chuyển thành H.265, còn AV1 được giữ nguyên. Windows và Linux x86-64 bật CUDA có thể mã hóa và giải mã AV1 bằng phần cứng trên GPU tương thích. macOS mã hóa AV1 bằng SVT-AV1, các máy hỗ trợ có thể giải mã bằng phần cứng. Khi máy tính không có mã hóa hoặc giải mã AV1 phần cứng, ứng dụng dùng SVT-AV1 để mã hóa hoặc dav1d để giải mã |
| Mã hóa tải thấp | Mặc định bật; từ lần kết nối máy tính tiếp theo, ưu tiên dùng thiết lập tải thấp mà bộ mã hóa hỗ trợ |
| Tạm dừng video khi thu nhỏ | Mặc định bật; thu nhỏ cửa sổ điều khiển thông thường giúp giảm tải giải mã video trên máy này. Âm thanh từ xa đang bật vẫn phát khi cửa sổ mất tiêu điểm hoặc bị thu nhỏ; muốn tắt tiếng, nhấn nút loa trên thanh công cụ của phiên |
| Hoán đổi Ctrl và Command khi điều khiển Windows và Linux | Có trên macOS, mặc định tắt. Khi điều khiển Windows hoặc Linux, `Command` gửi `Ctrl` và `Control` gửi `Win` hoặc `Super`. Bạn cũng có thể đổi tùy chọn này trong menu Cài đặt hình ảnh trên thanh công cụ phiên. |
| Hoán đổi Ctrl và Command khi điều khiển macOS | Có trên Windows và Linux, mặc định tắt. Khi điều khiển macOS, `Ctrl` gửi `Command` và `Win` hoặc `Super` gửi `Control`. Bạn cũng có thể đổi tùy chọn này trong menu Cài đặt hình ảnh trên thanh công cụ phiên. |
| Chế độ kết nối | Chỉ kết nối ID, Chỉ kết nối IP trực tiếp, hoặc ID và IP trực tiếp. Bản cài đặt mới mặc định dùng ID và IP trực tiếp. |
| Buộc kết nối qua relay | Khi tắt, tự chọn phương thức kết nối, cho phép P2P và chuyển sang TURN relay khi cần; khi bật, chỉ kết nối qua relay |
| Lưu ảnh xem trước màn hình từ xa | Mặc định bật, lưu ảnh xem trước màn hình từ xa; khi tắt, vùng hình thu nhỏ hiển thị nền tảng máy được điều khiển và xóa ảnh xem trước hiện có, giữ lịch sử kết nối và mật khẩu |
| Chỉ phát âm thanh trên máy điều khiển | Mặc định tắt. Bật và lưu trên máy được điều khiển. Có hiệu lực khi máy điều khiển đầu tiên bắt đầu nghe, và khôi phục khi máy cuối cùng dừng nghe hoặc ngắt kết nối. Windows tắt tiếng các thiết bị phát đang hoạt động (trừ VB-CABLE tiêu chuẩn), kể cả thiết bị cắm vào trong lúc đang nghe. Linux tắt tiếng đầu ra mặc định; ứng dụng dùng đầu ra khác vẫn có thể phát trên máy được điều khiển. macOS cần phiên bản 14.2 trở lên và quyền ghi âm thanh hệ thống. |
| Bật chế độ riêng tư khi có kết nối đến | Mặc định tắt. Khi bật, chế độ riêng tư tự bật khi máy này được kết nối từ xa. Trong phiên cũng có thể chuyển qua thanh công cụ của máy điều khiển |
| Chế độ màn hình riêng tư | Windows x64 và macOS mặc định dùng **Màn hình thông báo riêng tư** và có thêm **Màn hình đen**. Trên máy Windows x86 được điều khiển, chỉ chọn được **Tắt màn hình vật lý**; hai chế độ còn lại bị làm mờ. Chọn **Tắt màn hình vật lý** rồi lưu để dùng chế độ này ở lần bật chế độ riêng tư tiếp theo. Windows dùng driver màn hình ảo của CrossDesk, macOS 14 trở lên dùng màn hình ảo. Tắt chế độ riêng tư hoặc ngắt kết nối sẽ khôi phục các màn hình. Linux X11 luôn dùng **Màn hình đen** và không có ô chọn chế độ. Phiên Wayland hiện chưa hỗ trợ chế độ riêng tư. |
| Cho phép mở khóa chế độ riêng tư khi đang được điều khiển | Cho phép người ngồi tại máy thoát chế độ riêng tư bằng phím tắt trên bàn phím của máy. Áp dụng cho mọi chế độ màn hình riêng tư. |
| Khóa màn hình khi ngắt kết nối | Mặc định tắt. Khi bật, máy này yêu cầu khóa màn hình sau khi mọi máy điều khiển đã ngắt kết nối. Khi tắt, máy điều khiển trên máy tính, Android, iOS và HarmonyOS có thể chọn **Khóa màn hình và ngắt kết nối** trong hộp thoại xác nhận ngắt kết nối, chỉ áp dụng cho lần đó. Thao tác này cần máy được điều khiển hỗ trợ khóa màn hình và không có máy điều khiển nào khác đang kết nối. |
| Proxy mạng | Trong nhóm Kết nối mạng, chọn proxy hệ thống hoặc nhập thủ công địa chỉ proxy HTTP hay SOCKS5. Nhập thông tin đăng nhập riêng nếu cần. “Kiểm tra proxy” thử bản nháp với dịch vụ tín hiệu ID. “Lưu” áp dụng proxy cho các phiên ID đến và đi trên máy này. Chọn “Không dùng proxy” để quay lại chính sách kết nối trước đó. |
| Cấu hình máy chủ self-host | Nhấn “Chỉnh sửa” để nhập địa chỉ máy chủ và cổng dịch vụ signaling, bật bằng công tắc bên phải |
| Tự khởi động cùng hệ thống | Bản Release đã cài đặt trên Windows: cung cấp điều khiển từ xa trước đăng nhập bằng ID, mật khẩu hiện có; sau khi người dùng đăng nhập, GUI tự khởi động và kết nối dịch vụ nền để khôi phục đầy đủ tính năng. Bản Windows di động không cần cài đặt và Debug không hỗ trợ công tắc này. Khi bật, CrossDesk tự khởi động vào khay hệ thống lúc đăng nhập màn hình, bạn có thể mở cửa sổ chính từ khay. |
| Bật daemon | Ở chế độ máy tính Windows / macOS / Linux, lưu sẽ bật hoặc tắt ngay tự khởi động lại sau khi thoát bất thường, không cần khởi động lại chương trình; thoát bình thường hoặc đăng xuất sẽ không khởi chạy lại, chế độ console headless không bật tiến trình giám sát tích hợp |
| Đường dẫn lưu tệp | Chọn thư mục nhận tệp |
=======
| 语言 | 默认跟随系统，也可手动选择简体中文、繁体中文、英语、俄语、日语、韩语、德语、法语、西班牙语、巴西葡萄牙语、土耳其语或希伯来语，见 [本地化说明](../localization/README.md) |
| 视频编码格式 | 可选 H.264、H.265 或 AV1。默认选择 H.265，两端支持时使用 H.265，否则回退到 H.264。选择 H.264 可固定使用该格式。升级后，原 H.264/H.265 选项变为 H.265，原 AV1 选项保持不变。Windows 和启用 CUDA 的 Linux x86-64 可在兼容硬件上使用 AV1 硬编和硬解。macOS 使用 SVT-AV1 编码，支持的机型可硬解。桌面端缺少 AV1 硬编或硬解时，分别使用 SVT-AV1 或 dav1d |
| 低负载编码 | 默认开启，从下一次桌面连接起优先使用编码器支持的低负载设置 |
| 最小化时暂停视频 | 默认开启，最小化普通控制窗口可减少本机视频解码开销。已开启的远端声音在窗口失焦或最小化时仍会播放，需要静音时点击会话工具栏的扬声器 |
| 连接模式 | 可选仅 ID 连接、仅 IP 直连、ID/IP 双模式。新安装默认使用 ID/IP 双模式。 |
| 强制中继连接 | 关闭时自动选择连接方式，允许 P2P 和 TURN 中继回退；开启时仅通过中继连接 |
| 保存远程画面预览 | 默认开启，保存远程画面预览；关闭后缩略图区域显示被控端平台，并清除已有预览，保留连接记录和密码 |
| 仅在控制端播放音频 | 在被控端开启并保存，默认关闭。第一个控制端收听时生效，最后一个停止收听或断开时恢复。Windows 会静音活动的播放设备（标准 VB-CABLE 除外），包括收听期间接入的设备。切换默认输出时仍保持静音。在 Windows 中手动取消静音后，CrossDesk 会重新静音。若要同时在本机播放，请关闭此选项并保存。Linux 静音默认输出，使用其他输出的应用仍可能在本机播放。macOS 需 14.2 或更高版本，并允许录制系统音频。 |
| 采集所有音频输出设备 | 仅在支持的 Windows 被控端显示，默认关闭。关闭时只回传系统默认播放设备的声音。开启后也会采集其他输出，包括虚拟声卡。此选项不改变本机静音范围。 |
| 被连接时开启隐私屏 | 默认关闭。开启后，本机被远程连接时会自动启用隐私屏。会话中也可从控制端工具栏切换 |
| 隐私屏模式 | Windows x64 和 macOS 默认显示「隐私提示画面」，也可以选择「纯黑画面」。Windows x86 被控端仅可选择「关闭实体显示器」，其他两项显示为灰色。选择「关闭实体显示器」并保存后，下次开启隐私屏时，Windows 使用 CrossDesk 虚拟显示驱动，macOS 14 及以上使用虚拟显示器。退出隐私屏或断开连接会恢复显示。Linux X11 固定使用「纯黑画面」，设置中没有模式选项。Wayland 暂不支持隐私屏。 |
| 允许被控时解锁隐私屏 | 开启后，本机用户可以用快捷键退出隐私屏。此设置适用于所有隐私屏模式。 |
| 连接断开后锁屏 | 默认关闭。开启后，所有控制端断开后会请求锁定本机。关闭时，桌面、Android、iOS 和鸿蒙控制端可在断开确认框选择「锁屏并断开」，仅对本次生效。此操作需要被控端支持锁屏，且没有其他控制端在线。 |
| 网络代理 | 在网络连接设置中选择「使用系统固定代理」或「手动设置」。手动填写 HTTP 或 SOCKS5 地址，可单独填写账号和密码。「检测代理」使用当前填写的设置连接 ID 信令服务。「保存」后对本机发起和接受的 ID 会话生效。选择「不使用代理」并保存会清除已保存的手动代理设置。 |
| 信令服务器 | 点击“管理”添加服务器，选择目标后保存 |
| 保持唤醒 | 在「常规 → 启动与后台」中选择「未开启」（默认）、「仅接通电源时」或「始终」。开启后，即使无人连接，CrossDesk 也会请求阻止电脑因空闲进入睡眠，屏幕仍可自动关闭。退出 CrossDesk 后请求随之释放。此功能无法唤醒已经睡眠的电脑。 |
| 开机自启 | Windows 安装版 Release：使用现有 ID、密码在登录前提供远控；用户登录后 GUI 自动启动并接入后台服务，恢复完整功能。Windows 便携版和 Debug 不支持此开关。开启后，登录桌面时 CrossDesk 自动启动到系统托盘，可从托盘打开主窗口。 |
| 启用守护进程 | Windows / macOS / Linux 桌面模式保存后立即启用或停用异常退出后的自动重启，无需重启程序；正常退出或注销不会重新拉起，无头控制台模式不启用内置守护 |
| 文件保存路径 | 选择接收文件的目录 |
>>>>>>> upstream-v1.7.11-2-20261215

Khi đang có bất kỳ phiên CrossDesk nào, các mục định dạng mã hóa video, buộc kết nối qua relay, cấu hình máy chủ self-host, proxy mạng, đường dẫn lưu tệp, “Tự khởi động cùng hệ thống” và “Bật daemon” bị làm mờ và khóa, kèm một dòng giải thích ở đầu trang cài đặt. Muốn thay đổi, hãy kết thúc mọi phiên. Nếu chỉ truy cập máy này qua CrossDesk, hãy kết nối bằng một công cụ điều khiển từ xa khác: khi không có phiên CrossDesk, các công tắc hoạt động bình thường.

Khi bật proxy mạng, máy tính kết nối tới cả máy chủ tín hiệu lẫn relay TURN/TCP hoặc TURN/TLS qua proxy đó, nên proxy phải cho phép truy cập cả hai đích. Kiểm tra thành công nghĩa là kết nối tới máy chủ tín hiệu ID hoạt động; kết nối relay được xác minh khi phiên bắt đầu. HTTP 403 nghĩa là proxy từ chối đích đang hiển thị. HTTP 407 nghĩa là proxy yêu cầu xác thực. Cổng tín hiệu công cộng mặc định là TCP 9099; kết nối self-host dùng cổng đã cấu hình.

<<<<<<< db5712e7
Proxy HTTP đã lưu từ bản cũ vẫn chỉ dùng cho tín hiệu sau khi nâng cấp. Muốn video, âm thanh, thao tác nhập và tệp cũng đi qua proxy, hãy chọn **Thiết lập thủ công** rồi lưu. Chế độ proxy hệ thống đọc một địa chỉ proxy cố định; mạng yêu cầu PAC/WPAD hoặc ngoại lệ theo từng đích cần một địa chỉ nhập thủ công dùng được cho cả hai dịch vụ. Máy Windows được điều khiển chạy trước khi đăng nhập cần truy cập được địa chỉ proxy đã lưu. Tên người dùng và mật khẩu của HTTP Basic và SOCKS5 được gửi qua kết nối TCP từ ứng dụng tới proxy, vì vậy chỉ dùng các chế độ này trên mạng tin cậy.
=======
<details>
<summary>Windows v1.7.10 代理检测显示「ID 服务可达」，保存后仍显示「未连接服务器」</summary>

「检测代理」只建立短连接来确认信令服务可达。保存设置后，客户端还要用设备 ID 登录。使用自托管服务器和「使用系统固定代理」或「手动设置」时，v1.7.10 可能在登录前解析信令服务器地址失败。

1. 点击「重新连接」。若仍然离线，请[导出诊断日志](#feedback)，查看从保存设置到手动重连期间的 `host/minirtc.log`。没有独立后台主机时，查看 ZIP 根目录下的 `minirtc.log`。
2. 若重连时只看到 `Websocket transport is unavailable`，请向前查找保存设置时的 `Invalid signaling server address`。如果出现这条地址错误，请先核对自托管服务器的主机名和端口。若两者都正确，可能遇到了 v1.7.10 的已知问题。请在 **☰ → 关于 → 检查更新** 中查看是否有包含此修复的版本。
3. **选择「不使用代理」并保存会清除手动代理地址、用户名和已保存的代理密码。** 仅在网络允许直连且能重新填写这些信息时，才可临时关闭代理，保存后重新连接作对比。测试结束后恢复原设置。

</details>

在 Android、iOS / iPadOS 和鸿蒙手机或平板上，打开 **设置 → 服务器 → 网络代理**。原有 HTTP 地址默认仅用于信令。要通过代理远控，请打开「远控数据也使用代理」，填写免认证的 HTTP 或 SOCKS5 代理地址并点「完成」。清空地址可恢复直连。
>>>>>>> upstream-v1.7.11-2-20261215

Trên điện thoại và máy tính bảng Android, iOS / iPadOS và HarmonyOS, mở **Cài đặt → Máy chủ → Proxy mạng**. Địa chỉ HTTP đã có ban đầu chỉ áp dụng cho tín hiệu. Muốn phiên điều khiển từ xa đi qua proxy, bật **Dùng proxy cho phiên điều khiển từ xa**, nhập một proxy HTTP hoặc SOCKS5 cho phép truy cập không cần xác thực, rồi chạm **Hoàn tất**. Xóa địa chỉ để quay lại kết nối trực tiếp.

Chế độ kết nối trong nhóm kết nối mạng độc lập với cài đặt relay dùng cho kết nối ID:

<p align="center">
  <img src="images/desktop-settings-network-zh.png" width="720" alt="Cài đặt kết nối mạng" />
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

Cả hai giá trị đều có đơn vị bps, lần lượt điều khiển ước tính khởi đầu của cơ chế kiểm soát tắc nghẽn ở bên gửi nội dung đa phương tiện native trên máy này cho đường P2P / IP trực tiếp và TURN relay. Giá trị mặc định trên máy tính là 2.5 Mbps và 1.5 Mbps, phạm vi cho phép là 300000–20000000; giá trị thiếu hoặc không hợp lệ dùng mặc định tương ứng và được ghi bổ sung vào tệp cấu hình khi khởi động. Nếu một giá trị đã nhập không hợp lệ, cuối cửa sổ chính hiện một thông báo có thể đóng, nêu tùy chọn bị ảnh hưởng và giá trị mặc định của nó; bạn vẫn kết nối tới thiết bị được khi thông báo đang hiển thị. Sau kết nối vẫn điều chỉnh động theo phản hồi mạng, ngân sách băng thông DeskHub tiếp tục có hiệu lực. Khi xem hình ảnh từ xa, nên sửa cấu hình máy được điều khiển đang gửi hình ảnh. Kết nối trình duyệt dùng cơ chế điều khiển băng thông riêng, không chịu ảnh hưởng của hai tùy chọn này.

Phiên IP trực tiếp bắt đầu ở 12 Mbps thay cho giá trị trên khi máy bên kia nằm cùng subnet với một card mạng vật lý của máy này và `direct_start_bitrate_bps` vẫn là mặc định 2500000, nhờ vậy chữ nét trong khoảng nửa giây trên mạng LAN. Địa chỉ trên VPN, Tailscale hay card mạng ảo khác không bao giờ được tính là cùng subnet, và giá trị bạn tự đặt luôn được giữ nguyên. Kết nối ID vẫn dùng giá trị đã cấu hình kể cả khi hai máy cùng mạng LAN.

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

<<<<<<< db5712e7
Ứng dụng kiểm tra phiên bản sau khi khởi động, hiển thị thông báo khi có phiên bản mới. Bạn cũng có thể mở **☰ → Giới thiệu → Kiểm tra cập nhật** để kiểm tra thủ công, nhấn **Nhật ký cập nhật** để xem ghi chú. Chọn cài bản cập nhật hoặc tải xuống theo hướng dẫn giao diện; lưu công việc và chờ truyền tệp hoàn tất trước khi cài. Xem các bước cụ thể và xử lý lỗi trong [hướng dẫn cập nhật](UPDATER.md).
=======
客户端启动后会检查版本，有新版本时显示提示。也可打开 **☰ → 关于 → 检查更新** 手动检查，点击 **更新日志** 查看说明。手动安装前请保存工作并等待文件传输完成。

支持应用内更新的桌面安装版默认开启 **自动下载更新**，可在 **☰ → 设置 → 常规 → 启动与后台** 关闭并保存。点击主窗口右下角的下载进度可查看更新详情。安装包通过校验后，选择右下角的 **安装新版本** 即可打开安装确认窗口。macOS 需手动确认并按系统提示授权。

Windows 和 Linux 还可开启 **空闲时自动安装更新**，此选项默认关闭。开启后，CrossDesk 连续空闲 5 分钟才会尝试安装，仍需系统授权。具体行为和失败处理见 [更新指南](UPDATER.md)。
>>>>>>> upstream-v1.7.11-2-20261215

<p align="center">
  <img src="images/desktop-about-zh.png" width="720" alt="Cửa sổ giới thiệu và nút kiểm tra cập nhật, development là phiên bản minh họa, chưa thực hiện kiểm tra phiên bản trực tuyến" />
</p>

<a id="feedback"></a>

### Phản hồi và nhật ký chẩn đoán

Mở **☰ → Phản hồi và góp ý → Xuất nhật ký chẩn đoán** trong cửa sổ chính, rồi tìm tệp ZIP theo đường dẫn hiển thị trên giao diện. Với sự cố ghi hình trên Windows, bắt đầu từ `crossdesk-wgc.log`. Nhật ký của dịch vụ và tiến trình hỗ trợ phiên nằm trong `service/` và `session_helper/`. Nhật ký của máy chủ nền có thư mục nhật ký riêng nằm trong `host/`. Nếu máy chủ nền ngắt kết nối trong phiên giao diện hiện tại, công cụ xuất sẽ kiểm tra các thư mục mà nó báo cáo lần cuối và ghi chú điều này trong manifest. Nếu tiến trình hỗ trợ phiên của bản portable dùng hồ sơ tài khoản của nó, xem trong `profile/session_helper/`.

Gói nén gồm nhật ký hiện tại và tối đa ba tệp đã xoay vòng cho mỗi nhật ký. Bản sao lưu mới nhất có đuôi `.1.log`. Tổng dung lượng nội dung nhật ký giới hạn ở 24 MiB. Khi vượt giới hạn, gói giữ phần cuối của từng tệp, dành nhiều chỗ hơn cho nhật ký hiện tại và bản sao lưu mới hơn. `environment.txt` liệt kê phiên bản, commit mã nguồn, khoảng thời gian của từng nhật ký đã xuất, cùng mọi trường hợp bị cắt bớt hoặc đọc lỗi.

Để báo lỗi từ máy ở xa mà không phải gửi nhật ký, mở **☰ → Giới thiệu → Sao chép thông tin chẩn đoán**, hoặc nhấn **Sao chép thông tin chẩn đoán** trên thẻ báo lỗi kết nối. CrossDesk chép vào clipboard một bản tóm tắt ngắn, viết bằng lời thường: phiên bản ứng dụng, hệ điều hành và kiến trúc, màn hình, mã chẩn đoán, lỗi gần nhất, và với từng phiên đang mở: chiều kết nối, kiểu kết nối (trực tiếp, mạng nội bộ hay chuyển tiếp qua TURN), trạng thái kết nối, số gói video và khung hình đã giải mã, kích thước hình, cách ghi màn hình, bộ mã hóa và giải mã, thời gian khứ hồi. ID thiết bị, mật khẩu, token, địa chỉ IP và tên máy được thay bằng `[ID]`, `[hidden]`, `[IP]` và `[host]`, nên có thể dán nguyên bản tóm tắt vào tin nhắn. Bản tóm tắt viết bằng tiếng Việt khi giao diện đang dùng tiếng Việt, các ngôn ngữ khác dùng tiếng Anh. Trên máy chủ Linux headless, gõ `status` trong console để in cùng bản tóm tắt; client terminal in bản của nó bằng `crossdesk-cli status`.

Nhật ký được xuất nguyên văn. Trước khi gửi gói nhật ký cho quản trị viên CrossDesk, hãy kiểm tra nhật ký có chứa thông tin cá nhân hay không, và ghi rõ thời điểm xảy ra sự cố, hệ điều hành và phiên bản hai bên, phương thức kết nối và các bước tái hiện. Bản CrossDesk Postcard không có nút gửi phản hồi trên GitHub, nên ảnh minh họa bên dưới (chụp từ bản upstream) còn nút đó.

<p align="center">
  <img src="images/desktop-feedback-zh.png" width="720" alt="Phản hồi và góp ý: liên kết phản hồi GitHub và nút xuất nhật ký chẩn đoán" />
</p>

<a id="trusted-devices"></a>

## Thiết bị đáng tin cậy và ghép đôi

Nếu máy tính bật “Chỉ cho phép thiết bị đáng tin cậy điều khiển”, hãy sao chép thông tin ghép đôi trên máy điều khiển trước, rồi thêm vào danh sách tin cậy của máy tính và đối chiếu fingerprint. Trên máy tính, mở **Cài đặt → Chung → Bảo vệ quyền riêng tư → Thiết bị đáng tin cậy → Quản lý**; trên iOS, Android, HarmonyOS di động là **Cài đặt → Thông tin ghép đôi máy này**. Sau khi ghép đôi vẫn cần xác minh mật khẩu kết nối.

Trước khi bật giới hạn, xác nhận máy điều khiển định dùng hỗ trợ ghép đôi. CLI terminal và MCP (dùng CLI để tạo phiên) đều không kết nối được tới máy tính đã bật giới hạn này. Xem đầy đủ các bước và thông tin cài lại, di chuyển trong [hướng dẫn thiết bị đáng tin cậy](CONNECTIONS.md#trusted-devices).

<a id="wake-on-lan"></a>

## Đánh thức máy đang ngủ

CrossDesk đánh thức được máy Windows hoặc máy Mac đang ngủ bằng tín hiệu Wake-on-LAN gửi ngay trong mạng của máy đó. Nếu bạn đang ở cùng mạng, máy của bạn tự gửi tín hiệu. Nếu bạn ở nơi khác, CrossDesk nhờ một máy khác của bạn đang trực tuyến trong mạng đó gửi hộ, nên không phải mở cổng trên router.

### Chuẩn bị một lần

1. **Bật Wake-on-LAN** trên máy cần đánh thức theo phần [cài đặt hệ thống](#wake-on-lan-system) bên dưới.
2. **Cho máy đó tin cậy máy của bạn.** Trên máy cần đánh thức, mở **Cài đặt → Chung → Bảo vệ quyền riêng tư → Thiết bị đáng tin cậy → Quản lý** và thêm thông tin ghép đôi của máy bạn đang ngồi. Không cần bật “Chỉ cho phép thiết bị đáng tin cậy điều khiển”.
3. **Kết nối tới nó một lần** bằng ID khi nó đang bật, cả hai máy đều dùng phiên bản có tính năng đánh thức. Khi đó nó gửi địa chỉ card mạng cho máy của bạn. CrossDesk chỉ gửi địa chỉ này cho thiết bị đáng tin cậy, không hiện trong ứng dụng và không ghi vào nhật ký.
4. **Muốn đánh thức từ mạng khác**, chọn một máy làm máy nhờ: một máy cùng mạng và luôn bật. Chọn “Nhớ mật khẩu” khi kết nối tới nó và bảo đảm:
   - máy nhờ tin cậy máy bạn đang ngồi;
   - máy nhờ biết máy cần đánh thức: thêm thông tin ghép đôi của máy cần đánh thức vào danh sách tin cậy của máy nhờ, hoặc làm bước 2 và 3 cho cả máy nhờ.

### Đánh thức

Trong “Kết nối gần đây”, mở **…** trên thẻ của máy đang ngoại tuyến rồi chọn **Đánh thức máy**. Hộp thoại cho biết máy nào đang gửi tín hiệu và chờ tối đa ba phút để máy kia trực tuyến. Đóng hộp thoại để thôi chờ. Nếu máy không thức dậy, hộp thoại nêu điều cần kiểm tra, chẳng hạn máy nhờ nào từ chối và vì sao.

Trong terminal, `crossdesk-cli wake <ID máy>` làm việc tương tự với máy nằm trong mạng bạn đang dùng. Lệnh dùng thông tin ứng dụng CrossDesk đã lưu và không nhờ được máy khác. Xem [hướng dẫn CLI](../apps/cli/README.md).

Cần biết:

- Máy nhờ chỉ gửi tín hiệu đánh thức, chỉ gửi tới máy nó đã biết và có giới hạn số lần. Không ai dùng nó để gửi thứ khác được.
- CrossDesk kết nối ngầm tới máy nhờ để gửi yêu cầu rồi ngắt. Máy nhờ coi đây là một kết nối bình thường: kết nối có trong danh sách kết nối đến, và các tùy chọn như chế độ riêng tư hay khóa màn hình khi ngắt kết nối vẫn áp dụng.
- Thiết bị thêm bằng địa chỉ IP và ô trong DeskHub không có mục **Đánh thức máy**. Hãy tìm máy đó theo ID trong “Kết nối gần đây”.
- Khi máy cần đánh thức hoặc máy nhờ chuyển sang mạng khác, hoặc khi bạn đổi máy chủ trong cài đặt, hãy kết nối tới máy đó thêm một lần để CrossDesk biết nó đang ở đâu. Trước lần kết nối đó, CrossDesk chưa nhờ máy đã chuyển mạng.
- Wake-on-LAN không có phản hồi. CrossDesk chỉ biết máy đã thức khi máy trực tuyến trở lại.

<a id="wake-on-lan-system"></a>

### Cài đặt hệ thống cho Wake-on-LAN

**Máy Mac.** Máy phải đang ngủ chứ không tắt hẳn, và có cắm điện. Dùng dây mạng là chắc chắn nhất.

- Mac để bàn: mở **Cài đặt hệ thống → Năng lượng** và bật **Bật thiết bị khi có truy cập mạng** (Wake for network access).
- MacBook: mở **Cài đặt hệ thống → Pin → Tùy chọn…** và đặt **Bật thiết bị khi có truy cập mạng** thành chỉ khi dùng bộ sạc hoặc luôn luôn. Để mở nắp máy, hoặc dùng màn hình ngoài.

**Windows.**

1. Trong BIOS/UEFI, bật tùy chọn thường có tên **Wake on LAN**, **Wake on PCI-E** hoặc **Power on by PCI-E**. Nếu bo mạch có **ErP** hoặc **Deep Sleep** thì tắt đi, vì chúng ngắt điện card mạng.
2. Trong **Device Manager → Network adapters**, mở thuộc tính của card mạng đang dùng. Ở thẻ **Power Management**, chọn **Allow this device to wake the computer** và **Only allow a magic packet to wake the computer**. Ở thẻ **Advanced**, bật **Wake on Magic Packet** nếu có.
3. Cho máy **ngủ** (Sleep) hoặc **ngủ đông** (Hibernate) thay vì tắt. Windows bật sẵn **Fast Startup**, nên lệnh **Shut down** đưa máy vào trạng thái mà Windows [không hỗ trợ Wake-on-LAN](https://learn.microsoft.com/en-us/troubleshoot/windows-client/setup-upgrade-and-drivers/wake-on-lan-feature). Nếu buộc phải đánh thức sau khi tắt máy, bỏ chọn **Turn on fast startup (recommended)** trong **Control Panel → Power Options → Choose what the power buttons do**. Khi đó card mạng và BIOS phải hỗ trợ bật máy từ trạng thái tắt.

**Wi-Fi.** Nhiều card Wi-Fi không đánh thức được máy, và một số bộ phát không chuyển tín hiệu tới thiết bị đang ngủ. Nên dùng dây mạng cho máy cần đánh thức.

**Linux.** CrossDesk trên Linux cũng gửi và dùng thông tin đánh thức. Bật Wake-on-LAN cho card mạng trong cài đặt mạng hoặc bằng `ethtool`.

<a id="mobile-input"></a>

## Điều khiển cảm ứng trên điện thoại và máy tính bảng

Ứng dụng điều khiển native trên iOS, Android và HarmonyOS đều cho phép đổi cách nhập trong menu nổi của phiên.

<<<<<<< db5712e7
| Muốn làm gì | Thao tác |
| --- | --- |
| Chỉ xem, không gửi thao tác | Nhấn thẻ kết nối gần đây để kết nối. Muốn chỉ xem, chọn **Chỉ xem** trong **Thao tác khác (…)** ở góc trên bên phải thẻ, hoặc bật công tắc **Chỉ xem** trong “Máy tính từ xa” trước khi kết nối. Trong phiên cũng có thể bật / tắt **Chỉ xem** trong menu nổi. Khi bật, CrossDesk nhả các phím và nút đang giữ, đồng thời tạm dừng gửi bàn phím, con trỏ, cảm ứng và điều khiển game. Chụm hai ngón để thu phóng hình ảnh trên máy này, khi đang phóng to có thể kéo bằng hai ngón để xem chi tiết. |
| Di chuyển chuột hoặc nhấp vào vị trí cụ thể | Chọn **Bàn di chuột** để di chuyển con trỏ như trên touchpad. Chọn **Chạm trực tiếp** để nhấp đúng chỗ bạn chạm, kể cả khi thanh chuột đang hiển thị. |
| Nhấp chính xác vào mục tiêu nhỏ | Hiện **Chuột ảo**. Ở chế độ bàn di chuột, trượt một ngón tay trên hình ảnh để đưa mũi tên tới mục tiêu, rồi nhấn nút trái ảo. |
| Ghim con trỏ, di chuyển màn hình | Trong menu nổi, bật **Ghim con trỏ**, hoặc bật **Ghim con trỏ chuột ảo** trong **Cài đặt phiên → Điều khiển chuột**. Nhấn **Chuột ảo** để mở bảng nút. Khi thu gọn hoặc mở rộng bảng, hình ảnh giữ nguyên vị trí và mức thu phóng hiện tại. Ban đầu màn hình nằm ở giữa. Khi xoay sang ngang ở mức 1× hoặc thu về 1× trong lúc đang xoay ngang, màn hình được căn giữa lại. Bảng nút nằm ở vùng dưới bên phải, mũi tên nằm phía trên bên trái, bên ngoài bảng. Kéo hình ảnh bằng một ngón để đưa mục tiêu tới đầu mũi tên cố định, rồi nhấn nút trái, nút phải hoặc vuốt con lăn. Ở mức gốc hay khi phóng to đều có thể nhắm tới bốn góc màn hình. |
| Đặt riêng các nút chuột | Sau khi tắt **Ghim con trỏ chuột ảo**, kéo cạnh trên của bảng nút để đổi vị trí. Mặc định bảng nằm ở góc dưới bên phải. |
| Viết hoặc vẽ trên máy từ xa bằng bút cảm ứng | Thoát chế độ chơi game rồi viết trực tiếp lên hình ảnh từ xa bằng đầu bút. Máy Windows được điều khiển có hỗ trợ nhập bằng bút gốc sẽ nhận lực nhấn và góc nghiêng; các máy khác xử lý như kéo bằng chuột trái. Không cần bật **Cảm ứng gốc**. |
| Dùng hai ngón tay thu phóng nội dung trong ứng dụng từ xa | Bật **Cảm ứng gốc**. Các điểm chạm được chuyển cho ứng dụng từ xa xử lý cử chỉ. Khi không ở chế độ chơi game, tắt nó để quay về cử chỉ chuột. |
| Chọn một điểm trên bản đồ trong chế độ chơi game | Trên máy được điều khiển có hỗ trợ nhập cảm ứng, mở **Chế độ chơi game** rồi chạm vào điểm đến nằm ngoài các nút điều khiển. Bạn có thể chạm trong lúc đang giữ cần điều hướng và vuốt vào vùng trống để xoay hướng. Bật thêm **Cảm ứng gốc** để kéo hoặc chụm bản đồ. |
| Chơi game bằng cần điều hướng và nút thao tác | Mở **Chế độ chơi game**. Cần điều hướng mặc định ứng với WASD. Trong menu nổi, nhấn **Chỉnh sửa phím chơi game** để di chuyển, đổi cỡ hoặc đổi phím cho các điều khiển. Dùng **Bộ bố cục** để lưu nhiều bố cục. Nhấn dấu tích để chơi tiếp. |
=======
开启 **仅观看** 后，如果远端电脑提供光标位置，就能看到鼠标在当前屏幕上的移动。缩放或平移画面时，光标仍指向同一处内容。要点击远端内容，请先关闭 **仅观看**。

| 想做什么 | 操作 |
| --- | --- |
| 更新本机保存的密码 | 在 **最近连接 → 设备卡片「…」** 中选择 **修改连接密码** 或 **修改锁屏密码**，输入新密码并保存。操作不会更改远端电脑的密码。移动端仅支持自动解锁 Windows。域名直连需先成功连接并勾选 **保存密码**，以确认设备身份 |
| 只看画面，避免误操作 | 点按最近连接卡片即可连接。若要仅观看，可在卡片右上角的 **更多操作（…）** 中选择 **仅观看**，也可在连接前开启“远程桌面”里的 **仅观看** 开关。会话中也可在悬浮菜单切换 **仅观看**。开启时会释放已按下的键和按钮，并暂停发送键鼠、触控和游戏输入。双指捏合可缩放本机画面，放大后可用双指拖动查看细节 |
| 移动鼠标或点击指定位置 | 选 **相对鼠标** 可像用触控板一样移动指针。选 **绝对鼠标** 可直接点击目标位置，显示虚拟鼠标时也可这样操作 |
| 精确点击小目标 | 显示 **虚拟鼠标**。在相对鼠标模式下，滑动画面将箭头尖端对准目标，再按虚拟左键 |
| 固定指针，移动桌面 | 在悬浮菜单中点亮 **固定指针**，或在 **会话设置 → 鼠标控制** 中开启 **固定虚拟鼠标指针**。点 **虚拟鼠标** 展开面板。收起或展开时，画面保留当前的位置和缩放倍率。桌面初始居中。以 1× 转入横屏或在横屏缩回 1× 时，桌面会重新居中。按键面板位于右下区域，箭头在面板外部上方靠左的位置。单指拖动画面，把目标移到固定的箭头尖端，再按左键、右键或滑动滚轮。原始倍率和放大后都可以对准桌面四角 |
| 单独摆放鼠标按键 | 关闭 **固定虚拟鼠标指针** 后，拖动按键面板的顶边即可调整位置。面板默认位于右下角 |
| 翻转上下滚动方向 | 在悬浮菜单或 **会话设置 → 鼠标控制** 中开启 **翻转滚轮方向**。外接鼠标、触控板、虚拟滚轮和鼠标模式下的双指滚动会立即反向。水平滚动和原生触控手势保持不变 |
| 用手写笔在远端书写或绘图 | 退出游戏模式，用笔尖直接在远端画面上书写。支持原生笔输入的 Windows 被控端可接收压感和倾斜角，其他被控端按鼠标左键拖动处理。无需开启「原生触控」 |
| 用双指缩放远端应用的内容 | 在悬浮菜单开启 **原生触控**，画面上的触点交给远端应用处理。在普通模式下，关闭 **原生触控** 可恢复鼠标手势 |
| 在游戏模式下点选地图 | 被控端支持触摸输入时，打开 **游戏模式**，轻点控件外的传送点即可选中。按住摇杆时也能点选，滑动空白区域仍可转向。如需拖动地图或双指缩放，同时开启 **原生触控** |
| 用摇杆和动作键玩游戏 | 打开 **游戏模式**。默认摇杆对应 WASD。在悬浮菜单中点 **编辑游戏按键** 可移动控件、调整大小或改键。点 **+** 添加动作键，每套布局的动作键数量没有固定上限。可将控件拖到画面顶部，点 **⇅** 在顶部和底部之间切换编辑栏。用 **布局方案** 保存多套布局，点 **✓** 返回游戏 |
| 在 Android 上用外接鼠标连续转动视角 | 被控端支持相对鼠标输入时，打开 **游戏模式**，将鼠标移入远端画面。按 **Ctrl+Alt+Enter** 切换捕获。也可以用返回手势释放鼠标，再单击画面重新捕获 |
>>>>>>> upstream-v1.7.11-2-20261215

Ở chế độ bàn di chuột và chạm trực tiếp, chạm một ngón để nhấp chuột trái, chạm hai lần liên tiếp để nhấp đúp, vuốt để di chuyển con trỏ. Khi kéo tệp, nhấn giữ trên mục tiêu, chờ nút trái được giữ rồi mới di chuyển, nhấc ngón tay để thả. Chạm hai ngón một lần để nhấp chuột phải, hoặc nhấn nút phải ảo. Ở chế độ bàn di chuột, nhấp phải diễn ra tại vị trí con trỏ hiện tại; ở chế độ chạm trực tiếp, nhấp phải diễn ra tại điểm giữa hai ngón. Vuốt hai ngón cùng hướng để cuộn ngang hoặc dọc nội dung từ xa, chụm để thu phóng hình ảnh trên máy này. Khi phóng to, dùng ba ngón để di chuyển; ở mức gốc cũng có thể dùng ba ngón để kéo phần bị bàn phím che ra.

Mở **Clipboard** trong menu nổi, nhập văn bản hoặc nhấn **Dán từ máy này**, rồi nhấn **Gửi văn bản**. Trong cửa sổ đích, nhấn **Dán vào máy từ xa** để nhập. Khi nhận được văn bản từ máy từ xa, nhấn **Sao chép vào máy này** để ghi vào clipboard của điện thoại. Mỗi lần gửi tối đa 128 KiB văn bản UTF-8.

<<<<<<< db5712e7
Trên điện thoại và máy tính bảng iOS, Android và HarmonyOS, mở **Cài đặt → Cài đặt phiên**, chọn một thiết bị gần đây và bật **Dùng cài đặt riêng cho thiết bị** để thiết bị đó bắt đầu với một bản sao của cài đặt chung. Từ đó, thay đổi về nhập liệu và hình ảnh chỉ áp dụng cho thiết bị này. Tắt công tắc sẽ xóa cài đặt riêng và quay về cài đặt chung. Thay đổi chất lượng hình ảnh, tốc độ khung hình và ưu tiên thích ứng trong phiên được lưu lại sau khi máy được điều khiển xác nhận.
=======
在 Android、iOS／iPadOS 和鸿蒙手机或平板上，打开悬浮菜单的 **文件传输**。

- **发送文件** 可从系统文件选择器多选本机文件，依次发送到电脑。
- **远端文件** 可浏览电脑的主目录和磁盘。点文件夹进入，勾选同一目录中的文件后点 **下载**，每次最多选择 256 个文件。下载完成后，在传输记录中逐项保存。Android 请在断开前保存，iOS／iPadOS 也可从 `Documents/Received` 分享文件。
- 仅观看时不能主动浏览或传输文件。如果电脑不支持远端浏览，可在电脑的 CrossDesk 主窗口点击 **被控中**，选择手机或平板，再点击 **发送文件**。

在 iOS、Android 和鸿蒙手机或平板的 **设置 → 会话设置** 中，可选择一个最近连接的设备并开启 **使用设备专属设置**。它从当前全局默认值开始，之后单独保存该设备的输入和画面设置。关闭此开关会清除专属设置并恢复使用全局默认值。会话中修改的画质、帧率和偏好模式在被控端确认后保存。
>>>>>>> upstream-v1.7.11-2-20261215

**Cài đặt → Vào chế độ hình trong hình khi chuyển ứng dụng** được bật mặc định cho mọi thiết bị từ xa. Tắt nó để ẩn màn hình từ xa khi bạn rời CrossDesk.

**Cảm ứng gốc** chỉ xuất hiện khi máy được điều khiển báo có hỗ trợ. Trên Windows, cần dùng trên desktop người dùng thông thường có hỗ trợ chèn sự kiện cảm ứng. Trên Linux X11, CrossDesk cần quyền ghi `/dev/uinput` và Xorg phải nhận ra màn hình cảm ứng ảo; trên Wayland, desktop portal cần cấp quyền cảm ứng cho phiên chia sẻ hiện tại. HarmonyOS PC cần quyền chèn sự kiện nhập. Khi kết nối tới macOS, hãy dùng **Bàn di chuột** hoặc **Chạm trực tiếp**.

<a id="ios"></a>

## Ứng dụng iOS / iPadOS native

Ứng dụng iPhone và iPad dùng để điều khiển máy tính từ xa, hiện không thể chia sẻ điện thoại hay máy tính bảng làm màn hình được điều khiển.

<<<<<<< db5712e7
1. Cài từ [App Store](https://apps.apple.com/app/id6828859211), yêu cầu hệ thống cụ thể theo trang cửa hàng; bạn cũng có thể dùng Xcode biên dịch và ký theo [hướng dẫn sử dụng và biên dịch iOS](../apps/ios/README.md), mã nguồn hiện nhắm tới iOS 16+.
2. Nhập ID máy từ xa ở trang chủ, nhấn kết nối và nhập mật khẩu; sau khi kết nối thành công có thể kết nối lại từ “Kết nối gần đây”.
3. Khi hình ảnh xuất hiện, dùng chuột ảo để ngắm rồi nhấp, hoặc dùng chế độ **Chạm trực tiếp** để chạm thẳng vào mục tiêu. Xem [điều khiển cảm ứng](#mobile-input).
4. Nhấn biểu tượng nổi để mở menu; có thể chuyển màn hình, hiện bàn phím, điều khiển âm thanh hoặc gửi tệp. Tệp nhận nằm trong `Documents/Received` của ứng dụng, có thể xuất bằng nút chia sẻ cạnh trạng thái truyền.
=======
1. 从 [App Store](https://apps.apple.com/app/id6828859211) 安装，具体系统要求以商店页面为准；也可按 [iOS 使用与构建说明](../apps/ios/README.md) 使用 Xcode 构建并签名，当前源码目标为 iOS 16+。
2. 在首页输入对端 ID，点击连接并填写密码；成功连接后可从“最近连接”中重连。
3. 画面出现后，可用相对鼠标移动指针，再按虚拟左键点击，也可选择绝对鼠标直接点击目标。见 [触控方式](#mobile-input)。
4. 点击悬浮图标展开菜单，可切换显示器、显示键盘、控制声音或打开 **文件传输**。收到的文件位于应用的 `Documents/Received`，可通过传输状态旁的分享按钮导出。

iPad 会话窗口占满屏幕时，视频和触控区域会自动扩展到屏幕边缘，悬浮控件仍留在安全区内。远端桌面与屏幕宽高比不同时，画面会保留黑边。缩小窗口后，画面会为系统栏和窗口控件留出空间。

在 iPad 上用 Apple Pencil 书写时，远程画面会忽略手指触碰，直到抬笔约 0.3 秒后。手掌一直贴着屏幕也不会触发点击。连接支持原生笔输入的 Windows 电脑后，双击笔身默认发送 `Ctrl+Z` 撤销。可在 **设置 → Apple Pencil → 双击笔身** 选择重做、切换画笔/橡皮擦（`E`）或**无操作**。要绑定其他组合键，先在 **管理快捷键** 中新建 Windows 快捷键，再回到 **双击笔身** 选择它。

用外接键盘控制 Windows 或 Linux 时，可在悬浮菜单中开启 **互换 Ctrl 与 Cmd**。开启后，`Command+C` 会发送 `Ctrl+C`，`Control` 对应 `Win` 或 `Super`。此选项默认关闭，不影响屏幕键盘和收藏的快捷键。
>>>>>>> upstream-v1.7.11-2-20261215

Ở chế độ chuột trên iOS, chụm ngón tay để thu phóng và kéo bằng ba ngón để di chuyển khung nhìn khi đang phóng to. Vuốt hai ngón tay để cuộn trong ứng dụng từ xa. Khi thiết bị hỗ trợ hình trong hình và hệ thống cho phép, sau khi nhận khung hình đầu tiên, chuyển sang ứng dụng khác vẫn có thể tiếp tục xem màn hình từ xa trong cửa sổ nhỏ; nhấn cửa sổ nhỏ để quay lại phiên hiện tại. Ứng dụng theo ngôn ngữ hệ thống hoặc ngôn ngữ ứng dụng đặt riêng; xem phạm vi hỗ trợ trong [tài liệu ngôn ngữ](../localization/README.md).

<a id="android"></a>

## Ứng dụng điều khiển Android native

Ứng dụng Android hỗ trợ điện thoại và máy tính bảng arm64 dùng Android 8.0+; có thể tải APK đã ký từ [trang web chính thức](https://www.crossdesk.cn/) hoặc [GitHub Releases](https://github.com/kunkundi/crossdesk/releases) để cài. Để tự biên dịch, xem [hướng dẫn sử dụng và biên dịch Android](../apps/android/README.md).

1. Chạy CrossDesk trên máy tính, nhập ID thiết bị của máy tính ở trang chủ điện thoại, nhập mật khẩu sau khi kết nối.
2. Chọn chế độ bàn di chuột (touchpad) hoặc chạm trực tiếp trong cài đặt. Vuốt hai ngón tay cùng hướng để cuộn nội dung từ xa, kể cả khi đang phóng to vẫn cuộn được lên xuống hoặc sang ngang; chụm để thu phóng hình ảnh trên máy này, rồi dùng ba ngón tay di chuyển hình ảnh đã phóng to. Chạm hai ngón để nhấp chuột phải; cũng hỗ trợ bàn phím và chuột ngoài.
3. Mở menu nổi để chuyển màn hình, điều chỉnh chất lượng hình ảnh và tốc độ khung hình, dùng chuột ảo, gửi nhận tệp, xem trạng thái mạng và gửi văn bản clipboard. Tệp nhận có thể xuất qua mục lưu.
4. Khi chuyển ứng dụng, phiên hiện có ưu tiên duy trì qua hình trong hình của hệ thống; nếu không khả dụng, thử dùng dịch vụ foreground có thông báo. Đóng cửa sổ hình trong hình hoặc không khởi động được cơ chế duy trì nền sẽ kết thúc phiên.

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

## Mở khóa Linux khi kết nối

Cập nhật cả hai ứng dụng máy tính. Máy Linux được điều khiển phải có sẵn một phiên GNOME cục bộ do GDM quản lý. Chọn **Nhớ mật khẩu** trên máy điều khiển. Kết nối điều khiển ở chế độ thường tới desktop đang khóa sẽ hỏi mật khẩu tài khoản Linux. Chọn **Tự đăng nhập lần sau** để lưu mật khẩu vào kho thông tin xác thực của hệ thống trên máy điều khiển, sau khi GDM xác thực tài khoản và desktop được mở khóa. Mật khẩu đã lưu chỉ áp dụng cho thiết bị và tài khoản đó.

Kết nối chỉ xem và bản xem trước chạy nền trong DeskHub không kích hoạt mở khóa. Bước xác thực bổ sung, chẳng hạn mã dùng một lần, cần hoàn tất trên màn hình đăng nhập của hệ thống. Lần đăng nhập đầu tiên sau khi khởi động, desktop ảo và các môi trường desktop khác hiện chưa nằm trong phạm vi hỗ trợ.

<a id="windows-service"></a>

## Màn hình khóa và đăng nhập Windows

Windows tự chọn cách ghi hình màn hình khả dụng, không cần đặt thủ công. Khi không có màn hình, ứng dụng thử dùng màn hình ảo; nếu không khả dụng, độ phân giải hoặc tốc độ khung hình có thể bị giới hạn.

**CrossDesk Service** (tên dịch vụ `CrossDeskService`) cung cấp báo cáo trạng thái màn hình khóa, đăng nhập, nhập thông tin xác thực và màn hình bảo mật, gửi `Ctrl+Alt+Del` và chuyển tiếp đầu vào bàn phím, chuột.

Bản cài đặt mặc định đăng ký dịch vụ khởi động theo yêu cầu; ứng dụng thử khởi động dịch vụ khi chạy; nếu chưa bật chế độ không giám sát, dịch vụ tự thoát khi máy này không còn tiến trình ứng dụng CrossDesk. Bản portable có thể cài dịch vụ trong hộp thoại nhắc hoặc “Cài đặt → Dịch vụ điều khiển khi khóa màn hình”, cần quyền quản trị viên.

Sau khi bật **Tự khởi động cùng hệ thống** trong bản cài đặt Windows, bạn có thể kết nối trước đăng nhập theo chế độ kết nối đang chọn; sau đăng nhập, ứng dụng tự khởi động vào khay hệ thống, kết nối hiện có được giữ. Lần đầu bật công tắc này, ứng dụng chưa gắn vào dịch vụ nền sẽ chuyển ID của nó sang dịch vụ và kết thúc phiên CrossDesk hiện tại, nên khi đang có phiên kết nối bằng ID, dòng dưới nhóm “Khởi động và chạy nền” nói rõ không bật được lúc này. Tắt công tắc này sẽ tắt khởi động không giám sát. **Bật daemon** dùng để khôi phục sau khi giao diện thoát bất thường, là một tùy chọn khác. Bản portable và bản Debug không cung cấp công tắc tự khởi động không giám sát.

Nếu bản cũ đã bật “Tự khởi động cùng hệ thống”, khi nâng cấp ứng dụng giữ nguyên ID thiết bị, mật khẩu và lịch sử ghép đôi, đồng thời tự bật chế độ không giám sát trước đăng nhập. Nếu thông tin xác thực cũ cần chuyển đổi, ứng dụng sẽ hoàn tất ở lần chạy tiếp theo. Thiết lập đã tắt rõ ràng chế độ không giám sát trong bản mới được ưu tiên.

Lần đầu bật chế độ không giám sát chỉ dùng IP trực tiếp thì không cần lấy ID thiết bị. Khi kết nối bằng ID, cần có ID hợp lệ của máy này trước.

### Mở khóa Windows khi kết nối

<<<<<<< db5712e7
Cập nhật cả hai ứng dụng máy tính và dùng bộ cài khớp với kiến trúc hệ thống của máy Windows được điều khiển. Chọn **Nhớ mật khẩu** khi kết nối từ máy điều khiển. Nếu desktop Windows đang khóa, cửa sổ điều khiển sẽ hỏi mật khẩu tài khoản Windows từ xa. Nếu máy được điều khiển đã đặt mã PIN Windows Hello, nhấn **Dùng PIN trên màn hình đăng nhập Windows**, rồi nhập PIN trên màn hình đăng nhập của máy từ xa. Nếu màn hình đó đang hiện ô mật khẩu, trước tiên chọn **PIN** trong **Tùy chọn đăng nhập** (Sign-in options).
=======
控制端支持桌面版、Android、iOS / iPadOS 和鸿蒙手机或平板。请将两端更新到支持该功能的版本，Windows 被控端使用与系统架构匹配的安装包。在控制端连接设备时勾选 **保存密码**。连接到已锁定的 Windows 桌面时，控制窗口会提示输入远端 Windows 账号密码。若被控端已设置 Windows Hello PIN，点击 **在 Windows 登录界面使用 PIN**。在远端登录界面输入 PIN。如果当前显示密码框，先在 **登录选项** 中选择 **PIN**。
>>>>>>> upstream-v1.7.11-2-20261215

Chọn **Tự đăng nhập lần sau** để lưu mật khẩu vào kho thông tin xác thực của hệ thống trên máy điều khiển sau khi Windows chấp nhận mật khẩu. Các lần kết nối ở chế độ thường sau đó có thể tự mở khóa cùng thiết bị và cùng tài khoản Windows. Chỉ lưu mật khẩu kết nối CrossDesk thì không lưu mật khẩu Windows. Desktop đã mở khóa, phiên chỉ xem và kết nối chạy nền của DeskHub không hiện lời nhắc này. Chỉ cần ghép đôi khi máy được điều khiển đã bật chính sách chỉ cho phép thiết bị đáng tin cậy kết nối.

在手机或平板上，通过设备 ID 或 IP 直连都可以使用自动解锁。请在前台操作，锁屏密码与连接密码分开保存。在设备卡片中预先填写锁屏密码后，如果尚未绑定 Windows 账号，首次连接锁屏桌面时需点按 **解锁** 确认。勾选 **下次直接登录** 并通过 Windows 验证后，应用才会自动使用该密码。更换被控设备或 Windows 账号后，需重新确认密码。若 Windows 拒绝已保存的密码，移动端会清除该锁屏密码，本次请在远端登录界面手动解锁。删除最近连接记录也会删除对应的锁屏密码。

如果 Windows 本地账号确实没有设置密码，在解锁弹窗中勾选 **此账号未设置密码**，再点 **解锁**。要在下次连接时自动尝试，请同时勾选 **下次直接登录**。也可以在桌面端的 **主控记录** 或移动端的 **最近连接** 中打开 **设备卡片「…」→ 修改锁屏密码**，预先勾选此项。首次连接锁屏桌面时仍需确认。只有 Windows 验证成功后才会记住该选择。如果 Windows 显示 **登录** 按钮，请在远端界面点击确认。此选项不会更改 Windows 密码或 CrossDesk 连接密码。

<a id="windows-service-development-update"></a>

### Cập nhật dịch vụ Windows khi tự triển khai

Sau khi di chuyển toàn bộ thư mục ứng dụng, hãy mở `CrossDesk.exe` từ vị trí mới. Nếu bản cài đặt dùng ID thiết bị dùng chung và dịch vụ vẫn trỏ tới thư mục cũ, ứng dụng sẽ hiển thị đường dẫn dịch vụ mới. Xác nhận sửa để tiếp tục dùng ID và lịch sử ghép đôi cũ. Với bản portable, di chuyển thư mục `data` cùng các tệp chương trình. Nếu đã dùng dịch vụ điều khiển khi khóa màn hình, chọn **Sửa chữa (Repair)** khi được hỏi.

Bạn cũng có thể cập nhật dịch vụ thủ công nếu nhập liệu trên màn hình khóa không hoạt động và nhật ký hiển thị `Secure desktop text injection failed: error=unknown_command`. Mở **PowerShell với quyền quản trị viên** trong thư mục biên dịch đầy đủ chứa bản mới của `CrossDesk.exe`, `crossdesk_service.exe` và `crossdesk_session_helper.exe`, thực hiện:

```powershell
$repair = Start-Process .\CrossDesk.exe -ArgumentList '--service-repair' -Wait -PassThru
if ($repair.ExitCode -ne 0) {
    throw "CrossDesk service repair failed ($($repair.ExitCode))"
}
```

Trong thời gian khởi động lại dịch vụ, điều khiển từ xa có thể gián đoạn ngắn. Sau khi xong, kết nối lại và kiểm tra riêng nhập liệu trên màn hình thông thường và màn hình khóa. Dịch vụ sẽ dùng chương trình trong thư mục biên dịch này, hãy giữ thư mục đó; khi quay lại bản cài đặt, cài lại gói đầy đủ để khôi phục đăng ký dịch vụ tương ứng.

Nếu đã bật “Tự khởi động cùng hệ thống”, sau khi sửa dịch vụ hãy mở bản cài đặt từ thư mục mới một lần để cập nhật tác vụ khởi động khi đăng nhập hiện có của người dùng hiện tại.

### Điều khiển từ xa sau khi khởi động nhưng chưa đăng nhập

Bật trong “Cài đặt → Tự khởi động cùng hệ thống” rồi lưu; chế độ kết nối đang chọn được dùng cả trước và sau đăng nhập, không cần nhớ bộ thông tin kết nối khác. Bạn cũng có thể mở **PowerShell với quyền quản trị viên** trong thư mục cài đặt đầy đủ để bật cùng tính năng; trước khi bật bằng CLI lần đầu, đóng ứng dụng thông thường, hoặc dùng ngay công tắc cài đặt trong ứng dụng đang chạy:

```powershell
.\CrossDesk.exe --unattended-enable
# Xem ID thiết bị, mật khẩu dùng chung, trạng thái online và bên đang quản lý mode
.\CrossDesk.exe --unattended-status
```

Khi kết nối bằng ID, dùng `device_id` và `password` trả về. Khi kết nối IP trực tiếp, dùng địa chỉ IP, cổng và mật khẩu kết nối IP trực tiếp hiển thị trong ứng dụng. Bật lại giữ danh tính dùng chung; chứng chỉ gốc của máy chủ tự triển khai cần được cài vào kho tin cậy của máy tính cục bộ.

Sau khi bật, dịch vụ khởi động cùng Windows, không cần đặt Windows tự đăng nhập hay lưu mật khẩu đăng nhập hệ thống. Sau khi đăng nhập, có thể mở CrossDesk từ khay hệ thống. Nếu biểu tượng bị ẩn, nhấn mũi tên cạnh đồng hồ để hiện ra. Chọn “Thoát” trong menu khay sẽ ngắt điều khiển từ xa và dừng ứng dụng, tiến trình chủ không giám sát và dịch vụ Windows của lần chạy này. Cài đặt tự khởi động được giữ nguyên; dịch vụ sẽ chạy lại khi bạn mở lại CrossDesk hoặc ở lần khởi động máy tiếp theo. Đăng xuất, chuyển người dùng, khởi động lại dịch vụ hoặc gián đoạn mạng vẫn có thể gây ngắt kết nối.

<<<<<<< db5712e7
Các kết nối đến được lưu trong lịch sử kết nối gần đây của người dùng Windows hiện tại. Kết nối được thiết lập trước khi đăng nhập, nếu vẫn còn khi ứng dụng máy tính khởi động, sẽ được ghi theo thời điểm bắt đầu thực tế.
=======
使用设备 ID 时，登录前建立的连接由后台宿主保持，可在同一次远控中完成登录并继续操作。桌面客户端就绪后，新连接使用同一 ID 和密码，由桌面客户端直接收发画面、声音、剪贴板和文件。关闭开机自启后，手动打开桌面客户端仍可使用原设备身份。

被控记录保存在当前 Windows 用户的近期连接中。登录前建立的连接如果在桌面客户端启动时仍然在线，也会按实际建立时间记录。
>>>>>>> upstream-v1.7.11-2-20261215

Trước đăng nhập có thể dùng hình ảnh, bàn phím, chuột, nhiều màn hình và điều khiển màn hình bảo mật. Âm thanh, tệp, clipboard và chế độ riêng tư cần người dùng đăng nhập và chạy giao diện CrossDesk; sau khi đóng cửa sổ chính, ứng dụng ở khay hệ thống vẫn cung cấp các tính năng này. Dữ liệu dùng chung nằm ở `%ProgramData%\CrossDeskUnattended`, chỉ quản trị viên và SYSTEM truy cập được; nhật ký của tiến trình chủ không giám sát nằm ở `CrossDesk\logs\unattended` trong thư mục AppData cục bộ của tài khoản SYSTEM.

Khi không có màn hình vật lý, ứng dụng thử tạo màn hình ảo, ưu tiên độ phân giải đã ghi nhận, nếu chưa có thì dùng 1920×1080. Kết quả thực tế phụ thuộc trình điều khiển có khả dụng hay không; sau khi kết nối màn hình vật lý ổn định, ứng dụng thử chuyển lại.

```powershell
# Dừng máy được điều khiển không giám sát và khôi phục khởi động dịch vụ theo yêu cầu
.\CrossDesk.exe --unattended-disable
```

Tắt “Tự khởi động cùng hệ thống” trong cài đặt tương đương tắt chế độ không giám sát; kết quả bật/tắt bằng CLI cũng phản ánh trên công tắc này. Chỉ tắt hoặc gỡ dịch vụ thì vẫn giữ danh tính của máy. Khi gỡ ứng dụng, nếu chọn “Xóa luôn dữ liệu cục bộ của CrossDesk” trong trình gỡ cài đặt Windows, trình gỡ sẽ xóa ID thiết bị của máy và mật khẩu truy cập của máy này, danh sách thiết bị đáng tin cậy, cài đặt và lịch sử kết nối của người dùng hiện tại, cùng nhật ký của ứng dụng và dịch vụ Windows. Mật khẩu kết nối từ xa và mật khẩu màn hình khóa lưu trong Windows Credential Manager có thể vẫn còn. Sau khi xóa sạch, cài lại và đăng ký thành công sẽ nhận ID thiết bị và mật khẩu mới. Hộp chọn này mặc định không được chọn, và gỡ cài đặt im lặng cũng giữ lại các dữ liệu này.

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

<<<<<<< db5712e7
Bạn có thể tự triển khai dịch vụ signaling và TURN relay, rồi nhập thông tin kết nối trong **☰ → Cài đặt → Chung → Cấu hình máy chủ self-host** của ứng dụng máy tính. Máy điều khiển và máy được điều khiển đều cần bật cùng bộ cấu hình.

- [Hướng dẫn self-host](SELF_HOSTING.md): cách triển khai Compose hiện tại, cài đặt ứng dụng, tin cậy chứng chỉ và khắc phục sự cố.
- [CrossDesk Server](https://github.com/kunkundi/crossdesk-server): mã nguồn máy chủ và cấu hình phát hành.
- [CrossDesk Web Client](https://github.com/kunkundi/crossdesk-web-client): mã nguồn trình duyệt và tài liệu self-host.

<p align="center">
  <img src="images/desktop-self-hosted-zh.png" width="720" alt="Cài đặt máy chủ self-host" />
</p>
=======
可自行部署信令服务与 TURN 中继，并在桌面客户端 **☰ → 设置 → 常规 → 信令服务器** 中填写连接信息。控制端与被控端都需要启用同一套配置。

- [自托管指南](SELF_HOSTING.md)：当前 Compose 部署入口、客户端设置、证书信任与排查。
- [CrossDesk Server](https://github.com/kunkundi/crossdesk-server)：服务端源码与发布配置。
- [CrossDesk Web Client](https://github.com/kunkundi/crossdesk-web-client)：浏览器端源码与自托管说明。
>>>>>>> upstream-v1.7.11-2-20261215
