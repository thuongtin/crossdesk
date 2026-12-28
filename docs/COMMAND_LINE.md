# Dòng lệnh của máy được điều khiển và giới hạn theo nền tảng

[Về mục lục tài liệu](README.md)

Tài liệu này mô tả những thao tác chạy được ngay trên máy tính được điều khiển, theo mã nguồn hiện tại. Muốn kết nối tới máy tính khác từ terminal, hãy dùng [máy điều khiển crossdesk-cli](../apps/cli/README.md).

| Việc cần làm | Dòng lệnh Windows và Linux | macOS | Console headless trên Linux |
| --- | --- | --- | --- |
| Đổi mật khẩu kết nối ID | `--device-set-password`, đọc mật khẩu mới từ đầu vào chuẩn | Trong cửa sổ chính, ở “Màn hình máy này”, nhấn nút bút chì cạnh mật khẩu | Dùng `password` để nhập thủ công, hoặc `random` để tạo ngẫu nhiên |
| Chuyển sang máy chủ signaling tự dựng | `--device-set-server` | Mở **Cài đặt → Chung → Signaling server** | Nhập `server list` để xem danh sách, dùng `server use` để chuyển |
| Đổi cách relay của kết nối ID | `--device-set-turn` | Đổi trong nhóm Kết nối mạng ở **Cài đặt → Chung** | `settings set turn <off\|auto\|udp\|tcp\|relay>` |
| Xem ID thiết bị và trạng thái trực tuyến | `--device-status` | Xem trong cửa sổ chính | `status` |
| Kiểm tra dịch vụ Windows bằng script | Chỉ có trên Windows: chạy `crossdesk_service.exe --ping` hoặc `--status`, đọc JSON từ đầu ra chuẩn | Không áp dụng | Không áp dụng |

<a id="device-management"></a>

## Quản lý thiết bị được điều khiển trên Windows và Linux

Chạy lệnh `--device-*` trên máy tính được điều khiển. Hai nền tảng dùng cùng tham số, định dạng JSON và mã thoát. Lệnh chỉ quản lý **kết nối ID**: không đổi mật khẩu kết nối IP trực tiếp, không bật chế độ không giám sát và không đổi chính sách chỉ kết nối IP trực tiếp.

- Windows dùng `CrossDesk.exe` trong cùng thư mục cài đặt. Bản Release cài đặt cần PowerShell quyền quản trị; bản portable dùng tài khoản Windows đang chạy ứng dụng.
- Linux dùng người dùng hệ thống đang chạy ứng dụng và cùng tệp thực thi `crossdesk`. Chạy lệnh thẳng trong shell, không cần `--headless`, `DISPLAY` hay phiên Wayland. Nếu console headless đang chạy, hãy chạy lệnh từ một terminal khác.

| Lệnh | Tác dụng | Thời điểm có hiệu lực |
| --- | --- | --- |
| `--device-help` | Chỉ đọc, liệt kê lệnh và mã lỗi | Ngay lập tức |
| `--device-status` | Chỉ đọc, xem ID thiết bị máy này, trạng thái trực tuyến, máy chủ hiện tại, chế độ relay và có yêu cầu đổi mật khẩu đang chờ xác nhận hay không. Không trả về mật khẩu | Ngay lập tức |
| `--device-set-password` | Đọc 6 chữ cái tiếng Anh hoặc chữ số ở dòng đầu tiên của đầu vào chuẩn. Chỉ nhận qua pipe hoặc tệp, không nhận mật khẩu trên dòng lệnh | Trả về 0 sau khi máy chủ xác nhận và máy này lưu thành công; ứng dụng đang chạy sau đó kết nối lại |
| `--device-set-server <host:port[/path]>` | Chuyển sang máy chủ signaling tự dựng, ví dụ `rd.example.com:443/team`. Mỗi máy chủ dùng danh tính thiết bị riêng | Kiểm tra máy chủ đích trước khi chuyển. Kiểm tra thất bại thì giữ cấu hình cũ; thành công thì ứng dụng đang chạy kết nối lại |
| `--device-set-server public` | Quay về máy chủ signaling mặc định | Như trên |
| `--device-set-turn <off\|auto\|udp\|tcp\|relay>` | Lần lượt là tắt relay, tự động, buộc UDP, buộc TCP, chỉ dùng relay do máy chủ cung cấp | Có hiệu lực từ lần kết nối tiếp theo sau khi lưu |

Khi ứng dụng đang chạy, tiến trình máy tính đang giữ danh tính thiết bị, tiến trình headless trên Linux hoặc host nền trên Windows sẽ thực hiện lệnh. Khi đã bật chế độ không giám sát trên Windows, hãy bảo đảm host nền đang chạy. Khi ứng dụng thường đã thoát, lệnh truy vấn đọc trạng thái đã lưu; đổi mật khẩu hoặc chuyển máy chủ sẽ mở kết nối signaling tạm khi cần rồi thoát khi xong. Không cần mở cửa sổ hay khởi động lại máy.

Lần triển khai đầu, chọn máy chủ trước rồi mới đặt mật khẩu trên máy chủ đó. Các script mẫu dưới đây dành cho ứng dụng thường đã thoát. Nếu ứng dụng đang chạy, sau khi chuyển máy chủ hãy dùng `--device-status` để xác nhận `online` đã trở lại `true` rồi mới đổi mật khẩu. Nếu đang có phiên từ xa hoặc đang chuyển cấu hình, hãy thử lại sau.

### Ví dụ Bash trên Linux

```bash
set -e
crossdesk --device-status
crossdesk --device-set-server rd.example.com:443/team
crossdesk --device-set-turn relay

# Chương trình triển khai lấy new_password từ kho mật khẩu được bảo vệ. Không bật trace lệnh.
printf '%s\n' "$new_password" | crossdesk --device-set-password
```

### Ví dụ PowerShell trên Windows

```powershell
$reply = .\CrossDesk.exe --device-status | ConvertFrom-Json -ErrorAction Stop
if (-not $reply.ok) { throw $reply.error }
$reply.data.device_id
$reply.data.online

$reply = .\CrossDesk.exe --device-set-server rd.example.com:443/team | ConvertFrom-Json -ErrorAction Stop
if (-not $reply.ok) { throw $reply.error }

$reply = .\CrossDesk.exe --device-set-turn relay | ConvertFrom-Json -ErrorAction Stop
if (-not $reply.ok) { throw $reply.error }

# Chương trình triển khai lấy $newPassword từ kho mật khẩu được bảo vệ. Không ghi mật khẩu vào script hay nhật ký.
$reply = $newPassword | .\CrossDesk.exe --device-set-password | ConvertFrom-Json -ErrorAction Stop
if (-not $reply.ok) { throw $reply.error }
```

### JSON và mã thoát

Mỗi lần gọi chỉ ghi một dòng JSON ra đầu ra chuẩn. `code` trùng với mã thoát của tiến trình; khi thành công `error` là `null`, khi thất bại `data` là `null`. Ví dụ, truy vấn một thiết bị đã thoát có thể cho kết quả sau.

```json
{"ok":true,"code":0,"error":null,"data":{"device_id":"012345678","online":false,"mode":"stopped","shared":false,"ip_only":false,"password_pending":false,"server":"public","self_hosted":false,"turn":"auto"}}
```

`device_id` là chuỗi, để trống khi chưa đăng ký. `mode` là `desktop`, `headless` (tiến trình headless trên Linux), `service` (host nền trên Windows hoặc [dịch vụ màn hình đăng nhập X11 trên Linux](USER_GUIDE.md#linux-x11-login)) hoặc `stopped`. `shared` cho biết có dùng danh tính dùng chung của máy Windows hay không; trên Linux luôn là `false`. `online` cho biết đã kết nối máy chủ signaling. `server` là `public` khi dùng máy chủ signaling mặc định. Các lệnh cũ `--service-*` và `--unattended-*` giữ nguyên đầu ra và mã thoát như trước.

| Mã thoát | `error` | Ý nghĩa |
| --- | --- | --- |
| 0 | `null` | Thành công |
| 1 | `internal_error` | Lỗi nội bộ |
| 2 | `invalid_argument` | Tham số, địa chỉ máy chủ, chế độ relay hoặc mật khẩu nhập vào không hợp lệ |
| 3 | `access_denied` | Không đủ quyền, hoặc chương trình đang chạy không khớp bản cài hiện tại |
| 4 | `busy` | Đang có phiên, lệnh khác hoặc thao tác bảo trì |
| 5 | `offline` | Không mở được kết nối hoặc không gửi được yêu cầu |
| 6 | `rejected` | Máy chủ từ chối yêu cầu |
| 7 | `timeout` | Hết thời gian chờ, kết quả thao tác có thể chưa xác định |
| 8 | `storage_error` | Không đọc hoặc lưu được cấu hình hay danh tính |
| 9 | `confirmation_required` | Danh tính trên máy chủ tự dựng kiểu cũ cần được xác nhận quyền sở hữu trong ứng dụng máy tính |
| 10 | `ip_only` | Ở chế độ chỉ kết nối IP trực tiếp thì không đổi được cài đặt kết nối ID |
| 11 | `tls_error` | Xác minh chứng chỉ máy chủ thất bại |
| 12 | `recovery_required` | Lần đổi mật khẩu trước chưa xong; hãy để ứng dụng kết nối tới máy chủ cũ và hoàn tất khôi phục trước |
| 13 | `host_unavailable` | Không liên lạc được ứng dụng đang chạy hoặc host nền; hãy kiểm tra phiên bản và trạng thái dịch vụ |

Khi đổi mật khẩu bị quá hạn hoặc mất liên lạc với host, hãy kiểm tra `password_pending` và chờ khôi phục trước. Tránh gửi lại ngay. Tham số truy vấn trong địa chỉ máy chủ không xuất hiện trong kết quả trả về.

## Linux Wayland: chế độ tương thích nhập văn bản GTK

Nếu văn bản (ví dụ tiếng Trung) gửi từ bàn phím hệ thống của Android không vào được ô nhập GTK trên GNOME Wayland, hãy thoát ứng dụng trên máy được điều khiển rồi khởi động lại bằng `CROSSDESK_WAYLAND_GTK_TEXT_INPUT=1 crossdesk`. Chế độ này gửi chuỗi nhập Unicode `Ctrl+Shift+U` qua RemoteDesktop Portal, không đọc hay ghi đè clipboard và cũng không gửi trước một phím ký tự. Chế độ này mặc định tắt; bỏ biến môi trường rồi khởi động lại để quay về cách mặc định.

Ứng dụng đích và bố cục bàn phím hiện tại phải hỗ trợ phím tắt này và cách nhập mã thập lục phân; không bảo đảm dùng được với Qt/KDE. Mỗi lần gửi tối đa 16 KiB văn bản UTF-8. Văn bản dài hơn được nhập lần lượt từng ký tự và sẽ dừng ở ranh giới ký tự khi ngắt kết nối. Hãy nhả hết phím trên máy này và máy từ xa trước khi gửi. Lần đầu dùng, hãy thử trong một ô nhập trống để kiểm tra kết quả.

## Console headless trên Linux

Chế độ headless chỉ hỗ trợ kết nối ID. Nếu máy đã đặt **Chỉ kết nối IP trực tiếp**, chương trình thoát trước khi vào console. Trước tiên hãy chuyển sang **Chỉ kết nối ID** hoặc **ID và IP trực tiếp** trong cài đặt của ứng dụng máy tính. Ở chế độ kép, console headless cũng chỉ xem và đổi mật khẩu kết nối ID; mật khẩu IP trực tiếp do ứng dụng máy tính thông thường quản lý riêng.

Chạy `crossdesk --headless` bằng chính người dùng chạy CrossDesk, hoặc `xmake r crossdesk --headless` nếu khởi động từ thư mục mã nguồn. Chờ console khởi động xong rồi nhập các lệnh trong bảng dưới vào **cùng terminal đó**. Chạy trực tiếp `crossdesk settings set …` không đổi được cài đặt.

| Lệnh console | Tác dụng |
| --- | --- |
| `status` | Xem ID thiết bị, trạng thái trực tuyến và mật khẩu kết nối ID hiện tại |
| `settings show` | Xem cài đặt |
| `server list` / `server status` | Xem danh sách máy chủ, máy chủ hiện tại hoặc trạng thái chuyển đổi; không hiển thị mật khẩu |
| `server use rd.example.com:443/team` / `server use public` | Lưu và chuyển sang máy chủ tự dựng, hoặc quay về dịch vụ công cộng |
| `server reuse <điểm-cuối> <ID-cũ>` / `server new <điểm-cuối> <ID-cũ>` | Theo lời nhắc xác nhận, đăng nhập bằng ID cũ hoặc đăng ký ID mới. Chỉ gửi ID cũ tới điểm cuối đã cấp ID đó |
| `server cancel` | Hủy lần chuyển hiện tại |
| `settings set server_host <địa-chỉ>` | Đặt sẵn địa chỉ máy chủ tự dựng khi đang dùng máy chủ công cộng |
| `settings set server_port <cổng>` | Đặt sẵn cổng khi đang dùng máy chủ công cộng, trong khoảng 1–65535 |
| `settings set self_hosted <on\|off>` | Sau khi điền địa chỉ và cổng, dùng `on` để bật máy chủ tự dựng, `off` để quay về máy chủ công cộng |
| `settings set turn <off\|auto\|udp\|tcp\|relay>` | `relay` chỉ dùng relay do máy chủ cung cấp; `udp`, `tcp` cố định giao thức tương ứng, `auto` cho phép kết nối trực tiếp, `off` tắt relay. Có hiệu lực từ lần kết nối từ xa tiếp theo |
| `password` / `random` | Nhập mật khẩu mới gồm 6 chữ cái tiếng Anh hoặc chữ số, hoặc tạo mật khẩu ngẫu nhiên, rồi gửi lên máy chủ signaling |
| `help` / `quit` | Xem danh sách lệnh hoặc thoát chương trình |

Trước khi đổi cài đặt kết nối, hãy kết thúc phiên từ xa và chờ lần đổi mật khẩu đang chạy hoàn tất. Khi chuyển giữa các máy chủ tự dựng, hãy dùng `server use` để gửi đầy đủ điểm cuối trong một lần. Mật khẩu mới chỉ có hiệu lực sau khi máy chủ xác nhận, sau đó ứng dụng kết nối lại. Khi chạy không tương tác, đầu ra trạng thái ẩn mật khẩu dạng rõ. Ví dụ đầy đủ xem ở [hướng dẫn console headless trên Linux](HEADLESS.md#console-dòng-lệnh).

## Dịch vụ Windows, chế độ không giám sát và bảo trì driver

Mở PowerShell quyền quản trị trong thư mục cài đặt đầy đủ. Khi cài hoặc sửa dịch vụ, hãy giữ `CrossDesk.exe`, `crossdesk_service.exe`, `crossdesk_session_helper.exe` và các DLL đi kèm ở cùng một phiên bản. Các bước triển khai xem ở [Cập nhật dịch vụ Windows khi tự triển khai](USER_GUIDE.md#windows-service-development-update).

### Truy vấn dịch vụ bằng script

`crossdesk_service.exe --ping` kiểm tra dịch vụ có phản hồi hay không, `--status` trả về trạng thái hoạt động. Cả hai đều ghi JSON ra đầu ra chuẩn, và có thể trả về mã thoát 0 ngay cả khi truy vấn dịch vụ thất bại. Script cần kiểm tra trường `ok` trong phản hồi. Ví dụ:

```powershell
$reply = .\crossdesk_service.exe --ping | ConvertFrom-Json -ErrorAction Stop
if ($reply.ok -ne $true) {
    throw "CrossDesk service did not respond or the query failed: $($reply.error)"
}
```

Các lệnh dịch vụ và không giám sát của `CrossDesk.exe` giữ nguyên chuyển hướng riêng của đầu ra chuẩn và đầu ra lỗi chuẩn. Script có thể đọc kết quả qua pipe, hoặc ghi hai luồng ra hai tệp riêng.

`ping` thành công chỉ cho biết dịch vụ trên máy này phản hồi được yêu cầu. Muốn xem trạng thái trực tuyến và thông tin kết nối của máy không giám sát, hãy chạy `.\CrossDesk.exe --unattended-status` trong terminal quyền quản trị. Đầu ra có thể chứa ID thiết bị, chế độ của tiến trình chủ và mật khẩu kết nối dạng rõ, nên tránh ghi vào nhật ký triển khai.

### Lệnh quản trị

Trình cài đặt Windows gọi thẳng `crossdesk_service.exe --install` để đăng ký dịch vụ. Lệnh này dùng cùng quy trình đăng ký với `CrossDesk.exe --service-install`, trả về 0 khi thành công và mã lỗi Windows khi thất bại. Việc đăng ký không khởi động dịch vụ và không đổi tùy chọn tự khởi động cùng máy.

Nếu trình cài đặt báo đăng ký dịch vụ thất bại, hãy ghi lại mã thoát và bước lỗi trong chi tiết cài đặt. Bản cài đặt còn thử ghi kết quả vào `%LOCALAPPDATA%\CrossDesk\logs\crossdesk-service-cli.log` của tài khoản chạy cài đặt. Nếu chương trình đăng ký không khởi động được thì có thể không có nhật ký này.

| Tham số của `CrossDesk.exe` | Tác dụng và điều kiện |
| --- | --- |
| `--service-help` | Hiện trợ giúp cho các tham số quản lý dịch vụ và chế độ không giám sát |
| `--service-ping` / `--service-status` | Xem phản hồi hoặc trạng thái hoạt động của dịch vụ trong terminal; truy vấn bằng script xem ví dụ ở trên |
| `--service-install` / `--service-repair` | Cài dịch vụ, hoặc cập nhật đường dẫn dịch vụ rồi khởi động lại |
| `--service-start` / `--service-stop` | Khởi động hoặc dừng dịch vụ. Dừng hoặc khởi động lại dịch vụ có thể làm gián đoạn kết nối từ xa |
| `--service-uninstall` | Gỡ dịch vụ, giữ lại danh tính của máy |
| `--service-sas` | Yêu cầu dịch vụ gửi chuỗi chú ý bảo mật (Ctrl+Alt+Del) |
| `--install-display-driver` / `--install-audio-driver` | Cài sẵn driver màn hình ảo VDD hoặc cài driver âm thanh VB-CABLE, cần quyền quản trị |
| `--uninstall-display-driver` | Dọn các màn hình ảo do CrossDesk tạo và gói driver VDD do CrossDesk cài khi không còn nơi nào dùng, cần quyền quản trị |
| `--unattended-enable` | Chỉ bản Release đã cài đặt trên Windows hỗ trợ bật chế độ không giám sát khi khởi động, cần quyền quản trị. Lần đầu bật bằng lệnh, hãy thoát ứng dụng thông thường trước; cũng có thể bật **Cài đặt → Tự khởi động cùng hệ thống** ngay trong ứng dụng đang chạy. Khi dùng kết nối ID, cần có ID thiết bị hợp lệ trước |
| `--unattended-disable` | Tắt chế độ không giám sát khi khởi động, giữ lại danh tính của máy, cần quyền quản trị |
| `--purge-unattended-profile` | Xóa danh tính dùng chung của máy và dữ liệu không giám sát trong `%ProgramData%\CrossDeskUnattended` |
| `--purge-local-data` | Xóa dữ liệu máy ở trên, cùng thư mục `CrossDesk` trong AppData Local / Roaming của người dùng chạy lệnh và của SYSTEM |

Cả hai lệnh dọn dẹp đều yêu cầu quản trị viên đóng ứng dụng và gỡ dịch vụ trước. **Kể cả khi chạy `--purge-local-data` từ bản di động, dữ liệu của bản cài đặt trên cùng máy ở các vị trí trên cũng bị xóa; thư mục `data` cạnh chương trình di động vẫn được giữ lại.** Xóa danh tính dùng chung của máy sẽ ảnh hưởng tới ID thiết bị và mật khẩu kết nối về sau. Chi tiết xem ở [hướng dẫn chế độ không giám sát trên Windows](USER_GUIDE.md#điều-khiển-từ-xa-sau-khi-khởi-động-nhưng-chưa-đăng-nhập).

### Đối chiếu cấu hình máy chủ và relay trên Windows

Trước tiên xác định máy này đọc cấu hình từ đâu, rồi kiểm tra các khóa trong `[Settings]`.

| Cách chạy | Nguồn cấu hình |
| --- | --- |
| Bản Release đã cài đặt trên Windows, chưa cấu hình danh tính dùng chung của máy | `%LOCALAPPDATA%\CrossDesk\cache\config.ini` của người dùng hiện tại |
| Bản Release đã cài đặt trên Windows, đã cấu hình danh tính dùng chung của máy | Trường `host_config` trong `%ProgramData%\CrossDeskUnattended\shared-identity.json` chứa nội dung INI. Tiến trình chủ chạy nền dùng nó để tạo `host\config.ini` khi khởi động; ứng dụng máy tính khi kết nối vào sẽ dùng nó để ghi đè cài đặt máy chủ và relay trong bộ nhớ đệm của người dùng |
| Bản di động trên Windows | `data\config.ini` cạnh tệp thực thi |

| Khóa | Ý nghĩa |
| --- | --- |
| `signal_server_host` | Địa chỉ máy chủ signaling tự dựng |
| `signal_server_port` | Cổng máy chủ signaling tự dựng, trong khoảng 1–65535 |
| `enable_self_hosted` | Có bật máy chủ tự dựng hay không, lưu dưới dạng `true` / `false` |
| `turn_mode` | `0` tắt, `1` tự động, `2` buộc relay UDP, `3` buộc relay TCP, `4` chỉ dùng relay do máy chủ cung cấp |

Dữ liệu dùng chung của máy chỉ quản trị viên và SYSTEM truy cập được. Có thể dùng các đường dẫn và khóa trên để kiểm tra cài đặt hiện có. Để đổi hàng loạt, hãy dùng các lệnh quản lý thiết bị ở trên, tránh sửa trực tiếp cấu hình hoặc dữ liệu dùng chung của máy đang được dùng.
