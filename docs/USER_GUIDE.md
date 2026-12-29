# Hướng dẫn sử dụng CrossDesk

[Về trang chủ dự án](../README.md) · [English](USER_GUIDE_EN.md)

Lần đầu sử dụng, hãy xem [tải xuống và cài đặt](../README.md#download) trước. Tài liệu này giới thiệu ứng dụng theo trình tự cài đặt, kết nối và thao tác hằng ngày; một số tính năng mới có thể chưa nằm trong gói đã phát hành, hãy xem thêm ghi chú phiên bản tương ứng.

[Cài đặt và quyền](#installation) · [Kết nối nhanh](#quick-start) · [Kết nối IP trực tiếp](#lan-direct) · [Thiết bị đáng tin cậy](#trusted-devices) · [Đánh thức máy](#wake-on-lan) · [DeskHub](#deskhub) · [Thao tác phiên](#session) · [Cài đặt và cập nhật](#settings) · [Cảm ứng trên di động](#mobile-input) · [iOS](#ios) · [Android](#android) · [HarmonyOS](#harmonyos) · [Windows không giám sát](#windows-service) · [Self-host](#self-hosting)

<a id="installation"></a>

## Thông tin cài đặt bổ sung và quyền hệ thống

Bộ cài Windows chuẩn bị [Virtual Display Driver (VDD)](https://github.com/VirtualDrivers/Virtual-Display-Driver) và VB-CABLE bản tiêu chuẩn, dùng lại driver đã có sẵn trên máy. VDD cần Windows bản x64 hoặc ARM64. Với bản portable, khi kết nối tới máy không có màn hình hoặc bật **Tắt màn hình vật lý**, có thể cần người ở máy được điều khiển xác nhận cài driver hoặc cấp quyền quản trị.

**Khớp cửa sổ** chỉ dùng màn hình ảo khi không cần cài driver hay xin quyền quản trị. Nếu không, máy điều khiển chọn một độ phân giải mà màn hình vật lý hỗ trợ, và quanh hình ảnh có thể còn viền đen.

Khi cài VB-CABLE, Windows có thể chuyển thiết bị phát mặc định sang card âm thanh ảo. CrossDesk sẽ cố khôi phục thiết bị đầu ra đã dùng trước khi cài. Nếu driver yêu cầu khởi động lại, sau khi khởi động lại hãy mở CrossDesk bằng tài khoản ban đầu để hoàn tất kiểm tra. Nếu bạn chạy bộ cài bằng một tài khoản quản trị viên khác, hãy tự kiểm tra đầu ra âm thanh của tài khoản hiện tại.

**Máy này mất tiếng sau khi cài hoặc cập nhật?** Mở **Cài đặt → Hệ thống → Âm thanh → Đầu ra** (Settings → System → Sound → Output) của Windows. Nếu đầu ra đã đổi thành `CABLE Input` hoặc `CABLE In 16ch`, hãy chọn lại tai nghe hoặc loa thường dùng. Nếu chỉ cuộc gọi không có tiếng, trong **Cài đặt âm thanh khác → Phát lại** (More sound settings → Playback), nhấp chuột phải vào thiết bị thường dùng rồi chọn **Đặt làm thiết bị liên lạc mặc định** (Set as Default Communication Device).

Linux cung cấp hai gói có thể cài độc lập cho mỗi kiến trúc; **chọn một trong hai**:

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
3. **Phóng to và điều khiển.** Nhấn hình ảnh thiết bị để vào chế độ xem phóng to chỉ xem; hình thu nhỏ phía trên cho phép chuyển thiết bị, kéo thanh phân cách giữa để điều chỉnh vùng trên và dưới. Chỉ gửi bàn phím và chuột sau khi nhấn **Tiếp quản điều khiển**. Khi điều khiển một thiết bị, chuyển sang ứng dụng khác sẽ tạm dừng gửi bàn phím và chuột; quay lại DeskHub để tiếp tục. Nhấn “Nhả điều khiển”, nhấn phím tắt nhả điều khiển (mặc định **Ctrl / ⌘ + Shift + Esc**) hoặc chuyển thiết bị để kết thúc tiếp quản.
4. **Thao tác hàng loạt.** Nhấn **Chọn**, chọn thiết bị hoặc “Chọn tất cả” để kết nối, ngắt kết nối, hoặc vào “Thêm” để tắt / bật tiếng, gửi tệp. “Chọn tất cả” bao phủ mọi trang của nhóm hiện tại; đổi nhóm xóa lựa chọn.

Lưới, hình thu nhỏ phía trên và chế độ xem phóng to chỉ xem đều hiển thị con trỏ chuột của từng máy tính. Sau khi nhấn **Tiếp quản điều khiển**, con trỏ trong hình phóng to đi theo chuột của máy này. Sau khi nhấn **Nhả điều khiển**, con trỏ lại đi theo chuột của máy từ xa.

<p align="center">
  <img src="images/desktop-deskhub-focus-zh.png" width="960" alt="Chế độ phóng to DeskHub: hình thu nhỏ thiết bị phía trên, hình ảnh chính phía dưới, nút chỉ xem, bật điều khiển nhóm và tiếp quản điều khiển; hình ảnh minh họa" />
</p>

**Sao chép tệp và thư mục.** Khi cả hai bên đã bật đồng bộ clipboard, hãy tiếp quản một thiết bị, sao chép tệp hoặc thư mục trên máy này, quay lại DeskHub rồi dán vào trình quản lý tệp của máy từ xa. Chế độ xem trước chỉ xem và điều khiển nhóm không nhận tệp sao chép từ máy này.

**Điều khiển nhóm.** Trong chế độ phóng to, nhấn “Bật điều khiển nhóm” để đồng bộ thao tác bàn phím và chuột của thiết bị hiện tại đến **tất cả thiết bị đã kết nối**, kể cả nhóm khác, trang khác và kết nối không hiển thị trong bức tường; phạm vi không bị giới hạn bởi lựa chọn hàng loạt. Các thiết bị nhận cùng tọa độ và phím; không điều chỉnh tỷ lệ riêng khi kích thước màn hình khác nhau. Nhả điều khiển hoặc chuyển sang ứng dụng khác sẽ kết thúc điều khiển nhóm.

Kết nối DeskHub mặc định tắt tiếng; khi cần âm thanh, bật qua “Chọn → Thêm → Bật tiếng”. **Trạng thái mạng** phía dưới cho phép xem kết nối trực tiếp / relay, trạng thái mã hóa, tốc độ truyền nhận, độ trễ video, tỷ lệ mất gói, độ phân giải và tốc độ khung hình của tất cả thiết bị đã kết nối. Khi cần bộ công cụ đầy đủ cho một phiên như chuyển màn hình, chế độ riêng tư, bạn có thể nhấn thiết bị đã kết nối trong “Kết nối gần đây” của cửa sổ chính để mở cửa sổ phiên riêng.

**Khi đóng DeskHub, các cửa sổ điều khiển từ xa riêng đang mở vẫn giữ kết nối, kể cả khi đã thu nhỏ.** Thiết bị chỉ dùng trong DeskHub đều bị ngắt kết nối, bất kể nhóm, trang hay phạm vi lựa chọn. Muốn giữ mọi kết nối, hãy thu nhỏ DeskHub. Xem thêm thao tác, chiến lược xem trước và tương thích phiên bản trong [tài liệu DeskHub](deskhub.md).

<a id="session"></a>

## Thao tác thường dùng trong phiên

Mỗi kết nối từ xa có cửa sổ điều khiển riêng, bạn có thể xem nhiều thiết bị cùng lúc. Lần đầu kết nối đến một thiết bị, cửa sổ dùng kích thước mặc định. Khi kết nối lại, cửa sổ trở về kích thước cửa sổ thường lần gần nhất trước khi đóng của thiết bị đó. Chuyển cửa sổ là chuyển đích điều khiển bàn phím và chuột. Đóng cửa sổ của một kết nối thường sẽ ngắt thiết bị đó, các kết nối khác vẫn chạy. Nếu DeskHub vẫn đang dùng thiết bị, đóng cửa sổ riêng vẫn giữ hình xem trước trong DeskHub. Nhấn nút mở rộng để mở thanh điều khiển đang thu gọn. Di chuột lên biểu tượng để xem gợi ý.

Khi phiên ID đang chạy mà mạng chập chờn (đổi Wi-Fi, bật hoặc tắt VPN, máy này vừa ngủ dậy) hoặc máy được điều khiển thoát rồi mở lại CrossDesk, cửa sổ điều khiển vẫn mở và báo “Đang kết nối lại...” thay vì đóng ngay. Nếu kết nối không tự hồi, ứng dụng thử nối lại trong tối đa 2 phút, giãn dần khoảng cách giữa các lần thử, và chỉ báo “Không thể kết nối lại với thiết bị từ xa.” khi vẫn không được. Chỉ phiên dùng mật khẩu bạn đã chọn “Nhớ mật khẩu” mới tự kết nối lại; mã mời, mật khẩu tạm thời và mật khẩu không lưu không bao giờ được dùng lại, khi đó cửa sổ báo lỗi như trước. Ứng dụng không thử lại khi máy được điều khiển chủ động ngắt bạn, khi mật khẩu bị đổi, hoặc khi bạn đóng cửa sổ. Kết nối IP trực tiếp và DeskHub không tự kết nối lại. Để cửa sổ chờ được qua lần máy kia thoát và mở lại, máy đó cần chạy bản CrossDesk có báo trước khi khởi động lại; với bản cũ, bản upstream hay ứng dụng di động, phiên vẫn tự nối lại khi mạng chập chờn, còn khi máy đó thoát thì cửa sổ đóng như trước.

| Mục | Công dụng |
| --- | --- |
| Thẻ màn hình trên thanh tiêu đề | Chọn một thẻ để chuyển màn hình. Khi cửa sổ chính có nhiều thẻ, nhấn `Ctrl+Tab` để sang thẻ kế tiếp, `Ctrl+Shift+Tab` để về thẻ trước, xoay vòng ở hai đầu; chế độ chỉ xem cũng dùng được. Khi chỉ còn một thẻ, hai tổ hợp này vẫn được chuyển tiếp như thường. Dùng nút tách của thẻ để đưa màn hình đó ra cửa sổ riêng. Cửa sổ chính luôn giữ ít nhất một màn hình. Đóng cửa sổ đã tách để trả thẻ về. Nhấn, kéo, cuộn hoặc gõ phím trong cửa sổ đã tách để điều khiển màn hình đó. Chế độ chỉ xem áp dụng cho mọi cửa sổ của phiên. |
| Chỉ xem | Trước khi kết nối, có thể bật **Chỉ xem** trong “Máy tính từ xa”. Cũng có thể nhấn hình tam giác phát ở nửa trái của nút hai nửa dưới thẻ kết nối gần đây; khi di chuột lên sẽ hiện gợi ý **Chỉ xem**. Mũi tên ở nửa phải dùng để kết nối bình thường. Phiên khi đó không gửi thao tác bàn phím, chuột tới máy từ xa ngay từ lúc thiết lập. Trong phiên, nhấn biểu tượng màn hình có hình con mắt trên thanh công cụ phiên để chuyển chế độ. Khi chỉ xem, bạn vẫn có thể nghe âm thanh, chuyển màn hình và chỉnh chất lượng hình ảnh. |
| Phím tắt Windows | Nhấn biểu tượng Windows để mở menu. `Ctrl+Alt+Del` mở màn hình bảo mật của Windows từ xa, cần máy được điều khiển bật dịch vụ điều khiển màn hình khóa. `Win+L` khóa máy từ xa, `Win` mở hoặc đóng menu Start của máy từ xa. Nhấn `Ctrl+Alt+Del` trên bàn phím vật lý của máy điều khiển Windows sẽ mở màn hình bảo mật của chính máy này. |
| Loa | Phát âm thanh / tắt tiếng |
| Micrô | Gửi micrô mặc định của máy điều khiển tới ứng dụng trên máy được điều khiển. Xem [Chuyển tiếp micrô](#microphone-forwarding). |
| Thư mục | Mở cửa sổ duyệt tệp hai khung, duyệt thư mục máy này và máy từ xa, truyền tệp và thư mục hai chiều |
| Chế độ con trỏ | Nhấn biểu tượng mũi tên trên thanh công cụ, chọn **Con trỏ cục bộ**, **Con trỏ từ xa** hoặc **Ẩn con trỏ**. Nhấn `Ctrl+Alt+C` (macOS là `Control+Option+C`) để chuyển lần lượt. Khi trò chơi đã có con trỏ riêng, chọn **Ẩn con trỏ** mà không cần bật chế độ chơi game. Đưa chuột tới thanh công cụ, viền đen hoặc ra ngoài cửa sổ thì con trỏ của máy này hiện lại. |
| Chế độ chơi game | Nhấn biểu tượng tay cầm để bật, nhấn lại để hủy. Khi đưa con trỏ vào hình ảnh từ xa, thanh công cụ tự thu gọn và bạn có thể xoay góc nhìn liên tục. Phím tắt thoát mặc định là **Control+Option+Return** (macOS) hoặc **Ctrl+Alt+Enter** (Windows, Linux) trên bàn phím máy điều khiển; chuyển cửa sổ cũng thoát chế độ chơi game. Chỉ có khi máy được điều khiển hỗ trợ nhập chuột tương đối. |
| Cài đặt hình ảnh | Điều chỉnh chất lượng hình ảnh, tốc độ khung hình ghi hình, độ phân giải từ xa, tỷ lệ DPI và tùy chọn hình ảnh trong phiên hiện tại |
| Trạng thái mạng | Xem lưu lượng, tỷ lệ mất gói, tốc độ khung hình, độ phân giải, trực tiếp / relay, trạng thái mã hóa, bộ mã hóa máy được điều khiển và bộ giải mã máy điều khiển |
| Chế độ riêng tư | Bật hoặc tắt chế độ riêng tư của máy tính được điều khiển; di chuột để xem trạng thái hiện tại và thao tác khả dụng |
| Toàn màn hình | Bật / tắt toàn màn hình cho cửa sổ phiên hiện tại mặc định bằng `Globe+F` trên macOS hoặc `Ctrl+Alt+F` trên Windows và Linux, kể cả ở chế độ chỉ xem. Khi dùng tổ hợp mặc định trên Windows, Ctrl và Alt vẫn được gửi đi bình thường, còn phím F được xử lý trên máy này. |
| Ngắt kết nối | Nhấn **×** trên thanh công cụ phiên để chọn hoặc bỏ chọn **Khóa máy từ xa**. Khi đóng trực tiếp cửa sổ phiên thông thường, CrossDesk dùng lựa chọn đã lưu của thiết bị đó mà không hỏi lại. Khi đã chọn và máy được điều khiển hỗ trợ khóa màn hình, kết nối chỉ ngắt sau khi máy được điều khiển xác nhận đã khóa hoặc chấp nhận yêu cầu khóa. Nếu yêu cầu thất bại hoặc hết thời gian chờ, kết nối được giữ lại; hãy khóa máy từ xa thủ công rồi mới ngắt kết nối |

Khi máy Windows được điều khiển bật màn hình riêng tư, vẫn dùng được bàn phím cảm ứng trên thanh tác vụ. Bàn phím và chuột vật lý vẫn bị chặn, nhưng phần mềm khác trên máy đó cũng có thể gửi phím mô phỏng. Nếu cho phép mở khóa tại máy, phần mềm mô phỏng đúng tổ hợp mở khóa đang đặt cũng có thể thoát màn hình riêng tư.

Máy điều khiển trên máy tính ghi nhớ lựa chọn **chế độ con trỏ, chế độ riêng tư, âm thanh, toàn màn hình và khóa máy từ xa** trên thanh công cụ phiên theo từng thiết bị. Khi kết nối lại, cửa sổ phiên chính khôi phục lựa chọn chế độ con trỏ, âm thanh và toàn màn hình lần trước. Chế độ riêng tư theo lựa chọn mà máy được điều khiển đã xác nhận. Nếu lần trước bạn chọn bật, máy điều khiển chỉ yêu cầu bật sau khi nhận được hình ảnh và xác nhận chế độ riêng tư khả dụng. Chế độ chỉ xem và xem trước DeskHub không gửi yêu cầu này. Nếu lần trước bạn chọn tắt, máy được điều khiển vẫn có thể tự bật chế độ riêng tư theo cài đặt của nó.

**Toàn màn hình cho cửa sổ đã tách.** Trên máy điều khiển Windows, macOS, Linux và máy tính HarmonyOS, nhấn nút toàn màn hình cạnh thẻ màn hình của cửa sổ đã tách để xem toàn màn hình trên màn hình chứa cửa sổ đó. Nút “Thoát toàn màn hình” ở giữa cạnh trên màn hình hiển thị trong 3 giây rồi thu lại thành một vạch ngắn. Đưa chuột lên vạch ngắn và giữ một lúc, rồi nhấn “Thoát toàn màn hình” để trở lại cửa sổ. Chế độ chỉ xem cũng dùng được.

**Tùy chỉnh phím tắt trên máy này**

Trong cửa sổ điều khiển chính, nhấn **Ctrl+Alt+H** (macOS là **Control+Option+H**) để thu nhỏ cửa sổ hiện tại mà vẫn giữ kết nối. Sau khi chuyển sang ứng dụng khác, nhấn lại để quay về đúng phiên đó. Chế độ chỉ xem cũng dùng được. Khi bạn tự khôi phục cửa sổ từ thanh tác vụ hoặc Dock, CrossDesk nhả phím tắt toàn cục này. Cửa sổ màn hình riêng và DeskHub không dùng phím tắt này.

Nếu hệ thống đã chiếm tổ hợp này, hãy đổi tổ hợp khác trong cài đặt. Desktop Wayland cần hỗ trợ phím tắt toàn cục và có thể yêu cầu bạn xác nhận tổ hợp khôi phục cửa sổ.

Trên máy tính, mở **☰ → Cài đặt → Phím tắt**. Ví dụ, để đổi phím chuyển con trỏ, nhấn tổ hợp phím bên phải **Máy tính từ xa → Chuyển chế độ con trỏ**. Mỗi thao tác có công tắc riêng. Khi tắt, tổ hợp cũ vẫn được giữ và bật lại là dùng tiếp; trong lúc tắt, bạn có thể gán tổ hợp đó cho thao tác khác. Nếu bị trùng, hãy sửa một trong hai trước rồi mới bật. Nhấn **Lưu** để áp dụng.

Nhấn vào tổ hợp phím để ghi tổ hợp mới. Trong lúc ghi, nhấn riêng `Esc` để hủy lần sửa này, nhấn riêng phím xóa lùi (`⌫` trên Mac) để xóa gán phím. “Đặt lại” khôi phục mọi phím tắt và công tắc; nhấn **Hủy** để bỏ thay đổi chưa lưu.

Có thể dùng riêng `F1–F12`, hoặc kết hợp phím bổ trợ với phím chức năng, chữ cái, chữ số, phím cách, Enter, `Tab` hay `Esc`. Phím tắt nhận theo bàn phím của máy này và áp dụng cho mọi phiên trên máy. Hãy tránh các tổ hợp hệ điều hành giữ riêng và các tổ hợp cần gửi tới máy từ xa.

Muốn đổi phím thoát màn hình riêng tư tại máy, trên máy được điều khiển vào **Cài đặt → Phím tắt → Máy được điều khiển → Tắt chế độ riêng tư** để ghi rồi lưu. Windows và Linux X11 mặc định dùng `Ctrl+Alt+Shift+F12`, macOS mặc định dùng `Control+Option+Shift+Esc`. Phím này chỉ thoát được màn hình riêng tư khi đã bật **Cho phép mở khóa chế độ riêng tư khi đang được điều khiển** và phím tắt đã được gán và bật.

**Bàn phím vật lý và phím tắt cục bộ.** Nhấn vào hình ảnh từ xa và giữ cửa sổ phiên ở phía trước. Khi đang bắt phím, Windows, macOS có quyền Trợ năng, và máy tính HarmonyOS có quyền chặn bàn phím có thể chặn và chuyển tiếp các phím F1–F12 tiêu chuẩn, phím điều hướng và các phím tắt được gửi tới ứng dụng. Nếu hàng phím trên cùng của máy Mac đang chỉnh độ sáng hoặc âm lượng, giữ Fn hoặc Globe để gửi phím chức năng tiêu chuẩn. Trên X11, CrossDesk không chiếm giữ bàn phím. Trên Wayland, ứng dụng chỉ nhận các phím được gửi tới cửa sổ. Super và Alt+Tab vẫn có thể tác động lên desktop Linux cục bộ.

Trên macOS, toàn màn hình đưa phiên sang một Space riêng. Vuốt ba ngón sang trái hoặc phải trên trackpad để chuyển giữa Space đó và desktop.

**Cài đặt → Chung → Giao diện → Toàn màn hình chìm đắm** được bật mặc định. Thanh menu và Dock của máy này luôn ẩn, thanh công cụ phiên mặc định neo ở góc trên bên trái. Kéo biểu tượng CrossDesk để đổi vị trí; vị trí neo được giữ khi vào hoặc thoát toàn màn hình. Khi toàn màn hình, có thể dùng phím tắt để chuyển màn hình. Muốn tách màn hình ra cửa sổ riêng, hãy thoát chế độ toàn màn hình chìm đắm rồi dùng các thẻ màn hình trên thanh tiêu đề. Muốn dùng Split View cùng một ứng dụng trên máy này, hãy tắt toàn màn hình chìm đắm rồi lưu. Nếu phiên đang ở toàn màn hình, hãy thoát toàn màn hình trước, sau đó chọn Split View từ nút cửa sổ màu xanh lá. Thanh menu và Dock trở lại hành vi thông thường ở lần tiếp theo phiên vào toàn màn hình.

Bật **Chỉ xem** sẽ nhả các phím và nút chuột đang giữ, dừng chuyển tiếp micrô và tạm dừng đồng bộ clipboard của kết nối này. Điều khiển lại để bật lại micrô, bắt đầu truyền tệp hoặc đổi độ phân giải và tỷ lệ DPI của màn hình từ xa.

Khi có máy điều khiển kết nối, máy tính được điều khiển hiển thị **Đang được điều khiển** và số thiết bị đang kết nối ở bên trái menu **☰** góc trên bên phải cửa sổ chính. Nhấn **Đang được điều khiển** để mở danh sách thiết bị, chọn một máy điều khiển để gửi tệp hoặc ngắt kết nối. Nhấn ra ngoài bảng hoặc nhấn Esc để thu gọn danh sách.

Theo mặc định, ứng dụng máy tính đồng bộ văn bản, hình ảnh và tệp đã sao chép theo cả hai chiều. Văn bản và ảnh chụp màn hình được đồng bộ âm thầm; thông báo truyền chỉ hiện khi nhận tệp hoặc thư mục. **Cài đặt → Chung → Bảo vệ quyền riêng tư → Đồng bộ clipboard** quyết định quyền truy cập clipboard cho mọi kết nối trên máy này. Khi tùy chọn này bật, dùng thanh công cụ phiên để bật hoặc tắt đồng bộ cho thiết bị hiện tại; CrossDesk ghi nhớ lựa chọn này khi bạn kết nối lại. Tắt đồng bộ cho một thiết bị sẽ thu hồi các hình ảnh và tệp đang chờ thiết bị đó nhận. Bật lại để chia sẻ lần sao chép tiếp theo mà không cần kết nối lại. Bạn có thể đổi nơi nhận tệp trong “Cài đặt → Chung → Đường dẫn lưu tệp”. Đóng cửa sổ chính sẽ ẩn cửa sổ và giữ chương trình chạy; để thoát hoàn toàn, dùng mục thoát trong khay hệ thống hoặc thanh menu.

Để **dán ảnh chụp màn hình**, trước tiên hãy cập nhật ứng dụng Windows, macOS hoặc Linux ở cả hai bên lên phiên bản hỗ trợ clipboard hình ảnh. Sao chép ảnh chụp màn hình vào clipboard ở một bên, rồi nhấn `Ctrl+V` (macOS dùng `⌘V`) trong ô nhập hoặc trình soạn thảo hỗ trợ hình ảnh ở bên kia. Không cần lưu tệp trước. CrossDesk đồng bộ thông tin hình ảnh trước, rồi chỉ truyền PNG khi bạn dán hoặc khi ứng dụng đọc hình ảnh. Trình quản lý clipboard cũng có thể tự đọc hình ảnh. Dán hình ảnh trên Linux không cần FUSE. Tệp PNG được sao chép trong trình quản lý tệp vẫn được truyền dưới dạng tệp.

Ứng dụng máy tính Windows, macOS và Linux hỗ trợ sao chép dán tệp hai chiều; cả hai bên đều cần phiên bản hỗ trợ dán theo yêu cầu. Sao chép tệp trong trình quản lý tệp hệ thống rồi chuyển về cửa sổ điều khiển từ xa hiện tại chỉ đồng bộ danh sách tệp; chỉ bắt đầu truyền khi dán ở đầu kia (menu chuột phải hoặc phím tắt: Windows/Linux dùng `Ctrl+V`, macOS Finder dùng `⌘V`). Góc dưới bên phải bên nhận hiển thị tiến độ nhận lô tệp này; khi hoàn tất, thao tác dán tự tiếp tục, không cần dán lại. Bạn cũng có thể sao chép tệp ở máy từ xa rồi về máy này để dán, không cần mở cửa sổ truyền tệp.

Khi cả hai bên đã cập nhật, bạn có thể sao chép cùng lúc tệp và thư mục; khi dán, thư mục con và thư mục trống được giữ nguyên. Mỗi lần chọn tối đa 128 mục; sau khi mở rộng, tối đa 1024 mục và 32 cấp thư mục, danh sách tối đa 60.000 byte. Giới hạn này chỉ tính tên tệp, kích thước và các thông tin tương tự. Khi vượt giới hạn hoặc một bên còn dùng bản cũ, hãy dùng truyền tệp hai khung. Nội dung được chọn không được chứa liên kết tượng trưng (symbolic link) hoặc reparse point của Windows (kể cả directory junction). Khi dán trên Windows, đường dẫn tương đối của mỗi mục trong danh sách phải ngắn hơn 260 đơn vị mã UTF-16.

**Dán tệp vào ứng dụng từ xa.** Sau khi cả hai bên đã cập nhật, sao chép một hoặc nhiều tệp trên máy này, rồi nhấn `Ctrl+V` hoặc `⌘V` một lần trong khung chat hỗ trợ dán tệp trên máy Windows hoặc macOS từ xa. CrossDesk tải tệp xuống trước, sau đó dán tệp đính kèm vào đúng cửa sổ ban đầu. Trong lúc tải, nếu bạn chuyển cửa sổ, nhấn chỗ khác hoặc gõ tiếp thì việc tự dán bị hủy; hãy nhấn lại phím dán ở cửa sổ đích, tệp đã tải được dùng lại từ bộ nhớ đệm. Với thư mục, hãy dán vào File Explorer hoặc Finder. Menu chuột phải trong ứng dụng và việc sao chép từ máy từ xa về ứng dụng trên máy này vẫn tùy ứng dụng có hỗ trợ định dạng clipboard của hệ thống hay không.

Truyền qua clipboard được xử lý như sao chép, không xóa tệp nguồn; bên nhận có thể hủy cả lô. Thông báo tiến độ tự thu gọn sau khi hoàn tất hoặc hủy; bên gửi không mở hộp tiến độ gửi tệp. Hãy giữ kết nối và CrossDesk trên cả hai bên chạy cho đến khi dán xong. Sao chép lại văn bản hoặc tệp làm danh sách cũ mất hiệu lực, lô cũ không ghi đè clipboard mới. Bộ nhớ đệm tải xuống thông thường được dọn khi thay clipboard, ngắt kết nối hoặc thoát. Một số ứng dụng chỉ đọc tệp khi gửi tệp đính kèm, nên dù clipboard đã bị thay hoặc kết nối đã ngắt, bên nhận vẫn giữ bộ nhớ đệm của 16 lô dán gần nhất trong 10 phút sau khi dán. Thoát CrossDesk sẽ dọn bộ nhớ đệm. Phiên nền và xem trước DeskHub không nhận các tệp được sao chép trên máy này.

Bên nhận Linux tương thích FUSE 2 và FUSE 3, dùng thư viện thời gian chạy và công cụ mount hiện có của hệ thống để cung cấp tệp đọc theo yêu cầu. Khi chạy, thử FUSE 3 trước (`libfuse3.so.3` hoặc `libfuse3.so.4`), nếu không khả dụng thì thử FUSE 2 (`libfuse.so.2`). Người dùng hiện tại vẫn cần truy cập được `/dev/fuse` và mount hệ thống tệp FUSE.

Gói Debian khai báo `fuse3 (>= 3.2) | fuse (>= 2.9)` là phụ thuộc được khuyến nghị. Khi cài bằng `sudo apt install ./ten-goi-cai-dat.deb`, APT mặc định cài các phụ thuộc khuyến nghị khả dụng. Nếu dùng `dpkg -i` hoặc đã tắt phụ thuộc khuyến nghị, hãy xác nhận bên nhận đã có một trong hai phiên bản trên trước khi dán tệp. Nâng cấp trong ứng dụng vẫn không cho tự xóa gói.

Nếu môi trường triển khai thủ công thiếu FUSE, hoặc container hay quyền hệ thống ngăn mount, bên nhận nhắc kiểm tra cài đặt FUSE và quyền mount, bạn vẫn có thể dùng cửa sổ truyền tệp; điều khiển từ xa, clipboard văn bản và sao chép tệp đến thiết bị khác không chịu giới hạn này.

Trên macOS, dùng Finder để dán vào thư mục cục bộ; tệp trùng tên được giữ lại và tệp mới được lưu bằng tên có số thứ tự.

Thanh tác vụ Windows hiển thị cửa sổ chính và cửa sổ điều khiển từ xa thành các nhóm riêng, cho phép chuyển và thu nhỏ riêng. Sau khi đóng cửa sổ chính, cửa sổ điều khiển từ xa và kết nối vẫn được giữ; khi cần cửa sổ chính, mở lại từ khay hệ thống. Biểu tượng thanh tác vụ của cửa sổ điều khiển từ xa chỉ xuất hiện khi có cửa sổ phiên; để ghim ứng dụng, hãy dùng biểu tượng cửa sổ chính.

Trên Linux, cửa sổ chính và cửa sổ điều khiển từ xa dùng mã nhóm ứng dụng khác nhau, hỗ trợ X11, XWayland và Wayland native; cách hiển thị thực tế trên thanh tác vụ do môi trường desktop và cài đặt nhóm quyết định. Đóng cửa sổ chính không ảnh hưởng kết nối từ xa; bạn có thể mở lại từ khay hệ thống. Để ghim ứng dụng, hãy dùng trình khởi chạy cửa sổ chính.

macOS giữ một biểu tượng ứng dụng CrossDesk trên Dock; cửa sổ chính và cửa sổ điều khiển từ xa có thể chuyển và thu nhỏ độc lập, không tự gộp thành thẻ cửa sổ hệ thống. Sau khi đóng cửa sổ chính, miễn còn cửa sổ hiển thị hoặc đã thu nhỏ, biểu tượng Dock vẫn được giữ và kết nối từ xa tiếp tục chạy; khi mọi cửa sổ đóng, ứng dụng ở lại thanh menu. Bạn có thể mở lại cửa sổ chính từ thanh menu.

Với H.265, Windows có thể dùng Media Foundation hoặc codec NVIDIA khi bật CUDA, macOS dùng VideoToolbox, Linux x86-64 bật CUDA dùng codec NVIDIA. Bản dựng Linux arm64 hỗ trợ mã hóa và giải mã phần mềm H.264 và AV1.

“Máy điều khiển” và “Máy được điều khiển” trong trạng thái mạng lần lượt hiển thị nền tảng và số phiên bản CrossDesk của mỗi bên. “Phương thức ghi hình” hiển thị backend ghi màn hình mà máy được điều khiển đang dùng, ví dụ DXGI hoặc ScreenCaptureKit. “Bộ mã hóa máy được điều khiển” và “Bộ giải mã máy điều khiển” hiển thị cách xử lý video thực tế đang dùng, giúp xác định có dùng tăng tốc phần cứng hay không. Thiết bị cũ không hỗ trợ hoặc chưa nhận dữ liệu sẽ hiển thị một dấu gạch ngang. Khi báo cáo hình ảnh giật, bạn có thể đính kèm các thông tin này.

Bật loa trên thanh công cụ phiên của máy điều khiển để nghe thiết bị phát mặc định của máy Windows được điều khiển. Để nghe ứng dụng xuất riêng ra thiết bị khác như tai nghe hoặc VB-CABLE, trên máy được điều khiển, mở **Cài đặt → Chung → Bảo vệ quyền riêng tư → Thu mọi thiết bị phát âm thanh** rồi lưu. Tùy chọn này hiện trên các hệ thống Windows hỗ trợ thu âm từ nhiều thiết bị. Sau khi lưu, phiên hiện tại cũng chuyển theo; nếu không khởi động được việc thu từ nhiều thiết bị, CrossDesk quay về đầu ra mặc định.

Phần mềm trộn âm có thể đưa tiếng micrô tới một thiết bị phát. Khi đó máy điều khiển vẫn nghe được âm thanh thu từ thiết bị này, kể cả khi chưa bật chia sẻ micrô. Nếu nghe thấy tiếng micrô ngoài ý muốn, hãy tắt **Thu mọi thiết bị phát âm thanh** rồi lưu. Nếu vẫn nghe thấy, hãy kiểm tra xem phần mềm trộn âm có đưa micrô tới thiết bị phát mặc định hay không. Để dừng nghe ngay mọi âm thanh từ xa, tắt loa trên thanh công cụ của máy điều khiển.

<a id="microphone-forwarding"></a>

### Chuyển tiếp micrô

Dùng micrô của bạn trong ứng dụng gọi điện, ghi âm hoặc trình duyệt trên máy tính từ xa. Máy được điều khiển cần ứng dụng CrossDesk cho Windows, macOS hoặc Linux có hỗ trợ chuyển tiếp micrô. Bạn cũng có thể chia sẻ micrô từ điện thoại hoặc máy tính bảng Android, iOS hoặc HarmonyOS.

1. **Trên máy điều khiển**, kết nối rồi nhấn biểu tượng micrô trên thanh công cụ phiên. Trên di động, mở menu nổi của phiên và chạm **Chia sẻ micrô**. Cho phép CrossDesk dùng micrô nếu được hỏi. CrossDesk dùng đầu vào âm thanh mặc định của máy điều khiển.
2. **Trên máy được điều khiển**, mở ứng dụng họp hoặc ghi âm và chọn thiết bị đầu vào mặc định của hệ thống. Windows, macOS và Linux mặc định chuyển đầu vào của hệ thống sau khi nhận khung âm thanh micrô chia sẻ đầu tiên và ghi thành công vào thiết bị ảo. Chỉ kết nối thôi thì không chuyển. Windows chuyển cùng lúc micrô mặc định cho ghi âm và cho liên lạc. Hãy nói vào micrô của máy điều khiển và kiểm tra thanh mức âm đầu vào của ứng dụng trên máy được điều khiển có chuyển động hay không.
3. **Ở lần kết nối sau**, máy điều khiển dùng lại trạng thái bật/tắt micrô lần trước với máy được điều khiển này. Lần kết nối đầu tiên mặc định tắt. Sau khi bạn tự bật và chia sẻ thành công, lần sau kết nối lại cùng máy đó, CrossDesk sẽ tự thử chia sẻ; khi thành công, biểu tượng micrô được tô sáng. Muốn lần kết nối sau vẫn tắt, hãy tự tắt chia sẻ trước khi ngắt kết nối.

Ngắt kết nối, chuyển sang chỉ xem hoặc chuyển ứng dụng di động xuống nền đều dừng chia sẻ nhưng vẫn giữ lựa chọn lần trước. Khi lấy lại quyền điều khiển hoặc quay lại ứng dụng trong cùng phiên, bạn cần tự bật lại chia sẻ. Mỗi lúc chỉ một máy điều khiển được chia sẻ micrô với một máy được điều khiển. Nút loa điều khiển riêng phần âm thanh bạn nghe từ máy được điều khiển.

Khi tắt chia sẻ, khi máy điều khiển đang chia sẻ micrô ngắt kết nối hoặc khi máy được điều khiển thoát bình thường, CrossDesk khôi phục đầu vào ban đầu nếu đầu vào mặc định vẫn là thiết bị do CrossDesk tự chọn và thiết bị cũ còn kết nối, kể cả khi các máy điều khiển khác vẫn đang kết nối. Đầu vào bạn tự đổi trong lúc chia sẻ được giữ nguyên.

**Chỉ muốn dùng micrô từ xa trong một ứng dụng?** Trên máy được điều khiển, mở **Cài đặt → Chung → Bảo vệ quyền riêng tư**, tắt **Dùng micrô từ xa làm đầu vào mặc định** rồi lưu, sau đó chọn thiết bị trong bảng dưới đây ngay trong ứng dụng. Tắt mục này không dừng chuyển tiếp micrô và không đổi lựa chọn chia sẻ của máy điều khiển.

Nếu ứng dụng không chuyển theo hệ thống, hãy mở lại cài đặt âm thanh hoặc tự chọn thiết bị ảo. Khi máy này cũng đang chia sẻ micrô ra ngoài, CrossDesk tạm dừng tự chuyển để tránh gửi ngược lại âm thanh vừa nhận.

| Máy được điều khiển | Micrô cần chọn trong ứng dụng trên máy được điều khiển | Thiết lập lần đầu |
| --- | --- | --- |
| macOS | `CrossDesk Microphone` | Bộ cài CrossDesk đã kèm micrô ảo. |
| Windows | `CABLE Output (VB-Audio Virtual Cable)` | Bộ cài Windows chuẩn bị driver. Bạn có thể chia sẻ micrô ngay khi các thiết bị âm thanh của driver sẵn sàng. Bản portable cài driver còn thiếu ở lần dùng đầu tiên. Để cài trước hoặc thử lại, mở **Cài đặt → Chung → Bảo vệ quyền riêng tư → Nhận micrô từ máy từ xa**. Nếu vừa gỡ VB-CABLE, hãy khởi động lại máy trước khi cài lại. VB-CABLE là phần mềm donationware của VB-Audio. [Ủng hộ tác giả hoặc mua giấy phép](https://vb-audio.com/Cable/). |
| Linux | `CrossDesk-Microphone` | CrossDesk tạo thiết bị trong phiên âm thanh của người dùng desktop khi bắt đầu chia sẻ. |

<a id="macos-virtual-microphone"></a>

#### Kiểm tra micrô ảo trên máy Mac được điều khiển

Mở **Cài đặt hệ thống → Âm thanh → Đầu vào** của macOS. Kiểm tra trong danh sách có `CrossDesk Microphone`. **Khi kết nối vào chính máy Mac này để thử**, hãy giữ micrô vật lý làm đầu vào mặc định của hệ thống và chỉ chọn `CrossDesk Microphone` trong ứng dụng ghi âm.

- **Micrô chưa được cài.** Khi khởi động, CrossDesk mở hộp thoại quyền hệ thống. Nhấn **Cài đặt** bên cạnh **Micrô ảo tích hợp** và xác nhận cho trình cài đặt. Bạn có thể chọn **Để sau** rồi quay lại **Cài đặt → Chung → Bảo vệ quyền riêng tư → Quản lý quyền hệ thống** trong CrossDesk.
- **CrossDesk báo “Đã cài đặt” nhưng Âm thanh → Đầu vào không có thiết bị.** Hãy thử khởi động lại dịch vụ âm thanh trên máy Mac được điều khiển. Việc này làm gián đoạn mọi âm thanh trên máy Mac đó trong chốc lát, vì vậy hãy kết thúc các cuộc gọi hoặc bản ghi âm trước khi chạy lệnh sau trong Terminal.

  ```sh
  sudo killall coreaudiod
  ```

  Khi thiết bị đã xuất hiện trong **Âm thanh → Đầu vào**, mở lại ứng dụng ghi âm và chọn `CrossDesk Microphone`. Nếu hệ thống vẫn không có thiết bị, hãy khởi động lại máy Mac.

#### Chọn micrô trên máy Linux được điều khiển

Máy được điều khiển cần có phiên PulseAudio hoặc PipeWire-Pulse đang chạy. Sau khi máy điều khiển bật chia sẻ, máy được điều khiển cung cấp `CrossDesk-Microphone`. Bạn có thể dùng đầu vào mặc định của hệ thống hoặc chọn trực tiếp thiết bị này trong ứng dụng.

Khi dừng chia sẻ hoặc máy điều khiển ngắt kết nối, CrossDesk xóa các thiết bị mà nó đã tạo. Nếu bạn từng tự tạo micrô ảo theo hướng dẫn cũ, CrossDesk dùng lại thiết bị đó và giữ nguyên cho bạn dùng tiếp.

### Duyệt thư mục và truyền tệp

**Chỉ truyền tệp.** Nhấn biểu tượng thư mục ở cuối thẻ trong **Kết nối gần đây → Kết nối đi**, hoặc đưa chuột lên thẻ của một thiết bị trong DeskHub rồi nhấn biểu tượng thư mục. Xác thực xong, cửa sổ tệp hai khung mở trực tiếp. Dùng được với cả kết nối ID lẫn IP trực tiếp. Hai bên đều phải hỗ trợ chế độ chỉ truyền tệp. Kết nối riêng này không truyền hình ảnh, âm thanh và không điều khiển được bàn phím, chuột của bên kia. Nếu bên kia là bản cũ chưa hỗ trợ, ứng dụng báo cần cập nhật và không tự chuyển sang điều khiển từ xa.

Khi **truyền tệp độc lập**, đóng cửa sổ tệp ở một trong hai bên rồi nhấn **Ngắt kết nối** sẽ ngắt ngay kết nối này và hủy các tác vụ đang truyền, đang chờ. Nhấn **Hủy** hoặc Esc để truyền tiếp. Nếu chọn **Không hỏi lại** rồi xác nhận, từ lần sau đóng cửa sổ truyền tệp độc lập trên máy này sẽ ngắt ngay. Bật lại lời nhắc ở **Cài đặt → Chung → Xác nhận trước khi đóng cửa sổ truyền tệp độc lập**.

Nếu thiết bị đã kết nối, cửa sổ tệp dùng lại phiên hiện tại và giữ thiết lập hình ảnh, âm thanh. Khi đang **Chỉ xem**, hãy thoát chế độ này trước. Đóng cửa sổ tệp của kết nối dùng chung vẫn giữ phiên và các tác vụ truyền.

Đặt cửa sổ thư mục trên máy này cạnh cửa sổ chính của phiên CrossDesk. Ở một bên, chọn một hoặc nhiều tệp hay thư mục, nhấn giữ một mục rồi kéo sang bên kia. Thả **lên biểu tượng thư mục** để sao chép vào thư mục đó, hoặc **lên chỗ trống trong thư mục** để sao chép vào thư mục đang mở. Tệp nguồn được giữ nguyên, tệp trùng tên được lưu thành bản sao riêng. Khi kéo từ máy từ xa về máy này, nhấn trong hình ảnh từ xa, kéo ra ngoài cửa sổ phiên rồi mới thả. Nhấn Esc để hủy.

Kéo thả hai chiều cần cập nhật cả hai bên. Trên Windows, nếu CrossDesk chạy với quyền quản trị viên, sau khi kéo tệp từ File Explorer vào, hãy kiểm tra thiết bị đích và danh sách tệp rồi mới xác nhận gửi. Các vị trí nhận diện được gồm File Explorer và desktop của Windows, Finder và desktop của macOS, cùng cửa sổ GNOME Files một thẻ trên X11 khi đã bật trợ năng. Cửa sổ điều khiển trên Linux có thể chạy trên X11 hoặc XWayland, và đích kéo ra trên máy này cũng phải nhận diện được qua X11. macOS cần cấp quyền Trợ năng cho CrossDesk và có thể cần thêm quyền tự động hóa để đọc thư mục của cửa sổ Finder. Khi dùng Wayland gốc hoặc trình quản lý tệp khác, hãy chọn thư mục trong cửa sổ duyệt tệp hai khung trên thanh công cụ phiên.

Nhấn nút thư mục trên thanh công cụ phiên để xem đồng thời danh sách tệp máy này và máy từ xa. Bạn có thể nhập đường dẫn, về thư mục cha, lọc theo tên, chọn nhiều tệp hoặc thư mục rồi nhấn **Gửi đến máy từ xa** / **Gửi đến máy này**, hoặc kéo thả giữa hai khung. Thư mục đích cần tồn tại; tệp trùng tên được lưu riêng theo quy tắc đặt tên khi xung đột; duyệt thư mục từ xa cần máy được điều khiển tương thích.

**Gửi từ máy được điều khiển**: ở cửa sổ chính, nhấn **Đang được điều khiển**, chọn máy điều khiển rồi nhấn **Gửi tệp**. Nếu khung bên phải hiện **Đang chờ máy điều khiển mở mục Truyền tệp**, bạn có thể chọn tệp trước ở khung trái. Nhờ người ở máy điều khiển mở thanh công cụ phiên và nhấn nút thư mục **Truyền tệp**, không cần chỉ định thư mục nhận. Khung phải tự tải thư mục của máy điều khiển. Nếu máy điều khiển dùng bản cũ, nhấn **Làm mới thư mục máy điều khiển**. Xác nhận thư mục đích rồi nhấn **Gửi tới máy điều khiển**.

Sau khi máy điều khiển mở cửa sổ truyền tệp, máy được điều khiển có thể duyệt thư mục của máy điều khiển trong kết nối này. Với kết nối điều khiển dùng chung, đóng cửa sổ tệp vẫn duyệt được; quyền này hết hiệu lực khi ngắt kết nối.

Khi chọn nhiều tệp, các tệp cùng chiều được truyền lần lượt. **Tác vụ truyền** ở phía dưới đếm theo tệp. Ví dụ, khi gửi 5 tệp, sau khi tệp đầu bắt đầu, danh sách cho biết tổng số 5 tệp, 1 tệp đang truyền và 4 tệp đang chờ. Thu gọn danh sách vẫn thấy các con số này. Nhấn **Mở rộng** ở bên phải mỗi lô để xem tên tệp, tiến độ và trạng thái chờ, hoặc hủy từng tệp.

Dòng tổng của mỗi lô hiển thị tiến độ cả lô, tốc độ hiện tại và thời gian còn lại ước tính. Với kết nối điều khiển dùng chung, sau khi đóng cửa sổ tệp, thông báo tiến độ ở góc dưới bên phải vẫn cho biết số tệp chờ, tốc độ và thời gian còn lại.

Tốc độ cập nhật khoảng mỗi giây một lần. Thời gian còn lại tính theo dung lượng đã truyền, thời gian đã dùng và phần còn lại, và được ước tính lại khi tốc độ mạng thay đổi kéo dài. Khi khựng ngắn, ước tính cũ được giữ. Lúc mới bắt đầu hoặc khoảng 3 giây liền không có tiến độ, ứng dụng hiện `--:--`, có đủ dữ liệu mới thì hiện lại.

Nhấn **Xóa mục đã hoàn tất** để dọn lịch sử đã xong. Đường dẫn, tên tệp và trạng thái hoàn tất trong hình đều là dữ liệu minh họa.

Trong lúc truyền tệp và thư mục, CrossDesk theo dõi độ trễ của chính luồng tệp. Khi đường mạng bắt đầu nghẽn, tốc độ gửi tệp được hạ xuống để hình ảnh và thao tác chuột phím vẫn mượt; khi mạng thông trở lại, tốc độ tự tăng lên. Vì vậy trên mạng chậm, truyền tệp trong lúc điều khiển có thể lâu hơn một chút. Tệp dán qua clipboard chưa được điều tốc theo cách này.

<p align="center">
  <img src="images/desktop-files-zh.png" width="960" alt="Cửa sổ truyền tệp: danh sách tệp máy này và máy từ xa, hướng gửi và trạng thái tác vụ; dữ liệu minh họa" />
</p>

### Điều chỉnh hình ảnh trong phiên

Sau khi kết nối thành công, nhấn **Cài đặt hình ảnh** (biểu tượng thanh trượt) trên thanh công cụ để đổi ngay trong phiên chất lượng thấp / trung bình / cao, tốc độ khung hình mục tiêu, và Mượt / Ưu tiên chất lượng / Cân bằng. Máy được điều khiển hỗ trợ tốc độ khung hình cao cho phép chọn **30 / 60 / 120 / 144 FPS**. Máy được điều khiển phiên bản cũ có hỗ trợ cài đặt hình ảnh cho phép chọn 30 / 60 FPS. Tốc độ khung hình thực tế nhìn thấy phụ thuộc vào tốc độ cập nhật hình ảnh, tần số quét màn hình hai bên, hiệu năng mã hóa và giải mã, và điều kiện mạng.

Trên màn hình chính Windows hỗ trợ khớp cửa sổ, CrossDesk nhớ lựa chọn độ phân giải cố định hay **Khớp cửa sổ** theo màn hình gốc. Khi bật màn hình riêng tư hoặc đổi cỡ cửa sổ, số hiệu màn hình tạm thời do Windows cấp lại không làm đổi lựa chọn này. Phiên không có màn hình và màn hình mở rộng độc lập lưu thiết lập riêng.

**Tắt màn hình vật lý** và **Khớp cửa sổ** có thể bật theo thứ tự bất kỳ và dùng chung màn hình nền ảo của màn hình chính. Khi chế độ riêng tư đang bật, chọn độ phân giải cố định sẽ dừng khớp và chuyển màn hình ảo sang cỡ đã chọn, màn hình vật lý vẫn tắt. Nếu không xác nhận được màn hình vật lý vẫn tắt sau khi thoát toàn màn hình, chế độ riêng tư báo bật thất bại.

Khi tắt chế độ riêng tư mà cửa sổ vẫn đang được khớp, CrossDesk giữ màn hình nền ảo. Nếu đã chọn độ phân giải cố định, CrossDesk khôi phục màn hình vật lý. Khi máy điều khiển cuối cùng ngắt kết nối, CrossDesk khôi phục bố cục và độ phân giải trước khi kết nối. Phiên không có màn hình tiếp tục dùng màn hình ảo sẵn có.

Khi máy Windows được điều khiển dùng màn hình ảo do CrossDesk tạo hoặc chế độ “Tắt màn hình vật lý”, tần số quét của màn hình ảo theo tốc độ khung hình tương tác cao nhất trong các máy điều khiển đang kết nối, và được khớp lại sau khi đổi độ phân giải. Nếu độ phân giải hiện tại không có mức tương ứng, ứng dụng ưu tiên tần số thấp nhất không dưới mục tiêu; nếu vẫn không đạt thì dùng tần số cao nhất có thể. Việc tự điều chỉnh không đổi tần số quét của màn hình vật lý hay màn hình nhân bản.

Ứng dụng máy tính điều khiển nhớ theo từng thiết bị chất lượng hình ảnh, tốc độ khung hình mục tiêu và tùy chọn hình ảnh mà máy được điều khiển đã xác nhận. Ví dụ, sau khi chọn 120 FPS cho một thiết bị, kết nối lại hoặc khởi động lại máy điều khiển đều sẽ yêu cầu lại 120 FPS. Nếu máy được điều khiển chỉ hỗ trợ 30 / 60 FPS, lần kết nối đó yêu cầu tối đa 60 FPS.

Trong **Trạng thái mạng**, **Tốc độ khung hình** cho biết mỗi giây máy điều khiển nhận được bao nhiêu khung hình video đã giải mã. Di chuột lên nhãn hoặc giá trị của mục này để xem tốc độ khung hình mục tiêu được máy được điều khiển xác nhận. Khi màn hình đứng yên, tốc độ khung hình có thể giảm xuống vài khung hình mỗi giây, thậm chí bằng 0. Khi thử tốc độ khung hình cao, hãy để hình ảnh bên máy được điều khiển thay đổi liên tục.

Khi điều khiển qua lại giữa Windows, macOS, Linux (X11 và Wayland) và máy tính HarmonyOS, bạn có thể dùng nút bên Back và Forward của chuột để thao tác với ứng dụng từ xa. Cả hai bên đều cần hỗ trợ nút bên; hành vi cụ thể do ứng dụng từ xa quyết định. Khi điều khiển nhóm trong DeskHub, chỉ các máy được điều khiển hỗ trợ nút bên mới nhận các phím này.

Mở **Cài đặt hình ảnh** trên thanh công cụ phiên rồi điều chỉnh tốc độ cuộn ngang và dọc bằng **Độ nhạy con lăn**. Nếu chiều cuộn lên xuống ngược với thói quen, bật **Đảo chiều cuộn** ngay bên dưới. Công tắc này mặc định tắt, có hiệu lực ngay khi chuyển và không đổi chiều cuộn ngang. Máy điều khiển ghi nhớ hai cài đặt này cho từng máy được điều khiển, áp dụng riêng cho từng máy khi kết nối lại và khi điều khiển nhóm trong DeskHub.

Trên máy điều khiển Windows, **Cài đặt hình ảnh → Chuyển tiếp phím tắt hệ thống (hook toàn cục)** trên thanh công cụ phiên mặc định bật. Khi tắt, các phím thông thường vẫn được gửi qua cửa sổ phiên, còn các phím tắt hệ thống như `Alt+Tab`, `Win+D` do máy này xử lý. Tùy chọn này áp dụng cho mọi phiên và vẫn giữ sau khi khởi động lại.

**Ánh xạ phím**

Mở **Cài đặt hình ảnh → Ánh xạ phím** trên thanh công cụ phiên. Khi điều khiển qua lại giữa macOS và Windows hoặc Linux, bạn có thể chọn một trong các phương án dưới đây hoặc sửa trực tiếp ba phím bổ trợ. Các phím khác giữ nguyên hành vi.

| Phương án ánh xạ | Khi điều khiển Mac từ Windows, Ctrl, Win, Alt lần lượt tương ứng với |
|---|---|
| Phím gốc | Control, Command, Option |
| Phím tắt quen thuộc (mặc định trên máy tính) | Command, Control, Option |
| Vị trí phím | Control, Option, Command |

Ví dụ, sau khi chọn **Phím tắt quen thuộc**, nhấn Ctrl+C là sao chép được trên Mac. Hệ điều hành của máy này có thể giữ lại một số phím tắt nên CrossDesk không chuyển tiếp được.

Nhấn **Lưu** để áp dụng ngay. CrossDesk ghi nhớ thiết lập theo hệ điều hành của máy được điều khiển. Giữa các bố cục bàn phím cùng loại, mặc định dùng phím gốc và bạn có thể sửa từng phím. Cấu hình riêng của thiết bị đã có được ưu tiên; khi thấy **Chỉ thiết bị này**, nhấn **Đặt lại** rồi lưu để dùng lại cài đặt theo nền tảng.

Khi máy được điều khiển dùng Windows, macOS hoặc Linux X11, bạn còn có thể chọn độ phân giải màn hình nền được màn hình hiện tại hỗ trợ trong **Cài đặt hình ảnh → Độ phân giải**. Điều chỉnh không cần kết nối lại; khi máy điều khiển cuối cùng ngắt kết nối, chế độ hiển thị trước lần điều chỉnh đầu tiên trong thời gian kết nối được khôi phục. Linux cần ghi hình X11 và máy chủ hiển thị hỗ trợ RandR; Wayland, XWayland và cấu hình hiển thị dùng thu phóng hoặc di chuyển khung nhìn tùy chỉnh hiện chưa được hỗ trợ. Độ phân giải khả dụng do màn hình hoặc máy chủ hiển thị ảo cung cấp; màn hình ảo chỉ có một chế độ sẽ không được tạo thêm chế độ.

Trên máy tính, mở **Cài đặt hình ảnh** từ thanh công cụ; trên Android, iOS và HarmonyOS, mở từ menu nổi. Kéo thanh trượt **DPI** sang phải để phóng to chữ và giao diện trên máy từ xa, áp dụng khi thả tay. Thanh trượt chỉ hiện khi màn hình hiện tại có nhiều mức khả dụng. Chỉnh DPI trên di động không tắt “Khớp màn hình này”.

Máy điều khiển trên máy tính và di động nhớ mức DPI đã áp dụng thành công theo từng thiết bị và màn hình; màn hình ảo tạm thời và màn hình vật lý tương ứng lưu riêng. Lần sau kết nối hoặc chuyển sang màn hình đó, nếu mức đã lưu còn được hỗ trợ thì máy điều khiển tự áp dụng. Khi chỉ xem, khi máy từ xa đang khóa hoặc có máy điều khiển khác cùng kết nối, việc tự áp dụng tạm dừng. Khi máy điều khiển cuối cùng ngắt kết nối, CrossDesk thử khôi phục tỷ lệ trước đó.

- **Windows** dùng các mức tỷ lệ mà màn hình hiện tại hỗ trợ, giữ nguyên độ phân giải.
- **macOS** dùng các chế độ hiển thị cùng tỷ lệ khung hình do hệ thống cung cấp. Tăng DPI làm màn hình nền logic nhỏ lại, con số độ phân giải cũng đổi theo. Nếu sau đó bạn tự chọn độ phân giải cố định, chế độ mới chọn được dùng.
- **Linux** hỗ trợ desktop một màn hình. GNOME ưu tiên các mức tỷ lệ của hệ thống trên cả X11 và Wayland. Wayland chỉ hỗ trợ bố cục logic GNOME khớp được với màn hình đang chia sẻ, và chỉnh DPI được ngay cả khi không có menu độ phân giải. Phiên X11 của Xfce chỉnh DPI phông chữ qua dịch vụ thiết lập. Các môi trường X11 tương thích khác chỉnh DPI phông chữ qua Xft, một số ứng dụng phải mở lại mới có hiệu lực.

<p align="center">
  <img src="images/desktop-stream-video-settings-zh.png" width="800" alt="Menu cài đặt hình ảnh của phiên từ xa hiện tại: độ phân giải, chất lượng hình ảnh, tốc độ khung hình ghi hình và tùy chọn hình ảnh; nền là ảnh minh họa trang công khai" />
</p>

**Khớp độ phân giải mặc định tắt trên cả máy tính lẫn di động.** CrossDesk nhớ lựa chọn theo từng máy được điều khiển và từng màn hình. Khi kết nối lại hoặc chuyển màn hình, CrossDesk chỉ tự khớp độ phân giải cho màn hình mà bạn đã bật khớp.

Trong **Cài đặt hình ảnh** trên máy tính, công tắc **Khớp cửa sổ** nằm dưới ô chọn **Độ phân giải**. Danh sách chỉ liệt kê độ phân giải cố định; khi thu gọn, ô này hiện độ phân giải thực của máy từ xa.

Trên Android, iOS và HarmonyOS, mở **Cài đặt hình ảnh** từ menu nổi, công tắc **Khớp màn hình này** nằm dưới ô **Độ phân giải màn hình máy được điều khiển**. Khi đã bật, nếu bạn xoay thiết bị hoặc đổi cỡ chia màn hình, CrossDesk chờ vùng hiển thị ổn định rồi mới khớp lại. Khi điều khiển Mac theo chiều ngang, nếu màn hình nền ảo cần tạo cao chưa tới 720 điểm, CrossDesk phóng theo đúng tỷ lệ lên 720 điểm trong phạm vi màn hình hỗ trợ để đủ chỗ cho cửa sổ, thanh menu và Dock. Chụm hai ngón chỉ đổi khung nhìn trên máy này. Khi chỉ xem, ở hình trong hình, chạy nền hoặc có máy điều khiển khác kết nối, việc tự điều chỉnh tạm dừng.

Khi tắt khớp, nếu độ phân giải hiện tại có trong danh sách thì CrossDesk giữ nguyên. Nếu không, ứng dụng ưu tiên khôi phục độ phân giải màn hình vật lý dùng lần trước, hoặc chọn mức gần nhất với cỡ hiện tại. Bạn cũng có thể chọn thẳng một độ phân giải cố định trong danh sách; chuyển thành công thì công tắc khớp tự tắt.

Trong lúc tự khớp hoặc tự chọn độ phân giải, phía trên hình ảnh hiện **Đang điều chỉnh kích thước màn hình**. Nếu đang mở cài đặt hình ảnh, thông báo hiện dưới mục độ phân giải và tự mất khi có hình mới.

**Màn hình vật lý của máy được điều khiển có thể tạm tắt.** Khi độ phân giải sẵn có không khớp, máy được điều khiển hỗ trợ màn hình ảo có thể tạm chuyển sang màn hình ảo. Nếu không tạo được, ứng dụng khớp với mức sẵn có và hình ảnh có thể còn viền đen. Menu hiện độ phân giải thực.

Khi dùng **Khớp cửa sổ** trên máy Mac điều khiển, CrossDesk khớp độ phân giải từ xa theo cỡ khả dụng của cửa sổ toàn màn hình, tránh vùng camera. Nếu tỷ lệ vẫn chưa khớp, hoặc bạn dùng độ phân giải cố định khác tỷ lệ, CrossDesk làm tối và làm mờ mép hình để lấp phần trống. Màn hình từ xa vẫn đầy đủ và phạm vi định vị chuột không đổi.

**Khi điều khiển desktop Linux X11**, máy điều khiển Windows, macOS và Linux khớp màn hình hiện tại theo kích thước logic của vùng video sau khi cỡ cửa sổ ổn định. Chỉ tự điều chỉnh khi có một máy điều khiển và không mở riêng cửa sổ màn hình khác. Màn hình vật lý thông thường khớp với các mức sẵn có khi chế độ riêng tư tắt, khác tỷ lệ thì có thể còn viền đen. Nếu cỡ mới đè lên màn hình bên cạnh, CrossDesk giữ độ phân giải cũ.

Desktop Xorg một màn hình có thể cấu hình thêm [màn hình ảo EVDI](LINUX_EVDI.md). Khi cần cỡ tùy ý, CrossDesk giữ các ứng dụng đang mở và tạm chuyển desktop sang đầu ra ảo, **màn hình vật lý tại máy tạm tắt**. Đầu ra ảo được dùng lại khi đổi cỡ cửa sổ và hỗ trợ chế độ riêng tư. Muốn khôi phục màn hình vật lý, tắt chế độ riêng tư rồi chọn độ phân giải cố định, hoặc ngắt máy điều khiển cuối cùng.

[Desktop Xvfb do CrossDesk tự tạo](HEADLESS.md) có thể tạm dùng cỡ không chuẩn. Khi cửa sổ lớn hơn cỡ khởi động của desktop ảo, CrossDesk thu nhỏ cỡ đích theo tỷ lệ. Khi quay lại độ phân giải cố định hoặc máy điều khiển cuối cùng ngắt kết nối, chế độ tạm bị xóa. Khi Linux là máy điều khiển, cả cửa sổ X11 và Wayland đều khớp được.

**Khi điều khiển màn hình chính của Mac** từ Mac, Windows hoặc Linux, nếu cả hai bên hỗ trợ khớp cửa sổ, CrossDesk chỉnh desktop từ xa theo kích thước logic của vùng video. Sau khi đổi cỡ, phóng to, chuyển toàn màn hình hoặc đưa cửa sổ sang màn hình khác, CrossDesk chờ vùng video ổn định rồi khớp lại. Màn hình Retina cố gắng dùng mật độ điểm ảnh gấp đôi. Ví dụ vùng video 1440 × 900 điểm thì desktop từ xa vẫn là 1440 × 900 và có thể ghi hình ở 2880 × 1800 điểm ảnh. Độ nét còn phụ thuộc chất lượng hình, bộ mã hóa và mạng.

Khi khớp, máy Mac được điều khiển ghi lại bố cục các cửa sổ thông thường trên desktop hiện tại. Mỗi lần đổi độ phân giải, CrossDesk chỉnh vị trí và cỡ cửa sổ theo vùng khả dụng sau khi trừ thanh menu và Dock. Khi máy điều khiển cuối cùng ngắt kết nối, CrossDesk thử khôi phục bố cục cũ. Chỉnh cửa sổ của ứng dụng khác cần quyền Trợ năng. Cửa sổ cỡ cố định như cửa sổ chính của CrossDesk chỉ được đổi vị trí. Cửa sổ toàn màn hình và đã thu nhỏ được bỏ qua, cỡ nhỏ nhất do từng ứng dụng quyết định.

CrossDesk ưu tiên chế độ sẵn có của Mac. Với màn hình chính trên macOS 14 trở lên không khớp được tỷ lệ, ứng dụng có thể tạm tắt màn hình vật lý và chuyển desktop sang màn hình ảo; bàn phím và chuột tại máy vẫn dùng được. Mac không cắm màn hình ưu tiên các chế độ của màn hình ảo sẵn có; nếu cần cỡ khác, CrossDesk thử tạo màn hình ảo tạm thời. Việc khớp chỉ chạy khi có một máy điều khiển và không mở riêng cửa sổ màn hình vật lý khác. Trên macOS 13 hoặc khi không có màn hình ảo, ứng dụng chỉ khớp với chế độ hệ thống hỗ trợ, có thể còn viền đen.

Trong lúc khớp, khi phải tạo lại màn hình ảo, Mac cố giữ sẵn độ phân giải lần trước và tối đa 3 độ phân giải cũ hơn. Chuyển về mức đã giữ mà hệ thống hỗ trợ thì không cần tạo lại. Lần đầu sang cỡ mới, hoặc khi hệ thống không hỗ trợ mức đã giữ, hình ảnh vẫn có thể khựng ngắn. Thoát khớp hoặc ngắt kết nối thì danh sách này được xóa.

Trên máy Mac được điều khiển, chọn độ phân giải cố định hoặc ngắt kết nối để thoát khớp cửa sổ. Nếu “Tắt màn hình vật lý” đang dùng cùng màn hình ảo, CrossDesk chỉnh màn hình ảo trong khi vẫn giữ màn hình vật lý tắt. Muốn khôi phục màn hình vật lý, tắt chế độ riêng tư trước rồi thoát khớp, hoặc ngắt máy điều khiển cuối cùng.

**Khi điều khiển màn hình chính của Windows** có hỗ trợ màn hình ảo, CrossDesk khớp theo kích thước điểm ảnh của vùng video, không tính thanh tác vụ, Dock và thanh tiêu đề, và chờ vùng video ổn định rồi mới yêu cầu. Khi tạo màn hình ảo, CrossDesk cố giữ sẵn độ phân giải cho cửa sổ thường, phóng to và toàn màn hình, nên máy Mac điều khiển vào thẳng toàn màn hình vẫn quay về được cỡ cửa sổ cũ. Kéo cửa sổ sang cỡ mới có thể phải tạo lại màn hình ảo, hình ảnh khựng ngắn.

Khi chế độ riêng tư đang bật, máy Windows ưu tiên đổi cỡ ngay trên màn hình ảo hiện tại. Gặp cỡ chưa giữ sẵn, CrossDesk giữ một màn hình ảo chứa desktop và chuẩn bị cỡ mới trên màn hình ảo khác. Nếu driver hoặc dịch vụ bản cũ không hỗ trợ màn hình ảo thứ hai, vẫn chuyển được giữa các mức sẵn có. Khi không áp dụng được cỡ mới, desktop ảo khả dụng được giữ và mép hình có thể còn viền đen.

Nếu kết nối hiện tại không hỗ trợ khớp theo cửa sổ, CrossDesk khớp theo độ phân giải và tỷ lệ của màn hình chính trên máy điều khiển để hai desktop hiển thị lượng nội dung gần nhau. Đổi màn hình chính, độ phân giải hoặc tỷ lệ hiển thị thì khớp lại; đưa cửa sổ phiên sang màn hình phụ không đổi độ phân giải từ xa. macOS dùng kích thước desktop sau khi áp tỷ lệ của hệ thống; nếu màn hình chính của Mac có khuyết camera, chiều cao đích có thể nhỏ hơn chiều cao điểm ảnh của tấm nền. Windows quy đổi theo tỷ lệ của từng màn hình: desktop tại máy là 1536 × 960, Windows từ xa đặt 125% và hỗ trợ 1920 × 1200 thì CrossDesk chọn độ phân giải này. Việc khớp không sửa tỷ lệ của hệ thống. Máy Windows bản cũ không báo tỷ lệ thì tính theo 100%.

**Màn hình vật lý của máy Windows được điều khiển có thể tạm tắt.** Nếu màn hình chính không hỗ trợ cỡ điểm ảnh của vùng video, CrossDesk thử tạo màn hình ảo cùng cỡ và cửa sổ ứng dụng chuyển sang đó. Khi chưa bật chế độ riêng tư, bàn phím và chuột tại máy vẫn dùng được; chọn độ phân giải cố định để về màn hình vật lý.

Việc tự chuyển cần cả hai bên hỗ trợ, chỉ một máy điều khiển đang thao tác màn hình chính và không mở riêng cửa sổ màn hình vật lý khác. Máy điều khiển thứ hai kết nối vào thì màn hình vật lý được khôi phục, trừ khi chế độ riêng tư đang dùng chung màn hình ảo. Sau khi chuyển hoặc khôi phục, CrossDesk thử đưa các cửa sổ nằm hẳn ngoài màn hình về vùng nhìn thấy. Khi chế độ riêng tư tắt, nếu driver không cung cấp được độ phân giải đích hoặc ghi hình màn hình ảo thất bại, CrossDesk quay về màn hình vật lý và chọn mức theo chênh lệch kích thước và diện tích viền đen.

Ứng dụng máy tính và di động native nhớ độ phân giải cố định bạn tự chọn và đã áp dụng thành công theo thiết bị và màn hình. Khi kết nối lại, nếu màn hình đó còn hỗ trợ chế độ đã lưu, ứng dụng yêu cầu áp dụng lại. Bật **Khớp cửa sổ** trên máy tính hoặc **Khớp màn hình này** trên di động để bỏ độ phân giải cố định của màn hình đó.

#### Bitrate tham khảo khi stream màn hình máy tính

Mỗi ô ghi **ngân sách khuyến nghị / mức trần bitrate mục tiêu của video**, đơn vị Mbps, đã làm tròn. Ngân sách khuyến nghị áp dụng cho màn hình SDR có chuyển động liên tục. Với chữ tĩnh, mạng yếu hoặc bộ giải mã chậm, bitrate thực tế có thể thấp hơn. Cột 15 FPS là mức xem trước của DeskHub; máy được điều khiển bản mới hỗ trợ cả ba tùy chọn hình ảnh.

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

**Ưu tiên chất lượng** cố giữ chất lượng đã chọn và độ phân giải mà khung nhìn cho phép, điều chỉnh tốc độ khung hình theo ngân sách video của từng luồng, mục tiêu thấp nhất là 5 FPS. Với kết nối native, nếu chỉ có vùng nhỏ như đồng hồ hay con trỏ thay đổi, mạng ổn định và bitrate còn dư, bên gửi sẽ thử tăng tốc độ khung hình dựa trên kích thước mã hóa thực tế gần đây; cách này chỉ tăng tới tối đa 30 FPS và không vượt giá trị đã đặt.

**Mượt** giữ tốc độ khung hình mục tiêu; với màn hình thông thường, chỉ cần đạt 60% ngân sách khuyến nghị trong bảng là có thể thử độ phân giải tương ứng. **Cân bằng** khôi phục số điểm ảnh ở 30 FPS trước (dùng giá trị đã đặt nếu thấp hơn 30 FPS), rồi dùng băng thông dư để tăng tốc độ khung hình. Ở chế độ Cân bằng, màn hình thông thường thử độ phân giải khi đạt 48% ngân sách khuyến nghị của tốc độ khung hình đó; HEVC chất lượng cao trên kết nối native dùng ngân sách riêng cho chữ. Việc tăng mức thực tế còn phụ thuộc vào hàng đợi bộ mã hóa, kích thước khung hình chính (keyframe) và phản hồi từ đường truyền. Phiên trên trình duyệt còn chịu giới hạn bộ giải mã đã thương lượng và mức trần tốc độ khung hình theo mạng. Mức trần trong bảng tính theo độ phân giải và tốc độ khung hình đã chọn; DeskHub còn bị giới hạn bởi tổng băng thông của nhiều phiên. Âm thanh, RTP và lưu lượng sửa lỗi làm giảm ngân sách còn lại cho video.

Để so sánh, preset chia sẻ màn hình của LiveKit dùng 1,5 Mbps cho 720p15, 2 Mbps cho 720p30 và 5 Mbps cho 1080p30. CrossDesk tính riêng ngân sách khuyến nghị cho chuyển động liên tục và ngưỡng để thử tăng độ phân giải; cả hai đều thay đổi theo tốc độ khung hình. [Preset chia sẻ màn hình của LiveKit](https://github.com/livekit/client-sdk-js/blob/main/src/room/track/options.ts#L514-L524)

Giá trị khuyến nghị ở 60 FPS cho 720p, 1080p, 1440p và 4K dựa theo thông số stream H.264 của YouTube. Mức trần cho chuyển động mạnh dựa theo mặc định stream tương tác của Moonlight, với 4K60 là 64 Mbps, nên mức trần của một luồng video 144 FPS vào khoảng 99 Mbps. Khi DeskHub bật sửa lỗi mất gói hoặc hiển thị nhiều luồng video cùng lúc, bitrate video thực tế được cấp sẽ thấp hơn. Các độ phân giải khác được nội suy theo số điểm ảnh; từ 60 FPS trở xuống tính theo tỷ lệ tốc độ khung hình, trên 60 FPS tăng theo căn bậc hai của tỷ lệ đó. Các mức độ phân giải thấp và mức trần 4K là giá trị kỹ thuật do CrossDesk chọn. [Khuyến nghị bộ mã hóa của YouTube](https://support.google.com/youtube/answer/2853702?hl=en) · [Cách Moonlight tính bitrate mặc định](https://github.com/moonlight-stream/moonlight-qt/blob/master/app/settings/streamingpreferences.cpp#L347-L397)

<a id="settings"></a>

## Cài đặt và cập nhật ứng dụng

Nhấn **☰ → Cài đặt** ở góc trên bên phải cửa sổ chính, chuyển **Chung / Phím tắt / DeskHub** ở phía trên, sau khi sửa nhấn **Lưu**. Chuyển thẻ vẫn giữ thay đổi chưa lưu; nhấn “Hủy” để bỏ thay đổi. “Chung” sắp xếp tùy chọn theo các mục giao diện, video, kết nối mạng; bạn có thể cuộn xuống để xem cài đặt còn lại. Nên điều chỉnh tùy chọn mã hóa và kết nối trước khi thiết lập kết nối; một số tùy chọn không thể sửa khi phiên đang chạy. Chất lượng hình ảnh, tốc độ khung hình và tùy chọn hình ảnh của phiên thông thường được điều chỉnh trên thanh công cụ phiên từ xa.

<p align="center">
  <img src="images/desktop-settings-zh.png" width="720" alt="Cài đặt chung mới: thẻ Chung và DeskHub, ngôn ngữ, mã hóa video và cài đặt kết nối mạng" />
</p>

| Cài đặt | Giải thích |
| --- | --- |
| Ngôn ngữ | Bản cài đặt mới mặc định dùng tiếng Anh. Bạn có thể chọn thủ công một trong 14 ngôn ngữ: tiếng Trung giản thể, tiếng Anh, tiếng Nga, tiếng Trung phồn thể, tiếng Nhật, tiếng Hàn, tiếng Đức, tiếng Pháp, tiếng Tây Ban Nha, tiếng Bồ Đào Nha Brazil, tiếng Thổ Nhĩ Kỳ, tiếng Hebrew, tiếng Việt và tiếng Ả Rập, hoặc chọn “Theo hệ thống”. Ở chế độ “Theo hệ thống”, nếu không có ngôn ngữ hệ thống phù hợp, ứng dụng dùng tiếng Việt; lựa chọn trong cấu hình hiện có được giữ nguyên. Xem [tài liệu bản địa hóa](../localization/README.md) |
| Codec video | Chọn H.264, H.265 hoặc AV1. Mặc định là H.265, tự chuyển về H.264 khi một trong hai bên không hỗ trợ. Chọn H.264 nếu chỉ muốn dùng H.264. Khi nâng cấp, tùy chọn gộp H.264 / H.265 cũ được chuyển thành H.265, còn AV1 được giữ nguyên. Windows và Linux x86-64 bật CUDA có thể mã hóa và giải mã AV1 bằng phần cứng trên GPU tương thích. macOS mã hóa AV1 bằng SVT-AV1, các máy hỗ trợ có thể giải mã bằng phần cứng. Khi máy tính không có mã hóa hoặc giải mã AV1 phần cứng, ứng dụng dùng SVT-AV1 để mã hóa hoặc dav1d để giải mã |
| Mã hóa tải thấp | Mặc định bật; từ lần kết nối máy tính tiếp theo, ưu tiên dùng thiết lập tải thấp mà bộ mã hóa hỗ trợ |
| Tạm dừng video khi thu nhỏ | Mặc định bật; thu nhỏ cửa sổ điều khiển thông thường giúp giảm tải giải mã video trên máy này. Âm thanh từ xa đang bật vẫn phát khi cửa sổ mất tiêu điểm hoặc bị thu nhỏ; muốn tắt tiếng, nhấn nút loa trên thanh công cụ của phiên |
| Chế độ kết nối | Chỉ kết nối ID, Chỉ kết nối IP trực tiếp, hoặc ID và IP trực tiếp. Bản cài đặt mới mặc định dùng ID và IP trực tiếp. |
| Dùng thời gian mạng của bên thứ ba | Mặc định tắt. Nếu máy tính cần đặt ngày khác vì lý do công việc, hãy bật mục này rồi lưu. Ứng dụng lấy thời gian mạng qua Roughtime để kiểm tra chứng chỉ máy chủ và thông tin xác thực relay của kết nối ID, không thay đổi đồng hồ hệ thống. Ở chế độ ID và IP trực tiếp, kết nối IP trực tiếp cũng dùng thời gian này để tạo và kiểm tra chứng chỉ. Khi khởi động, ứng dụng cần lấy được thời gian thành công; nếu thất bại sẽ tự thử lại. Chế độ chỉ kết nối IP trực tiếp hoặc khi bật proxy vẫn dùng thời gian hệ thống. Hãy bảo đảm mạng cho phép truy cập cổng UDP 5319 qua IPv4. |
| Buộc kết nối qua relay | Khi tắt, tự chọn phương thức kết nối, cho phép P2P và chuyển sang TURN relay khi cần; khi bật, chỉ kết nối qua relay |
| Lưu ảnh xem trước màn hình từ xa | Mặc định bật, lưu ảnh xem trước màn hình từ xa; khi tắt, vùng hình thu nhỏ hiển thị nền tảng máy được điều khiển và xóa ảnh xem trước hiện có, giữ lịch sử kết nối và mật khẩu |
| Chỉ phát âm thanh trên máy điều khiển | Mặc định tắt. Bật và lưu trên máy được điều khiển. Có hiệu lực khi máy điều khiển đầu tiên bắt đầu nghe, và khôi phục khi máy cuối cùng dừng nghe hoặc ngắt kết nối. Windows tắt tiếng các thiết bị phát đang hoạt động (trừ VB-CABLE tiêu chuẩn), kể cả thiết bị cắm vào trong lúc đang nghe. Các thiết bị vẫn bị tắt tiếng khi đầu ra mặc định thay đổi. Nếu bạn tự bỏ tắt tiếng trong Windows, CrossDesk sẽ tắt tiếng lại. Muốn phát đồng thời trên máy được điều khiển, hãy tắt tùy chọn này rồi lưu. Linux tắt tiếng đầu ra mặc định; ứng dụng dùng đầu ra khác vẫn có thể phát trên máy được điều khiển. macOS cần phiên bản 14.2 trở lên và quyền ghi âm thanh hệ thống. |
| Thu mọi thiết bị phát âm thanh | Chỉ hiện trên máy Windows được điều khiển có hỗ trợ, mặc định tắt. Khi tắt, chỉ gửi âm thanh của thiết bị phát mặc định của hệ thống. Khi bật, CrossDesk thu cả các đầu ra khác, kể cả card âm thanh ảo. Tùy chọn này không thay đổi phạm vi tắt tiếng trên máy được điều khiển. |
| Bật chế độ riêng tư khi có kết nối đến | Mặc định tắt. Khi bật, chế độ riêng tư tự bật khi máy này được kết nối từ xa. Trong phiên cũng có thể chuyển qua thanh công cụ của máy điều khiển |
| Chế độ màn hình riêng tư | Windows x64 và macOS mặc định dùng **Màn hình thông báo riêng tư** và có thêm **Màn hình đen**. Trên macOS 13, không chọn được **Tắt màn hình vật lý**. Nếu cấu hình đã lưu đang chọn chế độ này, CrossDesk dùng **Màn hình đen** và màn hình vật lý vẫn bật. CrossDesk bản x86 chỉ chọn được **Tắt màn hình vật lý**; hai chế độ còn lại bị làm mờ. Chế độ này cần VDD trên Windows bản x64 hoặc ARM64. Chọn **Tắt màn hình vật lý** rồi lưu để dùng chế độ này ở lần bật chế độ riêng tư tiếp theo. Windows dùng driver màn hình ảo của CrossDesk, macOS 14 trở lên dùng màn hình ảo. Tắt chế độ riêng tư hoặc ngắt kết nối thông thường sẽ khôi phục bố cục màn hình ban đầu. Trên Windows, **Tắt màn hình vật lý** vẫn dùng được khi người dùng đã đăng nhập khóa máy. Khi bật tự động chế độ riêng tư, kết nối lại vào màn hình khóa sẽ cô lập màn hình vật lý trước rồi mới đánh thức màn hình ảo. Khi máy điều khiển cuối cùng khóa máy và ngắt kết nối, máy hỗ trợ Modern Standby tiếp tục cô lập màn hình vật lý cho tới khi có thao tác tại máy, phiên được mở khóa hoặc máy điều khiển kết nối lại. Máy dùng chế độ ngủ truyền thống chờ Windows xác nhận đã khóa và tắt màn hình rồi mới khôi phục bố cục ban đầu. Nếu khóa thất bại, chờ quá hạn hoặc yêu cầu tắt màn hình bị hủy, bố cục được khôi phục và màn hình có thể sáng lên. Linux X11 mặc định dùng **Màn hình đen**. Trên desktop Xorg một màn hình đã cấu hình [màn hình ảo EVDI](LINUX_EVDI.md), cũng chọn được **Tắt màn hình vật lý** mà không cần bật khớp cửa sổ trước. Nếu khớp cửa sổ đang dùng màn hình ảo, tắt chế độ riêng tư vẫn giữ màn hình đó; chọn độ phân giải cố định hoặc ngắt máy điều khiển cuối cùng để khôi phục màn hình vật lý. Phiên Wayland hiện chưa hỗ trợ chế độ riêng tư. |
| Cho phép mở khóa chế độ riêng tư khi đang được điều khiển | Cho phép người ngồi tại máy thoát chế độ riêng tư bằng phím tắt trên bàn phím của máy. Áp dụng cho mọi chế độ màn hình riêng tư. |
| Khóa màn hình khi ngắt kết nối | Mặc định tắt. Khi bật, máy này yêu cầu khóa màn hình sau khi mọi máy điều khiển đã ngắt kết nối. Khi tắt, máy điều khiển trên máy tính, Android, iOS và HarmonyOS có thể chọn **Khóa màn hình và ngắt kết nối** trong hộp thoại xác nhận ngắt kết nối. Ở chế độ chỉ xem, khi máy được điều khiển không hỗ trợ khóa màn hình hoặc còn máy điều khiển khác đang kết nối, đóng trực tiếp cửa sổ phiên trên máy tính chỉ ngắt kết nối và giữ nguyên lựa chọn đã lưu. |
| Proxy mạng | Trong nhóm Kết nối mạng, chọn “Dùng proxy cố định của hệ thống” hoặc “Thiết lập thủ công”. Khi thiết lập thủ công, nhập địa chỉ proxy HTTP hoặc SOCKS5, có thể nhập riêng tài khoản và mật khẩu. “Kiểm tra proxy” dùng các giá trị đang nhập để kết nối tới dịch vụ tín hiệu ID. “Lưu” áp dụng proxy cho các phiên ID đến và đi trên máy này. Chọn “Không dùng proxy” rồi lưu sẽ xóa cài đặt proxy thủ công đã lưu. |
| Signaling server | Nhấn “Quản lý” để thêm máy chủ, chọn máy chủ đích rồi lưu |
| Giữ máy luôn thức | Trong “Chung → Khởi động và chạy nền”, chọn “Đã tắt” (mặc định), “Chỉ khi đang cắm sạc” hoặc “Luôn luôn”. Khi bật, kể cả khi không có ai kết nối, CrossDesk vẫn yêu cầu hệ thống không cho máy ngủ khi rảnh; màn hình vẫn có thể tự tắt. Yêu cầu này được giải phóng khi thoát CrossDesk. Tính năng này không đánh thức được máy đã ngủ. |
| Tự khởi động cùng hệ thống | Bản cài đặt DEB trên Linux cho phép điều khiển từ xa [màn hình đăng nhập X11](#linux-x11-login); khi đăng nhập vào desktop X11 của tài khoản đã gắn, kết nối có thể được giữ. Bản Release đã cài đặt trên Windows: cung cấp điều khiển từ xa trước đăng nhập bằng ID, mật khẩu hiện có; sau khi người dùng đăng nhập, GUI tự khởi động và kết nối dịch vụ nền để khôi phục đầy đủ tính năng. Bản Windows di động không cần cài đặt và Debug không hỗ trợ công tắc này. Khi bật, CrossDesk tự khởi động vào khay hệ thống lúc đăng nhập màn hình, bạn có thể mở cửa sổ chính từ khay. |
| Bật daemon | Ở chế độ máy tính Windows / macOS / Linux, lưu sẽ bật hoặc tắt ngay tự khởi động lại sau khi thoát bất thường, không cần khởi động lại chương trình; thoát bình thường hoặc đăng xuất sẽ không khởi chạy lại, chế độ console headless không bật tiến trình giám sát tích hợp |
| Đường dẫn lưu tệp | Chọn thư mục nhận tệp |

Khi đang có bất kỳ phiên CrossDesk nào, các mục định dạng mã hóa video, buộc kết nối qua relay, Signaling server, proxy mạng, đường dẫn lưu tệp, “Tự khởi động cùng hệ thống” và “Bật daemon” bị làm mờ và khóa, kèm một dòng giải thích ở đầu trang cài đặt. Muốn thay đổi, hãy kết thúc mọi phiên. Nếu chỉ truy cập máy này qua CrossDesk, hãy kết nối bằng một công cụ điều khiển từ xa khác: khi không có phiên CrossDesk, các công tắc hoạt động bình thường.

Khi bật proxy mạng, máy tính kết nối tới cả máy chủ tín hiệu lẫn relay TURN/TCP hoặc TURN/TLS qua proxy đó, nên proxy phải cho phép truy cập cả hai đích. Kiểm tra thành công nghĩa là kết nối tới máy chủ tín hiệu ID hoạt động; kết nối relay được xác minh khi phiên bắt đầu. HTTP 403 nghĩa là proxy từ chối đích đang hiển thị. HTTP 407 nghĩa là proxy yêu cầu xác thực. Cổng tín hiệu công cộng mặc định là TCP 9099; kết nối self-host dùng cổng đã cấu hình.

Proxy HTTP đã lưu từ bản cũ vẫn chỉ dùng cho tín hiệu sau khi nâng cấp. Muốn video, âm thanh, thao tác nhập và tệp cũng đi qua proxy, hãy chọn **Thiết lập thủ công** rồi lưu. Chế độ proxy hệ thống đọc một địa chỉ proxy cố định; mạng yêu cầu PAC/WPAD hoặc ngoại lệ theo từng đích cần một địa chỉ nhập thủ công dùng được cho cả hai dịch vụ. Máy Windows được điều khiển chạy trước khi đăng nhập cần truy cập được địa chỉ proxy đã lưu. Tên người dùng và mật khẩu của HTTP Basic và SOCKS5 được gửi qua kết nối TCP từ ứng dụng tới proxy, vì vậy chỉ dùng các chế độ này trên mạng tin cậy.

<details>
<summary>Windows v1.7.10: kiểm tra proxy báo “Có thể kết nối dịch vụ ID” nhưng sau khi lưu vẫn hiện “Chưa kết nối máy chủ”</summary>

“Kiểm tra proxy” chỉ mở một kết nối ngắn để xác nhận dịch vụ tín hiệu truy cập được. Sau khi lưu cài đặt, ứng dụng còn phải đăng nhập bằng ID thiết bị. Khi dùng máy chủ self-host cùng “Dùng proxy cố định của hệ thống” hoặc “Thiết lập thủ công”, v1.7.10 có thể không phân giải được địa chỉ signaling server trước khi đăng nhập.

1. Nhấn “Kết nối lại”. Nếu vẫn ngoại tuyến, hãy [xuất nhật ký chẩn đoán](#feedback) và xem `host/minirtc.log` trong khoảng từ lúc lưu cài đặt đến lúc kết nối lại thủ công. Nếu không có host nền riêng, xem `minirtc.log` ở thư mục gốc của tệp ZIP.
2. Nếu khi kết nối lại chỉ thấy `Websocket transport is unavailable`, hãy tìm ngược lên dòng `Invalid signaling server address` ghi lúc lưu cài đặt. Nếu có lỗi địa chỉ này, trước tiên hãy kiểm tra tên máy chủ và cổng của máy chủ self-host. Nếu cả hai đều đúng, có thể bạn đã gặp lỗi đã biết của v1.7.10. Hãy vào **☰ → Giới thiệu → Kiểm tra cập nhật** để xem đã có phiên bản chứa bản sửa này chưa.
3. **Chọn “Không dùng proxy” rồi lưu sẽ xóa địa chỉ proxy thủ công, tên người dùng và mật khẩu proxy đã lưu.** Chỉ tạm tắt proxy để so sánh (lưu rồi kết nối lại) khi mạng cho phép kết nối trực tiếp và bạn có thể nhập lại các thông tin này. Thử xong, hãy khôi phục cài đặt ban đầu.

</details>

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

Cả hai giá trị đều có đơn vị bps, lần lượt điều khiển ước tính khởi đầu của cơ chế kiểm soát tắc nghẽn ở bên gửi nội dung đa phương tiện native trên máy này cho đường P2P / IP trực tiếp và TURN relay. Kết nối trực tiếp mặc định bắt đầu từ 2,5 Mbps, relay mặc định bắt đầu từ 1,5 Mbps, phạm vi cho phép là 300000–20000000 bps. Khi nâng cấp, giá trị hợp lệ đã có được giữ nguyên; giá trị thiếu hoặc không hợp lệ dùng mặc định tương ứng và được ghi bổ sung vào tệp cấu hình khi khởi động. Nếu một giá trị đã nhập không hợp lệ, cuối cửa sổ chính hiện một thông báo có thể đóng, nêu tùy chọn bị ảnh hưởng và giá trị mặc định của nó; bạn vẫn kết nối tới thiết bị được khi thông báo đang hiển thị. Sau kết nối vẫn điều chỉnh động theo phản hồi mạng, ngân sách băng thông DeskHub tiếp tục có hiệu lực. Khi xem hình ảnh từ xa, nên sửa cấu hình máy được điều khiển đang gửi hình ảnh. Kết nối trình duyệt dùng cơ chế điều khiển băng thông riêng, không chịu ảnh hưởng của hai tùy chọn này.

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

Ứng dụng kiểm tra phiên bản sau khi khởi động, hiển thị thông báo khi có phiên bản mới. Bạn cũng có thể mở **☰ → Giới thiệu → Kiểm tra cập nhật** để kiểm tra thủ công, nhấn **Nhật ký cập nhật** để xem ghi chú. Trước khi cài thủ công, hãy lưu công việc và chờ truyền tệp hoàn tất.

Bản cài đặt trên máy tính hỗ trợ cập nhật trong ứng dụng mặc định bật **Tự động tải bản cập nhật**; bạn có thể tắt rồi lưu trong **☰ → Cài đặt → Chung → Khởi động và chạy nền**. Nhấn vào tiến độ tải ở góc dưới bên phải cửa sổ chính để xem chi tiết bản cập nhật. Sau khi gói cài đặt qua kiểm tra, chọn **Cài phiên bản mới** ở góc dưới bên phải để mở cửa sổ xác nhận cài đặt. Trên macOS, bạn chỉ cần xác nhận trong CrossDesk; cập nhật trong ứng dụng không hỏi mật khẩu quản trị viên. Trên Linux, hãy tự xác nhận cài đặt và cấp quyền theo lời nhắc của hệ thống.

Chỉ Windows có thể bật **Tự cài bản cập nhật khi rảnh**; tùy chọn này mặc định tắt. Khi bật, CrossDesk chỉ thử cài sau khi máy rảnh liên tục 5 phút và vẫn cần hệ thống cấp quyền. Xem hành vi cụ thể và cách xử lý lỗi trong [hướng dẫn cập nhật](UPDATER.md).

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

<a id="wake-mobile"></a>

### Đánh thức từ điện thoại hoặc máy tính bảng

Trên Android, iOS và HarmonyOS, mở **Kết nối gần đây → thẻ thiết bị (…) → Bật máy từ xa**. Điện thoại phải ở cùng mạng Wi-Fi với máy cần đánh thức. Nhập địa chỉ MAC và IPv4 của card mạng trên máy đó, để trống ID trung gian rồi nhấn **Bật máy từ xa**. Giữ ứng dụng ở phía trước trong lúc chờ. Xóa bản ghi kết nối cũng xóa cấu hình này.

Bản này của CrossDesk trên máy tính chưa tự gửi địa chỉ card mạng cho điện thoại và chưa làm máy trung gian cho điện thoại, nên hãy điền địa chỉ thủ công. Muốn đánh thức từ mạng khác, hãy dùng CrossDesk trên máy tính như phần trên. iPhone và iPad cần cho phép truy cập mạng nội bộ, và ứng dụng phải được ký kèm [quyền multicast của Apple](https://developer.apple.com/documentation/technotes/tn3179-understanding-local-network-privacy).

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

Kéo nút nổi rồi thả tay, nút sẽ bám vào cạnh gần hơn. Lần kết nối sau, CrossDesk khôi phục cạnh neo, độ cao tương đối và lựa chọn tắt tiếng lần trước.

Khi bật **Chỉ xem**, nếu máy tính từ xa cung cấp vị trí con trỏ, bạn sẽ thấy chuột di chuyển trên màn hình hiện tại. Khi thu phóng hoặc kéo hình ảnh, con trỏ vẫn chỉ vào cùng một nội dung. Muốn nhấp vào nội dung từ xa, hãy tắt **Chỉ xem** trước.

| Muốn làm gì | Thao tác |
| --- | --- |
| [Bật máy từ xa](#wake-mobile) | Trong **Kết nối gần đây → thẻ thiết bị (…) → Bật máy từ xa**, nhập hoặc kiểm tra MAC và IPv4 của máy cần đánh thức. |
| Cập nhật mật khẩu đã lưu trên máy này | Trong **Kết nối gần đây**, mở **Thao tác khác (…)** trên thẻ thiết bị, chọn **Sửa mật khẩu kết nối** hoặc **Sửa mật khẩu màn hình khóa**, nhập mật khẩu mới rồi lưu. Thao tác này không đổi mật khẩu của máy tính từ xa. Trên di động, chỉ hỗ trợ tự mở khóa Windows. Với kết nối trực tiếp bằng tên miền, trước tiên cần kết nối thành công và chọn **Lưu mật khẩu** để xác nhận danh tính thiết bị |
| Chỉ xem, không gửi thao tác | Nhấn thẻ kết nối gần đây để kết nối. Muốn chỉ xem, chọn **Chỉ xem** trong **Thao tác khác (…)** ở góc trên bên phải thẻ, hoặc bật công tắc **Chỉ xem** trong “Máy tính từ xa” trước khi kết nối. Trong phiên cũng có thể bật / tắt **Chỉ xem** trong menu nổi. Khi bật, CrossDesk nhả các phím và nút đang giữ, đồng thời tạm dừng gửi bàn phím, con trỏ, cảm ứng và điều khiển game. Chụm hai ngón để thu phóng hình ảnh trên máy này, khi đang phóng to có thể kéo bằng hai ngón để xem chi tiết. |
| Di chuyển chuột hoặc nhấp vào vị trí cụ thể | Chọn **Bàn di chuột** để di chuyển con trỏ như trên touchpad. Chọn **Chạm trực tiếp** để nhấp đúng chỗ bạn chạm, kể cả khi thanh chuột đang hiển thị. |
| Nhấp vào mép màn hình bằng chuột ngoài trên Android | Mặc định dùng tốc độ chuột của hệ thống. Khi toàn màn hình, đưa chuột vào hình ảnh từ xa rồi nhấn **Ctrl+Alt+Enter** để bắt chuột, giúp dễ nhấn nút đóng và thanh tác vụ. Nhấn lần nữa hoặc dùng cử chỉ quay lại để nhả chuột. Nếu muốn tự bắt chuột khi đưa vào hình ảnh, bật **Tự động giữ chuột ở chế độ toàn màn hình** trong **Cài đặt → Điều khiển chuột** |
| Nhấp chính xác vào mục tiêu nhỏ | Hiện **Chuột ảo**. Ở chế độ bàn di chuột, trượt một ngón tay trên hình ảnh để đưa mũi tên tới mục tiêu, rồi nhấn nút trái ảo. |
| Nhấp, kéo và cuộn bằng nút giữa | Chạm nhẹ vào con lăn của chuột ảo để nhấp nút giữa. Giữ con lăn khoảng 350 mili giây rồi di chuyển ngón tay để kéo bằng nút giữa; nhấc ngón tay để kết thúc. Vuốt lên hoặc xuống trực tiếp trên con lăn để cuộn trang |
| Ghim con trỏ, di chuyển màn hình | Trong menu nổi, bật **Ghim con trỏ**, hoặc bật **Ghim con trỏ chuột ảo** trong **Cài đặt phiên → Điều khiển chuột**. Nhấn **Chuột ảo** để mở bảng nút. Khi thu gọn hoặc mở rộng bảng, hình ảnh giữ nguyên vị trí và mức thu phóng hiện tại. Ban đầu màn hình nằm ở giữa. Khi xoay sang ngang ở mức 1× hoặc thu về 1× trong lúc đang xoay ngang, màn hình được căn giữa lại. Bảng nút nằm ở vùng dưới bên phải, mũi tên nằm phía trên bên trái, bên ngoài bảng. Kéo hình ảnh bằng một ngón để đưa mục tiêu tới đầu mũi tên cố định, rồi nhấn nút trái, nút phải hoặc vuốt con lăn. Ở mức gốc hay khi phóng to đều có thể nhắm tới bốn góc màn hình. |
| Để các nút chuột đi theo con trỏ | Trong menu nổi, nhấn **Đi theo con trỏ** cạnh **Ghim con trỏ**, hoặc bật **Nút chuột ảo đi theo con trỏ** trong **Cài đặt phiên → Điều khiển chuột**. Kéo cạnh trên của bảng chuột ảo, con trỏ và bảng nút di chuyển cùng nhau, đầu mũi tên luôn nằm phía trên bên trái bảng. Khi chạm tới mép màn hình hoặc bàn phím mà vẫn tiếp tục kéo, hình ảnh sẽ dịch chuyển để con trỏ nhắm được tới bốn góc màn hình. Dùng được ở mức gốc và khi phóng to. Bật chế độ này sẽ tự tắt **Ghim con trỏ** và ngược lại |
| Đặt riêng các nút chuột | Tắt **Ghim con trỏ** và **Đi theo con trỏ**, rồi kéo cạnh trên của bảng nút để đổi vị trí. Mặc định bảng nằm ở góc dưới bên phải; khi thoát chế độ đi theo con trỏ, bảng trở về vị trí cũ. |
| Đảo chiều cuộn lên xuống | Bật **Đảo chiều cuộn** trong menu nổi hoặc trong **Cài đặt phiên → Điều khiển chuột**. Chuột ngoài, bàn di chuột, con lăn ảo và thao tác cuộn hai ngón ở chế độ chuột đảo chiều ngay. Cuộn ngang và cử chỉ cảm ứng gốc giữ nguyên |
| Viết hoặc vẽ trên máy từ xa bằng bút cảm ứng | Thoát chế độ chơi game rồi viết trực tiếp lên hình ảnh từ xa bằng đầu bút. Máy Windows được điều khiển có hỗ trợ nhập bằng bút gốc sẽ nhận lực nhấn và góc nghiêng; các máy khác xử lý như kéo bằng chuột trái. Không cần bật **Cảm ứng gốc**. |
| Dùng bút cảm ứng để nhấn nút trên Android | Chạm nhẹ đầu bút để nhấp chuột trái. Khi bắt đầu vẽ nét hoặc giữ đầu bút, máy tính hỗ trợ nhập bằng bút gốc sẽ nhận quỹ đạo, lực nhấn và góc nghiêng. Muốn chấm một điểm có lực nhấn trên khung vẽ, giữ yên đầu bút một chút rồi mới nhấc lên. Nếu chạm ngón tay chỉ di chuyển con trỏ, hãy tắt **Cảm ứng gốc** |
| Dùng hai ngón tay thu phóng nội dung trong ứng dụng từ xa | Bật **Cảm ứng gốc**. Các điểm chạm được chuyển cho ứng dụng từ xa xử lý cử chỉ. Khi không ở chế độ chơi game, tắt nó để quay về cử chỉ chuột. |
| Dùng chuột ảo khi chơi game | Trong menu nổi, nhấn **Chuột ảo**. Chế độ chơi game chỉ hỗ trợ thao tác đi theo con trỏ: kéo cạnh trên của bảng để di chuyển con trỏ, vuốt vào vùng trống vẫn xoay được góc nhìn. Nhấn **Ẩn chuột** để ẩn bảng. Chế độ chơi game mặc định ẩn bảng và ghi nhớ riêng lựa chọn ẩn hoặc hiện |
| Chọn một điểm trên bản đồ trong chế độ chơi game | Trên máy được điều khiển có hỗ trợ nhập cảm ứng, mở **Chế độ chơi game** rồi chạm vào điểm đến nằm ngoài các nút điều khiển. Bạn có thể chạm trong lúc đang giữ cần điều hướng và vuốt vào vùng trống để xoay hướng. Bật thêm **Cảm ứng gốc** để kéo hoặc chụm bản đồ. |
| Chọn bố cục chơi game | Lần đầu mở **Chế độ chơi game**, ứng dụng dùng **Bố cục trống**, không hiển thị cần điều hướng hay nút thao tác. Trong menu nổi, nhấn **Chỉnh sửa phím chơi game**, rồi nhấn tên bố cục để chuyển sang bố cục **WASD** có cần điều hướng và bốn nút thao tác. Lần sau ứng dụng khôi phục bố cục dùng gần nhất |
| Thêm hoặc xóa điều khiển chơi game | Trong **Chỉnh sửa phím chơi game**, nhấn **+** để thêm cần điều hướng, phím bàn phím hoặc nút chuột. Mỗi bố cục có tối đa một cần điều hướng; số nút thao tác không có giới hạn cố định. Chạm vào cần điều hướng hoặc nút để chọn, kéo để di chuyển, chụm hoặc mở hai ngón để đổi cỡ. Chạm thêm lần nữa để đổi phím hoặc xóa. Nhấn **⇅** để chuyển vị trí thanh chỉnh sửa, nhấn **✓** để quay lại chơi game |
| Xoay góc nhìn liên tục bằng chuột ngoài trên Android | Khi máy được điều khiển hỗ trợ nhập chuột tương đối, mở **Chế độ chơi game** rồi đưa chuột vào hình ảnh từ xa. Nhấn **Ctrl+Alt+Enter** để bật hoặc tắt việc bắt chuột. Bạn cũng có thể dùng cử chỉ quay lại để nhả chuột, rồi nhấp vào hình ảnh để bắt lại |

Ở chế độ bàn di chuột và chạm trực tiếp, chạm một ngón để nhấp chuột trái, chạm hai lần liên tiếp để nhấp đúp, vuốt để di chuyển con trỏ. Khi kéo tệp, nhấn giữ trên mục tiêu, chờ nút trái được giữ rồi mới di chuyển, nhấc ngón tay để thả. Chạm hai ngón một lần để nhấp chuột phải, hoặc nhấn nút phải ảo. Ở chế độ bàn di chuột, nhấp phải diễn ra tại vị trí con trỏ hiện tại; ở chế độ chạm trực tiếp, nhấp phải diễn ra tại điểm giữa hai ngón. Vuốt hai ngón cùng hướng để cuộn ngang hoặc dọc nội dung từ xa, chụm để thu phóng hình ảnh trên máy này. Khi phóng to, dùng ba ngón để di chuyển; ở mức gốc cũng có thể dùng ba ngón để kéo phần bị bàn phím che ra.

**Tự hiện bàn phím khi chạm vào ô nhập**

Trong **Cài đặt phiên → Bàn phím**, bật **Hiện bàn phím khi chạm vào ô nhập**. Mặc định tắt, có thể đặt cho mọi phiên hoặc chỉ riêng một máy tính.

Khi chạm vào ô văn bản sửa được trên máy từ xa, điện thoại hoặc máy tính bảng mở bộ gõ của hệ thống. Nhấn nút chuyển phía trên bàn phím để dùng bàn phím ảo. Chạm ô nhập khác hoặc chỗ trống thì bàn phím vẫn mở. Sau khi bạn tự thu gọn, lần chạm ô nhập kế tiếp mới mở lại.

Máy được điều khiển chạy Windows, macOS và Linux hỏi thông tin trợ năng của ứng dụng trước. Với trình soạn thảo tự vẽ không xác định được, máy được điều khiển tìm con trỏ văn bản nhấp nháy gần chỗ chạm trong hình ảnh sẵn có, tối đa khoảng 2 giây. Việc nhận diện diễn ra trên máy được điều khiển và chỉ trả về kết quả.

Ô mật khẩu đã nhận ra và vùng chỉ đọc không tự mở bàn phím. Chế độ chỉ xem, chế độ chơi game hoặc khi có bàn phím ngoài cũng vậy. Nếu con trỏ không nhấp nháy, ở xa chỗ chạm, hoặc máy được điều khiển dùng bản cũ, hãy tự mở bàn phím từ menu nổi.

**Tùy chỉnh bàn phím ngoài**

Trên điện thoại hoặc máy tính bảng Android, iOS, iPadOS và HarmonyOS, mở **menu nổi → Ánh xạ phím**, chọn phương án hoặc chỉnh từng phím bổ trợ rồi nhấn **Lưu**. Thiết bị di động mặc định dùng phím gốc và thiết lập chỉ ảnh hưởng tới bàn phím ngoài. Bàn phím trên màn hình, thanh phím tắt và nút chơi game cảm ứng giữ nguyên cài đặt riêng.

**Dùng bàn phím ngoài gõ tiếng Trung trên máy từ xa**

Trên máy Mac hoặc Windows được điều khiển, chọn bộ gõ tiếng Trung, nhấn vào ô văn bản từ xa, dùng bàn phím ngoài gõ Pinyin và chọn từ trên máy từ xa. Bạn có thể mở cùng lúc bàn phím hệ thống của điện thoại hoặc máy tính bảng. Khi nhập bằng bàn phím trên màn hình, việc chọn từ vẫn diễn ra trên máy này và văn bản chỉ được gửi sau khi xác nhận. Nếu máy này còn từ chưa xác nhận, hãy chọn từ hoặc hủy soạn từ trước.

Trên Mac, sao chép và dán mặc định dùng Command+C và Command+V. Nếu quen dùng Ctrl+C và Ctrl+V, hãy vào **Ánh xạ phím** và ánh xạ Ctrl của máy này sang Command. Các tổ hợp phím mà hệ thống giữ lại cũng có thể gửi qua thanh phím tắt của bàn phím trên màn hình.

**Sao chép văn bản giữa điện thoại, máy tính bảng và máy tính**

Trước tiên, hãy bảo đảm **Cài đặt → Chung → Bảo vệ quyền riêng tư → Đồng bộ clipboard** trên máy tính đã bật. Mỗi lần truyền tối đa 128 KiB văn bản UTF-8.

Trên iOS, iPadOS, Android và điện thoại, máy tính bảng HarmonyOS, **Tự động đồng bộ hai chiều văn bản clipboard** mặc định bật và bắt đầu từ lần sao chép đầu tiên sau khi kết nối. Bạn có thể tắt trước khi kết nối trong **Cài đặt → Clipboard**, hoặc sau khi kết nối trong **Menu nổi → Clipboard**. Lần kết nối sau dùng lại lựa chọn của bạn.

- **Sao chép từ điện thoại hoặc máy tính bảng sang Windows**: sao chép văn bản trong ứng dụng khác trước. Quay lại CrossDesk, chọn ô nhập đích trong Windows, rồi nhấn `Ctrl+V` hoặc nhấp chuột phải và chọn dán. Nếu iOS hoặc iPadOS hỏi có cho phép dán không, hãy chọn cho phép. Nếu HarmonyOS hỏi quyền đọc clipboard, hãy cho phép.
- **Sao chép từ Windows sang điện thoại hoặc máy tính bảng**: giữ CrossDesk ở tiền cảnh rồi sao chép văn bản trong Windows. Sau đó chuyển sang ứng dụng trên máy này, nhấn giữ ô nhập và chọn dán.

Đồng bộ sẽ ghi đè clipboard của bên còn lại. Hãy tắt công tắc trước khi sao chép thông tin nhạy cảm như mật khẩu. Khi chạy nền hoặc ở chế độ hình trong hình, CrossDesk không tự đọc hay ghi clipboard của máy này. Khi quay lại tiền cảnh, ứng dụng kiểm tra văn bản mới sao chép trên máy này. Trong lúc **Chỉ xem**, đồng bộ dừng; khi khôi phục điều khiển, đồng bộ tiếp tục từ lần sao chép kế tiếp theo cài đặt đã lưu.

Khi điện thoại hoặc máy tính bảng HarmonyOS chưa có quyền đọc clipboard, văn bản của máy này phải gửi thủ công. Văn bản từ xa vẫn tự ghi vào máy này; muốn ngừng, hãy tắt đồng bộ.

Để **truyền thủ công**, mở **Clipboard** trong menu nổi, nhập văn bản hoặc nhấn **Dán từ máy này**, rồi nhấn **Gửi văn bản**. Chọn cửa sổ đích rồi nhấn **Dán vào máy từ xa** để nhập. Nhấn **Sao chép vào máy này** để ghi văn bản nhận từ máy từ xa vào clipboard của máy này.

Trên điện thoại và máy tính bảng Android, iOS / iPadOS và HarmonyOS, mở **Truyền tệp** trong menu nổi.

- **Gửi tệp** cho phép chọn nhiều tệp trên máy này qua trình chọn tệp của hệ thống, rồi lần lượt gửi tới máy tính.
- **Tệp trên máy từ xa** cho phép duyệt thư mục chính và các ổ đĩa của máy tính. Chạm vào thư mục để mở, chọn các tệp trong cùng một thư mục rồi chạm **Tải xuống**; mỗi lần chọn tối đa 256 tệp. Sau khi tải xong, lưu từng mục trong lịch sử truyền. Trên Android, hãy lưu trước khi ngắt kết nối; trên iOS / iPadOS, bạn cũng có thể chia sẻ tệp từ `Documents/Received`.
- Ở chế độ chỉ xem, bạn không thể chủ động duyệt hoặc truyền tệp. Nếu máy tính không hỗ trợ duyệt từ xa, trên cửa sổ chính CrossDesk của máy tính, nhấn **Đang được điều khiển**, chọn điện thoại hoặc máy tính bảng, rồi nhấn **Gửi tệp**.

Trên điện thoại và máy tính bảng iOS, Android và HarmonyOS, mở **Cài đặt → Cài đặt phiên**, chọn một thiết bị gần đây và bật **Dùng cài đặt riêng cho thiết bị** để thiết bị đó bắt đầu với một bản sao của cài đặt chung. Từ đó, trạng thái tắt tiếng, vị trí nút nổi, công tắc đồng bộ clipboard, thiết lập nhập liệu và hình ảnh chỉ áp dụng cho thiết bị này. Tắt công tắc sẽ xóa cài đặt riêng và quay về cài đặt chung. Thay đổi chất lượng hình ảnh, tốc độ khung hình và chế độ ưu tiên trong phiên được lưu lại sau khi máy được điều khiển xác nhận.

**Cài đặt → Vào chế độ hình trong hình khi chuyển ứng dụng** được bật mặc định cho mọi thiết bị từ xa. Tắt nó để ẩn màn hình từ xa khi bạn rời CrossDesk.

**Cảm ứng gốc** chỉ xuất hiện khi máy được điều khiển báo có hỗ trợ. Trên Windows, cần dùng trên desktop người dùng thông thường có hỗ trợ chèn sự kiện cảm ứng. Trên Linux X11, CrossDesk cần quyền ghi `/dev/uinput` và Xorg phải nhận ra màn hình cảm ứng ảo; trên Wayland, desktop portal cần cấp quyền cảm ứng cho phiên chia sẻ hiện tại. HarmonyOS PC cần quyền chèn sự kiện nhập. Khi kết nối tới macOS, hãy dùng **Bàn di chuột** hoặc **Chạm trực tiếp**.

<a id="ios"></a>

## Ứng dụng iOS / iPadOS native

Ứng dụng iPhone và iPad dùng để điều khiển máy tính từ xa, hiện không thể chia sẻ điện thoại hay máy tính bảng làm màn hình được điều khiển.

1. Cài từ [App Store](https://apps.apple.com/app/id6828859211), yêu cầu hệ thống cụ thể theo trang cửa hàng; bạn cũng có thể dùng Xcode biên dịch và ký theo [hướng dẫn sử dụng và biên dịch iOS](../apps/ios/README.md), mã nguồn hiện nhắm tới iOS 16+.
2. Nhập ID máy từ xa ở trang chủ, nhấn kết nối và nhập mật khẩu; sau khi kết nối thành công có thể kết nối lại từ “Kết nối gần đây”.
3. Khi hình ảnh xuất hiện, dùng chuột ảo để ngắm rồi nhấp, hoặc dùng chế độ **Chạm trực tiếp** để chạm thẳng vào mục tiêu. Xem [điều khiển cảm ứng](#mobile-input).
4. Nhấn biểu tượng nổi để mở menu; có thể chuyển màn hình, hiện bàn phím, điều khiển âm thanh hoặc mở **Truyền tệp**. Tệp nhận nằm trong `Documents/Received` của ứng dụng, có thể xuất bằng nút chia sẻ cạnh trạng thái truyền.

Khi cửa sổ phiên chiếm toàn màn hình iPad, vùng video và vùng chạm tự mở rộng tới mép màn hình, còn các điều khiển nổi vẫn nằm trong vùng an toàn. Khi tỷ lệ khung hình của màn hình từ xa khác với màn hình iPad, hình ảnh giữ viền đen. Khi thu nhỏ cửa sổ, hình ảnh chừa chỗ cho thanh hệ thống và các nút điều khiển cửa sổ.

Khi viết bằng Apple Pencil trên iPad, hình ảnh từ xa bỏ qua chạm bằng ngón tay cho tới khoảng 0,3 giây sau khi nhấc bút. Đặt lòng bàn tay lên màn hình cũng không tạo ra cú nhấp. Khi kết nối tới máy tính Windows hỗ trợ nhập bằng bút gốc, chạm hai lần vào thân bút mặc định gửi `Ctrl+Z` để hoàn tác. Trong **Cài đặt → Apple Pencil → Chạm hai lần vào bút**, bạn có thể chọn **Làm lại**, **Chuyển bút/tẩy** (`E`) hoặc **Không làm gì**. Để gán tổ hợp phím khác, trước tiên tạo phím tắt Windows mới trong **Quản lý phím tắt**, rồi quay lại **Chạm hai lần vào bút** để chọn phím tắt đó.

Trên iPad, khi dùng bàn phím ngoài để điều khiển Windows hoặc Linux, chọn **Ánh xạ phím → Phím tắt quen thuộc**. Khi đó Command+C gửi Ctrl+C, còn Control tương ứng với Win hoặc Super.

Ở chế độ chuột trên iOS, chụm ngón tay để thu phóng và kéo bằng ba ngón để di chuyển khung nhìn khi đang phóng to. Vuốt hai ngón tay để cuộn trong ứng dụng từ xa. Khi thiết bị hỗ trợ hình trong hình và hệ thống cho phép, sau khi nhận khung hình đầu tiên, chuyển sang ứng dụng khác vẫn có thể tiếp tục xem màn hình từ xa trong cửa sổ nhỏ; nhấn cửa sổ nhỏ để quay lại phiên hiện tại. Ứng dụng theo ngôn ngữ hệ thống hoặc ngôn ngữ ứng dụng đặt riêng; xem phạm vi hỗ trợ trong [tài liệu ngôn ngữ](../localization/README.md).

<a id="android"></a>

## Ứng dụng điều khiển Android native

Ứng dụng Android hỗ trợ điện thoại và máy tính bảng arm64 dùng Android 8.0+; có thể tải APK đã ký từ [trang web chính thức](https://www.crossdesk.cn/) hoặc [GitHub Releases](https://github.com/kunkundi/crossdesk/releases) để cài. Để tự biên dịch, xem [hướng dẫn sử dụng và biên dịch Android](../apps/android/README.md).

Để cập nhật, mở **Cài đặt → Giới thiệu CrossDesk → Kiểm tra cập nhật**. Khi có bản mới, nhấn **Tải xuống và cài đặt bản cập nhật** rồi xác nhận theo lời nhắc của Android. Ở lần cập nhật đầu tiên, có thể cần cho phép CrossDesk cài ứng dụng không rõ nguồn gốc trong cài đặt hệ thống, sau đó quay lại và thử lại.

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

<a id="linux-x11-login"></a>

## Điều khiển màn hình đăng nhập X11 của Linux sau khi khởi động

Cả hai gói DEB cho Linux đều hỗ trợ tính năng này. Trên máy được điều khiển, mở **Cài đặt → Tự khởi động cùng hệ thống**, lưu lại và cấp quyền khi hệ thống hỏi. Không cần chạy lệnh hay đặt riêng mật khẩu cho thiết bị đăng nhập. Tắt chính công tắc này rồi lưu sẽ tắt cả tự khởi động trên desktop lẫn điều khiển từ xa trước khi đăng nhập của tài khoản hiện tại.

1. Trên desktop, kiểm tra CrossDesk đã có ID thiết bị, ghi lại ID và mật khẩu kết nối.
2. Sau khi khởi động lại hoặc đăng xuất, kết nối bằng ID và mật khẩu kết nối cũ, rồi tự đăng nhập Linux trên màn hình đăng nhập.
3. Đăng nhập tài khoản đã bật tự khởi động cùng hệ thống và vào desktop X11. Hình ảnh dừng một lát; khi CrossDesk trên desktop khởi động xong, kết nối cũ tự khôi phục hình ảnh và điều khiển. Thao tác nhập trong lúc chuyển bị bỏ.

Khi nâng cấp, nếu chỉ có một tài khoản cục bộ thông thường bật tự khởi động của bản cài đặt, trình cài đặt sẽ tự gắn tài khoản đó. Tài khoản chưa bật vẫn giữ trạng thái tắt. Nếu nhiều tài khoản cùng bật tự khởi động, hãy tắt và lưu trong tài khoản bạn chọn, rồi bật lại và cấp quyền. Tài khoản khác không thể ghi đè tài khoản đã gắn. Muốn đổi tài khoản gắn, hãy tắt tự khởi động trong tài khoản cũ trước.

**Phạm vi hỗ trợ**

- Cần systemd-logind, màn hình đăng nhập X11 của `seat0` trên máy, quyền X11 mà tài khoản màn hình đăng nhập dùng được và XTEST. Trình cài đặt nhận ra LightDM, GDM và SDDM. Desktop của người dùng chọn X11 không có nghĩa màn hình đăng nhập cũng dùng X11.
- Trước khi đăng nhập, ứng dụng dùng lại ID thiết bị, mật khẩu kết nối và giới hạn thiết bị tin cậy của máy chủ hiện tại. Chỉ hỗ trợ kết nối ID, hình ảnh và điều khiển bàn phím, chuột. Tệp, clipboard, âm thanh, chế độ riêng tư và chế độ chỉ kết nối IP trực tiếp không dùng được. Kết nối không được mở khi việc đổi mật khẩu chưa được xác nhận, khi cần thông tin đăng nhập proxy, hoặc khi lúc khởi động không đọc được cấu hình của người dùng (ví dụ thư mục home được mã hóa).
- Sau khi màn hình đăng nhập kết thúc, dịch vụ nền chờ tối đa 30 giây. Đăng nhập tài khoản khác, vào Wayland, quá thời gian, đăng xuất hoặc chuyển phiên lần nữa đều kết thúc kết nối cũ. Hãy chờ CrossDesk trên desktop trực tuyến rồi kết nối lại.
- Kết nối tiếp nối từ màn hình đăng nhập hỗ trợ hình ảnh và bàn phím, chuột, có thể ngắt từng cái hoặc tất cả trong danh sách máy điều khiển trên desktop. Trong lúc tiếp quản, máy này vẫn nhận kết nối ID nhưng tạm thời chưa chủ động kết nối tới thiết bị khác bằng ID được. IP trực tiếp đã bật không bị ảnh hưởng. Khi mọi kết nối ID tiếp nối kết thúc, ứng dụng desktop tự trực tuyến bằng ID cũ và khôi phục đầy đủ tính năng.
- Màn hình đăng nhập không có tùy chọn khóa màn hình. Sau khi vào desktop, nếu đã bật **Khóa màn hình khi ngắt kết nối**, CrossDesk yêu cầu khóa desktop khi máy điều khiển cuối cùng ngắt. Nếu chưa bật, máy điều khiển duy nhất có thể chọn **Khóa máy từ xa** trước khi ngắt. Khi yêu cầu khóa thất bại, kết nối được giữ.
- Khi vào desktop, danh sách màn hình được làm mới, ưu tiên giữ màn hình đã chọn trước khi đăng nhập theo tên đầu ra XRandR. Màn hình đã cắm trước nhưng chỉ bật sau khi đăng nhập cũng chuyển được. Nếu màn hình hiện tại bị ngắt, ứng dụng chuyển sang màn hình khả dụng đầu tiên; nếu không còn màn hình nào, hình ảnh và nhập liệu tạm dừng tới khi có lại. Màn hình cắm thêm sau khi kết nối có thể cần kết nối lại mới dùng được.
- Ở màn hình đăng nhập và trong lúc tiếp quản, nhiều máy điều khiển ID dùng chung màn hình hiện tại. Khi chỉ còn một máy điều khiển ID thì có thể chuyển màn hình tiếp.
- Dịch vụ nền chạy bằng tài khoản đã gắn, giữ danh tính thiết bị và kết nối điều khiển từ xa. Màn hình đăng nhập và desktop tự ghi hình và nhận nhập liệu cho phiên của mình. Tài khoản của trình quản lý hiển thị không nhận được khóa riêng của thiết bị hay mật khẩu kết nối. Dữ liệu tạm lưu trong `/run` và bị xóa khi dịch vụ thoát. Mật khẩu tài khoản Linux không bao giờ được lưu.

**Khi thiết bị đăng nhập ngoại tuyến**

Khi màn hình đăng nhập đang hiện, bạn có thể xem phiên và log qua SSH. Lệnh dưới đây lấy LightDM làm ví dụ; hãy thay `lightdm` bằng tài khoản màn hình đăng nhập thực tế.

```bash
loginctl show-session "$(loginctl show-seat seat0 -p ActiveSession --value)" \
  -p Name -p Class -p Type -p Active -p Remote -p Display
sudo journalctl -u crossdesk-x11-login@lightdm.service -u 'crossdesk-x11-profile@*.service' -b
```

Kiểm tra `Class=greeter`, `Type=x11`, `Active=yes`, `Remote=no`, và `Display` là số hiệu màn hình trên máy (ví dụ `:0`). Hiện chưa hỗ trợ trường hợp không báo số hiệu màn hình, không truy cập được đường dẫn quyền X11 động, màn hình đăng nhập Wayland và màn hình giải mã ổ đĩa trước khi khởi động.

Quản trị viên đã triển khai thiết bị đăng nhập riêng bằng `sudo crossdesk-x11-login lightdm enable` có thể tiếp tục dùng cấu hình cũ. Thiết bị riêng giữ ID và mật khẩu riêng, không bị bản nâng cấp ghi đè. Muốn chuyển sang dùng ID của desktop, trước tiên chạy `sudo crossdesk-x11-login lightdm disable`, rồi bật lại Tự khởi động cùng hệ thống trên desktop.

## Mở khóa Linux khi kết nối

Cập nhật cả hai ứng dụng máy tính. Máy Linux được điều khiển phải có sẵn một phiên GNOME cục bộ do GDM quản lý. Chọn **Nhớ mật khẩu** trên máy điều khiển. Kết nối điều khiển ở chế độ thường tới desktop đang khóa sẽ hỏi mật khẩu tài khoản Linux. Chọn **Tự đăng nhập lần sau** để lưu mật khẩu vào kho thông tin xác thực của hệ thống trên máy điều khiển, sau khi GDM xác thực tài khoản và desktop được mở khóa. Mật khẩu đã lưu chỉ áp dụng cho thiết bị và tài khoản đó.

Kết nối chỉ xem và bản xem trước chạy nền trong DeskHub không kích hoạt mở khóa. Bước xác thực bổ sung, chẳng hạn mã dùng một lần, cần hoàn tất trên màn hình đăng nhập của hệ thống. Tự động mở khóa không áp dụng cho lần đăng nhập đầu tiên sau khi khởi động, desktop ảo và các môi trường desktop khác.

<a id="power-management"></a>

## Quản lý nguồn từ xa

Trong **Kết nối gần đây** trên máy tính, nhấn **…** trên thẻ thiết bị, đưa chuột tới **Quản lý nguồn** rồi chọn **Khởi động lại** hoặc **Tắt máy**. Cũng có thể mở quản lý nguồn từ thẻ thiết bị trong DeskHub. Khi chỉ xem thì không khởi động lại hay tắt máy được. Muốn bật máy đang ngủ, xem [Đánh thức máy](#wake-on-lan).

### Thiết lập lần đầu

1. Tại máy được điều khiển, mở **Cài đặt → Chung → Quản lý nguồn → Quản lý**, bật **Cho phép tắt và khởi động lại từ xa** rồi lưu. Công tắc này mặc định tắt và không bật được khi máy đang bị điều khiển từ xa.
2. Trên máy điều khiển, mở **Quản lý nguồn** của thiết bị đích, chọn **Khởi động lại** hoặc **Tắt máy**. Kiểm tra thiết bị và thao tác, lưu công việc. Trước khi tắt máy, hãy chắc chắn còn cách bật lại.
3. Khi xác nhận, CrossDesk tự dùng mật khẩu kết nối đã lưu. Nếu chưa lưu, không đọc được hoặc mật khẩu sai, hộp thoại hiện ô nhập. Hãy nhập mật khẩu cố định của cách kết nối tương ứng. Mật khẩu tạm thời không dùng được.

Sau khi bật, ai có mật khẩu kết nối cố định hiện tại đều thực hiện được hai thao tác này. Nếu còn bật **Chỉ cho phép thiết bị đáng tin cậy điều khiển**, máy điều khiển cũng phải là [thiết bị đáng tin cậy](#trusted-devices). Muốn thu hồi quyền, tắt công tắc nguồn hoặc đổi mật khẩu cố định tương ứng.

Ứng dụng tự kiểm tra chữ ký của thiết bị và nhớ danh tính máy đích, không cần sao chép thông tin ghép đôi. Bản ghi IP cũ chưa có danh tính thì hãy kết nối trực tiếp một lần bằng mật khẩu cố định. Khi danh tính thay đổi, hãy xác minh máy đích trước, rồi xóa bản ghi cũ và kết nối lại.

Chế độ ID yêu cầu hai bên trực tuyến trên cùng một signaling server có hỗ trợ chuyển tiếp lệnh nguồn. Chế độ IP hoặc tên miền lập một kết nối mã hóa ngắn qua cổng trực tiếp đã bật, không cần ID. Cả hai đều không cần mở phiên điều khiển trước. Máy đích có thể là desktop Windows, Windows do dịch vụ quản lý và desktop Linux cho phép thao tác nguồn không cần tương tác. macOS chưa làm máy đích được.

Trên bản cài đặt Windows, ứng dụng và dịch vụ nền dùng chung công tắc **Cho phép tắt và khởi động lại từ xa**. Khi đã bật [Tự khởi động cùng hệ thống](#windows-service) và dịch vụ trực tuyến, có thể tắt hoặc khởi động lại cả trước khi đăng nhập Windows. Tắt công tắc rồi lưu thì trước và sau đăng nhập đều không gửi được lệnh mới. Thoát từ khay hệ thống sẽ dừng dịch vụ cho tới khi mở lại CrossDesk hoặc bật máy lần sau.

Hãy cập nhật cả ứng dụng lẫn dịch vụ trên máy được điều khiển. Khi lần đầu dùng chế độ do dịch vụ quản lý, quyền cấp cho riêng ứng dụng trước đó không tự mở rộng ra cả máy, cần bật và lưu lại một lần tại máy.

### Xem kết quả và thao tác hàng loạt

**Hệ thống đã nhận** nghĩa là hệ thống đã chấp nhận yêu cầu. Sau lệnh khởi động lại, máy điều khiển phải thấy thiết bị ngoại tuyến 3 lần liên tiếp, rồi trực tuyến 3 lần liên tiếp và khớp danh tính, mới hiện **Thiết bị đã trực tuyến trở lại**. Gián đoạn mạng cũng có thể gây ra chuỗi trạng thái giống vậy. Muốn kết nối lại, hãy tự bắt đầu kết nối.

Việc theo dõi khởi động lại kéo dài tối đa 3 phút. Nếu thiết bị ngoại tuyến quá ngắn hoặc mạng chập chờn, có thể hiện **Hết thời gian theo dõi**. Khi quá thời gian hoặc chưa rõ kết quả, hãy kiểm tra thiết bị trước khi thử lại. Dừng chờ không rút lại được lệnh đã gửi.

Sau khi chọn nhiều thiết bị trong DeskHub, chọn thao tác trong **Thêm → Quản lý nguồn**. Mỗi lô tối đa 32 máy, gửi cùng lúc tối đa 4 máy, xác nhận có hiệu lực 60 giây. Hãy xem danh sách và lý do bỏ qua. Thao tác hàng loạt cần mật khẩu đã lưu. Đóng cửa sổ khi lô đang chạy sẽ dừng các lệnh chưa gửi.

<a id="windows-service"></a>

## Màn hình khóa và đăng nhập Windows

Windows tự chọn cách ghi hình màn hình khả dụng, không cần đặt thủ công. Khi không có màn hình, ứng dụng thử dùng màn hình ảo; nếu không khả dụng, độ phân giải hoặc tốc độ khung hình có thể bị giới hạn.

**CrossDesk Service** (tên dịch vụ `CrossDeskService`) cung cấp báo cáo trạng thái màn hình khóa, đăng nhập, nhập thông tin xác thực và màn hình bảo mật, gửi `Ctrl+Alt+Del` và chuyển tiếp đầu vào bàn phím, chuột.

Bản cài đặt mặc định đăng ký dịch vụ khởi động theo yêu cầu; ứng dụng thử khởi động dịch vụ khi chạy; nếu chưa bật chế độ không giám sát, dịch vụ tự thoát khi máy này không còn tiến trình ứng dụng CrossDesk. Bản portable có thể cài dịch vụ trong hộp thoại nhắc hoặc “Cài đặt → Dịch vụ điều khiển khi khóa màn hình”, cần quyền quản trị viên.

Sau khi bật **Tự khởi động cùng hệ thống** trong bản cài đặt Windows, bạn có thể kết nối trước đăng nhập theo chế độ kết nối đang chọn; sau đăng nhập, ứng dụng tự khởi động vào khay hệ thống, kết nối hiện có được giữ. Lần đầu bật công tắc này, ứng dụng chưa gắn vào dịch vụ nền sẽ chuyển ID của nó sang dịch vụ và kết thúc phiên CrossDesk hiện tại, nên khi đang có phiên kết nối bằng ID, dòng dưới nhóm “Khởi động và chạy nền” nói rõ không bật được lúc này. Tắt công tắc này sẽ tắt khởi động không giám sát. **Bật daemon** dùng để khôi phục sau khi giao diện thoát bất thường, là một tùy chọn khác. Bản portable và bản Debug không cung cấp công tắc tự khởi động không giám sát.

Nếu bản cũ đã bật “Tự khởi động cùng hệ thống”, khi nâng cấp ứng dụng giữ nguyên ID thiết bị, mật khẩu và lịch sử ghép đôi, đồng thời tự bật chế độ không giám sát trước đăng nhập. Nếu thông tin xác thực cũ cần chuyển đổi, ứng dụng sẽ hoàn tất ở lần chạy tiếp theo. Thiết lập đã tắt rõ ràng chế độ không giám sát trong bản mới được ưu tiên.

Lần đầu bật chế độ không giám sát chỉ dùng IP trực tiếp thì không cần lấy ID thiết bị. Khi kết nối bằng ID, cần có ID hợp lệ của máy này trước.

### Mở khóa Windows khi kết nối

Máy điều khiển có thể là ứng dụng máy tính, Android, iOS / iPadOS hoặc điện thoại, máy tính bảng HarmonyOS. Hãy cập nhật cả hai bên lên phiên bản hỗ trợ tính năng này; máy Windows được điều khiển dùng bộ cài khớp với kiến trúc hệ thống. Chọn **Lưu mật khẩu** khi kết nối từ máy điều khiển. Nếu desktop Windows đang khóa, cửa sổ điều khiển sẽ hỏi mật khẩu tài khoản Windows từ xa. Nếu máy được điều khiển đã đặt mã PIN Windows Hello, nhấn **Dùng PIN trên màn hình đăng nhập Windows**, rồi nhập PIN trên màn hình đăng nhập của máy từ xa. Nếu màn hình đó đang hiện ô mật khẩu, trước tiên chọn **PIN** trong **Tùy chọn đăng nhập** (Sign-in options).

Chọn **Tự đăng nhập lần sau** để lưu mật khẩu vào kho thông tin xác thực của hệ thống trên máy điều khiển sau khi Windows chấp nhận mật khẩu. Các lần kết nối ở chế độ thường sau đó có thể tự mở khóa cùng thiết bị và cùng tài khoản Windows. Chỉ lưu mật khẩu kết nối CrossDesk thì không lưu mật khẩu Windows. Desktop đã mở khóa, phiên chỉ xem và kết nối chạy nền của DeskHub không hiện lời nhắc này. Chỉ cần ghép đôi khi máy được điều khiển đã bật chính sách chỉ cho phép thiết bị đáng tin cậy kết nối.

Trên điện thoại hoặc máy tính bảng, có thể dùng tự mở khóa khi kết nối bằng ID thiết bị hoặc IP trực tiếp. Hãy thao tác khi ứng dụng đang ở phía trước; mật khẩu màn hình khóa được lưu riêng với mật khẩu kết nối. Nếu bạn điền trước mật khẩu màn hình khóa trên thẻ thiết bị nhưng chưa gắn với tài khoản Windows, lần đầu kết nối tới desktop đang khóa cần chạm **Mở khóa** để xác nhận. Ứng dụng chỉ tự dùng mật khẩu này sau khi bạn chọn **Tự đăng nhập lần sau** và Windows xác minh thành công. Khi đổi máy được điều khiển hoặc tài khoản Windows, cần xác nhận lại mật khẩu. Nếu Windows từ chối mật khẩu đã lưu, ứng dụng di động sẽ xóa mật khẩu màn hình khóa đó; lần này hãy tự mở khóa trên màn hình đăng nhập của máy từ xa. Xóa một mục kết nối gần đây cũng xóa mật khẩu màn hình khóa tương ứng.

Nếu tài khoản Windows cục bộ thật sự chưa đặt mật khẩu, trong hộp thoại mở khóa hãy chọn **Tài khoản này chưa đặt mật khẩu**, rồi nhấn **Mở khóa**. Để tự thử ở lần kết nối sau, chọn thêm **Tự đăng nhập lần sau**. Bạn cũng có thể chọn trước tùy chọn này bằng cách mở **Thao tác khác (…) trên thẻ thiết bị → Sửa mật khẩu màn hình khóa** trong **Kết nối đi** của ứng dụng máy tính hoặc **Kết nối gần đây** của ứng dụng di động. Lần đầu kết nối tới desktop đang khóa vẫn cần xác nhận. Lựa chọn này chỉ được ghi nhớ sau khi Windows xác minh thành công. Nếu Windows hiện nút **Đăng nhập** (Sign in), hãy nhấn xác nhận trên màn hình của máy từ xa. Tùy chọn này không thay đổi mật khẩu Windows hay mật khẩu kết nối CrossDesk.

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

Khi dùng ID thiết bị, kết nối được thiết lập trước khi đăng nhập do host nền duy trì, nên bạn có thể đăng nhập và tiếp tục thao tác trong cùng một lần điều khiển từ xa. Khi ứng dụng máy tính đã sẵn sàng, kết nối mới dùng cùng ID và mật khẩu, và ứng dụng máy tính trực tiếp gửi nhận hình ảnh, âm thanh, clipboard và tệp. Sau khi tắt tự khởi động cùng hệ thống, mở ứng dụng máy tính thủ công vẫn dùng được danh tính thiết bị ban đầu.

Các kết nối đến được lưu trong lịch sử kết nối gần đây của người dùng Windows hiện tại. Kết nối được thiết lập trước khi đăng nhập, nếu vẫn còn khi ứng dụng máy tính khởi động, sẽ được ghi theo thời điểm bắt đầu thực tế.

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

Bạn có thể tự triển khai dịch vụ signaling và TURN relay, rồi nhập thông tin kết nối trong **☰ → Cài đặt → Chung → Signaling server** của ứng dụng máy tính. Máy điều khiển và máy được điều khiển đều cần bật cùng bộ cấu hình.

- [Hướng dẫn self-host](SELF_HOSTING.md): cách triển khai Compose hiện tại, cài đặt ứng dụng, tin cậy chứng chỉ và khắc phục sự cố.
- [CrossDesk Server](https://github.com/kunkundi/crossdesk-server): mã nguồn máy chủ và cấu hình phát hành.
- [CrossDesk Web Client](https://github.com/kunkundi/crossdesk-web-client): mã nguồn trình duyệt và tài liệu self-host.
