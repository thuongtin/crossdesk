# Dòng lệnh của máy được điều khiển và giới hạn theo nền tảng

[Về mục lục tài liệu](README.md)

Tài liệu này mô tả những thao tác chạy được ngay trên máy tính được điều khiển, theo mã nguồn hiện tại. Muốn kết nối tới máy tính khác từ terminal, hãy dùng [máy điều khiển crossdesk-cli](../apps/cli/README.md).

| Việc cần làm | Windows | macOS | Console headless trên Linux |
| --- | --- | --- | --- |
| Đổi mật khẩu kết nối ID | Không có tham số dòng lệnh. Trong cửa sổ chính, ở “Màn hình máy này”, nhấn nút bút chì cạnh mật khẩu | Giống Windows | Dùng `password` để nhập thủ công, hoặc `random` để tạo ngẫu nhiên |
| Chuyển sang máy chủ signaling tự dựng | Không có tham số dòng lệnh. Mở **Cài đặt → Chung → Signaling server** | Giống Windows | Nhập `server list` để xem danh sách, dùng `server use` để chuyển |
| Đổi cách relay của kết nối ID | Không có tham số dòng lệnh. Đổi trong nhóm Kết nối mạng ở **Cài đặt → Chung** | Giống Windows | `settings set turn <off\|auto\|udp\|tcp\|relay>` |
| Xem ID thiết bị, mật khẩu và trạng thái trực tuyến | Xem trong cửa sổ chính. Khi đã cấu hình chế độ không giám sát, quản trị viên cũng có thể chạy `CrossDesk.exe --unattended-status` | Xem trong cửa sổ chính | `status` |
| Kiểm tra dịch vụ Windows bằng script | `crossdesk_service.exe --ping` hoặc `--status`, đọc JSON từ đầu ra chuẩn | Không áp dụng | Không áp dụng |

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

`ping` thành công chỉ cho biết dịch vụ trên máy này phản hồi được yêu cầu. Muốn xem trạng thái trực tuyến và thông tin kết nối của máy không giám sát, hãy chạy `.\CrossDesk.exe --unattended-status` trong terminal quyền quản trị. Đầu ra có thể chứa ID thiết bị, chế độ của tiến trình chủ và mật khẩu kết nối dạng rõ, nên tránh ghi vào nhật ký triển khai. Các tham số dịch vụ và không giám sát của `CrossDesk.exe` gắn lại đầu ra vào console.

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
| `--install-display-driver` / `--install-audio-driver` | Cài driver màn hình ảo hoặc driver âm thanh VB-CABLE, cần quyền quản trị |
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
| `turn_mode` | `0` tắt, `1` tự động, `2` buộc relay UDP, `3` buộc relay TCP |

Dữ liệu dùng chung của máy chỉ quản trị viên và SYSTEM truy cập được. Có thể dùng các đường dẫn và khóa trên để kiểm tra cài đặt hiện có. Hiện Windows chỉ hỗ trợ đổi các cài đặt này qua giao diện máy tính, chưa có lệnh cấu hình hàng loạt tương ứng.
