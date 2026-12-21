# Máy chủ self-host

[Về README](../README.md) · [English](SELF_HOSTING_EN.md)

Dịch vụ signaling và TURN relay của CrossDesk được duy trì trong dự án riêng [CrossDesk Server](https://github.com/kunkundi/crossdesk-server). Trang này trình bày cách triển khai và cách cấu hình ứng dụng hiện tại; hãy dùng các tệp máy chủ đồng bộ trong cùng một Release.

Khi dùng dịch vụ công cộng, bạn không cần tự triển khai. Chỉ làm theo trang này khi cần kết nối thiết bị đến máy chủ riêng. Trước khi nâng cấp lên ứng dụng mới yêu cầu xác thực danh tính thiết bị, hãy cập nhật máy chủ trước, rồi cho cả hai bên dùng cùng địa chỉ và cổng máy chủ.

## 1. Triển khai máy chủ

Các bước sau dành cho máy chủ Linux đã cài Docker Engine và plugin Compose; trước hết xác nhận `docker compose version` hoạt động. Compose hiện dùng mạng máy chủ, chạy riêng dịch vụ signaling và Coturn.

Theo [tài liệu triển khai máy chủ](https://github.com/kunkundi/crossdesk-server#运行服务), tải `compose.yaml` và `env.example` từ [Releases](https://github.com/kunkundi/crossdesk-server/releases) của dự án đó, đặt vào cùng thư mục. Thực hiện trong thư mục này:

```bash
cp env.example .env
```

Dùng trình soạn thảo văn bản sửa `.env`, kiểm tra ít nhất các mục sau, nhập xong rồi mới khởi động. Tham số đầy đủ theo tệp môi trường đi kèm; bạn cũng có thể tham khảo [ví dụ biến môi trường](https://github.com/kunkundi/crossdesk-server/blob/admin-dashboard/.env.example) trong kho máy chủ.

| Cấu hình | Nội dung cần nhập |
| --- | --- |
| `CROSSDESK_IMAGE` | Tag phát hành cố định khớp cấu hình đã tải |
| `EXTERNAL_IP` / `INTERNAL_IP` | IP công cộng / nội bộ thực tế của máy chủ; không dùng trực tiếp địa chỉ ví dụ |
| `CROSSDESK_SERVER_PORT` | Cổng signaling, ví dụ `9099` |
| `COTURN_PORT` | Cổng relay, ví dụ `3478` |
| `MIN_PORT` / `MAX_PORT` | Phạm vi cổng đa phương tiện TURN |
| `COTURN_AUTH_SECRET` | Khóa bí mật dùng chung của dịch vụ signaling và Coturn; không nhập vào ứng dụng |
| `COTURN_STATELESS_NONCE_SECRET` | Khóa bí mật nonce được tạo riêng và lưu bền vững |
| `CROSSDESK_DATA_DIR` / `CROSSDESK_LOG_DIR` | Vị trí lưu bền vững dữ liệu, chứng chỉ và nhật ký |

Tạo riêng hai khóa bí mật bằng `openssl rand -hex 32`. Tường lửa và nhóm bảo mật đám mây cần cho phép cổng signaling TCP, cổng relay TCP/UDP và phạm vi cổng đa phương tiện UDP đã chọn. Xem cấu hình mount container và mạng trong [tệp Compose chính thức](https://github.com/kunkundi/crossdesk-server/blob/admin-dashboard/compose.yaml).

Sau khi lưu cấu hình, kiểm tra và khởi động:

```bash
sudo docker compose config -q
sudo docker compose pull
sudo docker compose up -d
sudo docker compose ps
```

## 2. Cấu hình ứng dụng máy tính

Khi dùng chứng chỉ tự ký, trước hết nhập chứng chỉ gốc trên cả hai bên theo [các bước tin cậy chứng chỉ](#3-cấu-hình-tin-cậy-chứng-chỉ), rồi kiểm tra trạng thái kết nối.

1. Mở **Cài đặt → Chung → Signaling server** trong cửa sổ chính hoặc DeskHub, nhấn **Quản lý → Thêm**.
2. Nhập tên (không bắt buộc), địa chỉ máy chủ và cổng signaling. Có thể nhập tên miền, IP, địa chỉ có đường dẫn hoặc URL HTTPS/WSS. Cổng ghi rõ trong địa chỉ được ưu tiên, ví dụ `wss://rd.example.com:443/team`. Ứng dụng luôn kết nối qua WSS; proxy ngược phải chuyển tiếp đường dẫn đó đến dịch vụ signaling.
3. Lưu mục, quay lại cài đặt và chọn máy chủ đích, rồi nhấn **Lưu** ở cửa sổ cài đặt bên ngoài. Chỉ thêm mục thì chưa kết nối. Hủy cửa sổ cài đặt bên ngoài sẽ bỏ các thay đổi trong danh sách.
4. Máy điều khiển và máy được điều khiển phải chọn cùng một máy chủ. Hãy kết thúc phiên điều khiển từ xa và hoàn tất đổi mật khẩu trước khi chuyển. Nếu xác thực với máy chủ mới thất bại, ứng dụng sẽ thử khôi phục kết nối cũ.

Mỗi máy chủ tự dựng lưu danh tính riêng của máy này. Khi chuyển về máy chủ mặc định hoặc một địa chỉ đã dùng trước đó, hãy kiểm tra ID ứng dụng hiển thị. Xóa một mục vẫn giữ thông tin xác thực và lịch sử; muốn xóa máy chủ đang dùng thì phải chuyển sang máy chủ khác trước.

### Nâng cấp từ phiên bản cũ

ID self-host của phiên bản cũ không ghi địa chỉ máy chủ đã cấp ID. Chỉ chọn **Dùng ID cũ** khi chắc chắn máy chủ trong lời nhắc xác nhận đã cấp ID đó. Bạn cũng có thể đăng ký ID mới cho máy chủ đích hoặc hủy. Nếu cơ sở dữ liệu của cùng một địa chỉ đã được dựng lại, sau khi máy chủ từ chối ID cũ, bạn có thể thử lại hoặc đăng ký ID mới. Sau khi đăng ký mới thành công, máy điều khiển phải dùng ID và mật khẩu mới.

Thiết bị không giám sát nên giữ sẵn một cách truy cập cục bộ hoặc dự phòng trước khi nâng cấp, và sao lưu đầy đủ [danh tính thiết bị](CONNECTIONS.md#backup). Khi không có giao diện tương tác, có thể tạo trước tệp `server-approval` trong thư mục bộ nhớ đệm của tiến trình thực sự đăng ký, chỉ tài khoản đó được đọc và ghi. Tệp chỉ có một dòng gồm ID cũ, một dấu cách và endpoint đã chuẩn hóa, ví dụ `123456789 rd.example.com:443/team`; không ghi mật khẩu. Tên máy viết thường, đường dẫn phân biệt chữ hoa chữ thường. Chỉ khi cả hai cùng khớp, ứng dụng mới dùng tệp này và thử đăng nhập. Tiến trình chủ chạy nền trên Windows dùng `%ProgramData%\CrossDeskUnattended\host`, Linux mặc định dùng `~/.cache/CrossDesk`. Khi chưa xác nhận, ứng dụng giữ thông tin xác thực cũ và chờ lựa chọn.

## 3. Cấu hình tin cậy chứng chỉ

Hệ thống của máy dùng ứng dụng phải tin cậy chứng chỉ TLS của máy chủ signaling. Khi dùng chứng chỉ do CA đáng tin cậy cấp, cấu hình chuỗi chứng chỉ theo hướng dẫn máy chủ. Khi dùng chứng chỉ tự ký, hãy tin cậy chứng chỉ gốc do bạn triển khai trên máy dùng ứng dụng.

Trước khi nâng cấp, hãy kiểm tra tên thay thế của chủ thể (SAN) trong chứng chỉ máy chủ. Nếu ứng dụng nhập tên miền, chứng chỉ cần có tên DNS khớp (`dNSName`). Nếu nhập địa chỉ IPv4 hoặc IPv6, chứng chỉ cần có địa chỉ IP tương ứng (`iPAddress`). Nếu chứng chỉ cũ chỉ ghi địa chỉ máy chủ trong tên chung (CN), hãy cấp lại chứng chỉ có SAN phù hợp trước.

Script tạo chứng chỉ mặc định chỉ ghi `EXTERNAL_IP` vào phạm vi địa chỉ của chứng chỉ, nên trong ứng dụng hãy nhập IP đó. Chuyển sang tên miền cần cấu hình chứng chỉ chứa tên miền đó. Sau khi nâng cấp image hoặc đổi IP trong `.env`, script khởi động vẫn dùng lại chứng chỉ đã có. Nếu iOS từ chối chứng chỉ máy chủ 3650 ngày do script cũ cấp, hãy thay chứng chỉ theo hướng dẫn phía máy chủ và tin cậy chứng chỉ gốc mới trên thiết bị. [Các bước thay chứng chỉ máy chủ](https://github.com/kunkundi/crossdesk-server/blob/HEAD/docs/DEPLOYMENT.md#certificate-rotation)

Tệp chứng chỉ mặc định ở `certs/` trong thư mục dữ liệu máy chủ. Tải `api.crossdesk.cn_root.crt` từ máy chủ của bạn về máy chạy ứng dụng, rồi thực hiện lệnh cho nền tảng tương ứng; không nhập chứng chỉ gốc không rõ nguồn gốc.

**Windows (PowerShell với quyền quản trị viên):**

```powershell
certutil -addstore "Root" "C:\path\to\api.crossdesk.cn_root.crt"
```

**Ubuntu / Debian：**

```bash
sudo cp /path/to/api.crossdesk.cn_root.crt /usr/local/share/ca-certificates/
sudo update-ca-certificates
```

**macOS：**

```bash
sudo security add-trusted-cert -d -r trustRoot \
  -k /Library/Keychains/System.keychain /path/to/api.crossdesk.cn_root.crt
```

Sau khi xong, mở lại ứng dụng. Chứng chỉ tự ký không có nghĩa là không mã hóa, nhưng bắt buộc cấu hình đúng tin cậy chứng chỉ gốc và xác minh tên máy.

## 4. Web và iOS

- **Web:** Cấu hình kết nối signaling riêng theo [dự án ứng dụng Web](https://github.com/kunkundi/crossdesk-web-client). Trình duyệt phải tin cậy chứng chỉ của dịch vụ này; không khắc phục lỗi chứng chỉ bằng cách tắt xác minh TLS.
- **iOS:** Nhập signaling server, cổng signaling và cổng STUN/TURN trong “Cài đặt → Máy chủ”, rồi nhấn “Áp dụng”. Chứng chỉ tự ký cần cài chứng chỉ gốc tương ứng trên thiết bị và bật tin cậy.

## Thứ tự khắc phục sự cố

- **Chưa kết nối máy chủ / lỗi TLS:** Kiểm tra địa chỉ, cổng signaling, thời hạn chứng chỉ, tên máy trong chứng chỉ và tin cậy chứng chỉ gốc trước.
- **Đã kết nối máy chủ nhưng thiết bị ngoại tuyến:** Xác nhận hai bên kết nối cùng dịch vụ, máy được điều khiển vẫn chạy và sao chép lại ID hiện tại.
- **Kết nối P2P thất bại:** Mặc định đã cho phép chuyển sang relay khi cần; có thể bật “Buộc kết nối qua relay” để kiểm tra sự cố kết nối trực tiếp. Kiểm tra trạng thái Coturn, cổng TURN và phạm vi cổng đa phương tiện, đồng thời đối chiếu tương thích phiên bản ứng dụng và máy chủ.
- **Thay đổi cấu hình chưa có hiệu lực:** Chạy lại `sudo docker compose up -d` trong thư mục cấu hình; chỉ khởi động lại container không áp dụng biến môi trường đã thay đổi.

Về thao tác nhật ký, sao lưu và di chuyển, tham khảo [tài liệu bảo trì máy chủ](https://github.com/kunkundi/crossdesk-server).

### Buộc kết nối qua relay và giao thức của máy chủ

Khi tắt “Buộc kết nối qua relay”, ứng dụng giữ các candidate kết nối trực tiếp và chỉ dùng relay làm dự phòng. Khi bật, ứng dụng chỉ dùng relay, nhưng giao thức vẫn theo cấu hình mà máy chủ signaling gửi xuống: chỉ có UDP thì dùng UDP, chỉ có TCP thì dùng TCP, có cả hai thì ưu tiên UDP khả dụng theo độ ưu tiên ICE và chuyển sang TCP khi UDP thất bại. Công tắc này không tự đặt thêm một danh sách giao thức riêng. Khi một đầu để tự động còn đầu kia buộc relay, hai máy vẫn kết nối được qua cặp candidate trực tiếp → relay hoặc relay → relay nếu tới được nhau; đường trực tiếp → trực tiếp hoàn toàn chỉ có khi cả hai đầu cho phép kết nối trực tiếp.

Cấu hình máy tính đã có `turn_mode=2` (chỉ UDP) và `turn_mode=3` (chỉ TCP) giữ nguyên giao thức cũ. Muốn chuyển sang theo máy chủ, hãy tắt rồi bật lại “Buộc kết nối qua relay”, hoặc chọn `settings set turn relay` trong console headless. Lệnh `settings set turn udp` và `settings set turn tcp` của console vẫn cố định được giao thức. Khi bật proxy HTTP cho dữ liệu điều khiển từ xa thì cần TURN/TCP.

Bản sửa để TURN/UDP đi theo định tuyến của hệ thống không tự cấu hình DNS của proxy. Nếu proxy TUIC yêu cầu phân giải tên miền đích của UDP thành IP thật, cần thêm câu trả lời DNS hoặc hosts cục bộ hợp lệ và tuyến UDP tương ứng tới máy chủ; chỉ có ánh xạ fake-IP thì chưa đủ.

Lối vào trên từng nền tảng và phần triển khai dùng chung xem ở [Chính sách relay trên các nền tảng](RELAY_POLICY.md): macOS và HarmonyOS PC dùng lại công tắc của bản máy tính, ứng dụng di động bật trong phần cài đặt, CLI dùng `--force-relay`; trình duyệt web dùng phần triển khai WebRTC riêng.
