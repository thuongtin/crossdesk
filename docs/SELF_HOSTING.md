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

<<<<<<< db5712e7
1. Ngắt các phiên hiện có, nhấn **☰ → Cài đặt** ở góc trên bên phải cửa sổ chính.
2. Cuộn xuống trong danh sách cài đặt, nhấn nút **Chỉnh sửa** ở hàng **Cấu hình máy chủ self-host**.
3. Nhập **Địa chỉ máy chủ**, **Cổng dịch vụ signaling**, nhấn “Xác nhận”. Địa chỉ hỗ trợ tên máy hoặc IP (như `my-server.example.com`), địa chỉ signaling có đường dẫn (như `my-server.example.com/signal-path`) hoặc URL `https://` / `wss://`. Cổng được ghi rõ trong URL được ưu tiên; nếu không, dùng cổng dịch vụ signaling nhập riêng. Mọi kết nối đều dùng WSS; địa chỉ có đường dẫn cần proxy ngược chuyển tiếp đường dẫn đó đến dịch vụ WebSocket signaling, địa chỉ trang web thông thường không thể dùng trực tiếp cho kết nối signaling.
4. Trở về cửa sổ cài đặt, bật công tắc bên phải **Cấu hình máy chủ self-host** rồi nhấn “Lưu”.
5. Cấu hình giống nhau trên máy điều khiển và máy được điều khiển. Chờ cả hai bên hiển thị “Đã kết nối máy chủ”, rồi dùng ID hiện hiển thị trên máy được điều khiển để kết nối.

Địa chỉ và cổng được lưu cùng nhau khi xác nhận cài đặt cuối cùng; nếu định dạng không hợp lệ hoặc lưu thất bại, nội dung nhập được giữ và lỗi được hiển thị.

<p align="center">
  <img src="images/desktop-self-hosted-zh.png" width="720" alt="Cài đặt self-host của ứng dụng Slint hiện tại: địa chỉ máy chủ và cổng signaling" />
</p>

Sau khi chuyển máy chủ, hãy kiểm tra lại ID máy này; danh tính thiết bị gắn với máy chủ, không nên áp dụng trực tiếp ID của dịch vụ cũ.
=======
1. 打开主窗口或 DeskHub 的 **设置 → 常规 → 信令服务器**，点击 **管理 → 添加**。
2. 填写可选名称、服务器地址和信令端口。可以填写域名、IP、带路径的地址或 HTTPS/WSS URL。显式端口优先，例如 `wss://rd.example.com:443/team`。客户端始终通过 WSS 连接，反向代理须将该路径转发到信令服务。
3. 保存条目，回到设置后选中目标，再点外层的 **保存**。只添加条目不会发起连接。取消外层设置会丢弃列表编辑。
4. 控制端和被控端须选用同一服务器。结束远控会话并完成改密后再切换。新服务器认证失败时客户端会尝试恢复原连接。

每个自建服务器单独保存本机身份。切回公共服务器或之前用过的地址时，核对客户端显示的 ID。移除条目会保留凭据和历史，需先切离当前服务器才能移除它。

### 从旧版本升级

旧版自建 ID 没有签发地址。仅当确认提示中的服务器签发了该 ID 时，才选择 **使用旧 ID 登录**。也可以为目标注册新 ID 或取消。若同一地址重建了数据库，服务器拒绝原 ID 后可重试或注册新 ID。新注册成功后，控制端需改用新 ID 和密码。

无人值守设备应在升级前保留本地或备用访问方式，并备份完整的[设备身份](CONNECTIONS.md#backup)。没有交互界面时，可提前在实际注册进程的缓存目录创建仅该账户可读写的 `server-approval` 文件。文件只写一行旧 ID、一个空格和规范化端点，例如 `123456789 rd.example.com:443/team`，不要填写密码。主机名用小写，路径区分大小写。只有两者同时匹配才会消费该文件并尝试登录。Windows 后台主机使用 `%ProgramData%\CrossDeskUnattended\host`，Linux 默认使用 `~/.cache/CrossDesk`。未确认时保留旧凭据并等待选择。
>>>>>>> upstream-v1.7.11-2-20261215

## 3. Cấu hình tin cậy chứng chỉ

Ứng dụng kết nối dịch vụ signaling qua TLS. Chứng chỉ phải bao gồm tên miền / IP đã nhập và được hệ thống ứng dụng tin cậy. Khi dùng chứng chỉ do CA đáng tin cậy cấp, cấu hình chuỗi chứng chỉ theo hướng dẫn máy chủ; khi dùng chứng chỉ tự ký, cần tin cậy chứng chỉ gốc do bạn triển khai.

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
