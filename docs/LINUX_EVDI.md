# Dùng EVDI trên desktop Linux X11 hiện tại

CrossDesk có thể dùng [EVDI](https://github.com/DisplayLink/evdi) để tạm chuyển desktop X11 hiện tại sang một màn hình ảo. Trong lúc đó **màn hình vật lý của máy tắt tạm thời**, và môi trường desktop có thể xếp lại các cửa sổ. Ứng dụng đang mở vẫn ở trong cùng phiên đăng nhập. Nếu chỉ muốn dùng các độ phân giải có sẵn của màn hình vật lý, đặt `CROSSDESK_EVDI=0` trước khi mở CrossDesk trên máy được điều khiển.

## Chuẩn bị máy được điều khiển

Cần Xorg chạy trên máy, RandR 1.4 trở lên, một provider PRIME dùng được, libevdi 1.14 hoặc bản 1.x mới hơn, và một thiết bị EVDI còn trống. CrossDesk hỗ trợ một màn hình đang bật, đặt ở góc trên bên trái, không phản chiếu, xoay, cuộn hay biến đổi tùy chỉnh. Tính năng này không dùng cho Wayland, XWayland, màn hình chào đăng nhập và phiên XRDP không có provider PRIME.

Gói `.deb` thường và gói có desktop ảo đều khuyến nghị (Recommends) `libevdi1` từ 1.14 trở lên và gợi ý (Suggests) `evdi-dkms`. Trên Ubuntu 24.04, khi đã bật kho Universe và giữ cài đặt mặc định của APT, việc cài bằng APT hoặc cập nhật trong ứng dụng thường cài luôn `libevdi1` và gói `evdi-dkms` mà nó khuyến nghị. Bản phân phối khác có thể cần cài driver riêng. Nếu dùng `dpkg -i` hoặc `--no-install-recommends`, hãy tự kiểm tra các gói phụ thuộc. Không có EVDI thì cách khớp độ phân giải cũ vẫn hoạt động.

Chỉ cần cấu hình màn hình ảo trên máy được điều khiển. Gói cài đặt không sửa tham số khởi động của kernel module. Nếu máy đã có driver DisplayLink, trước hết hãy xem đã có thiết bị trống và tham số module chưa để không ghi đè cấu hình đang dùng. Trên Ubuntu 24.04, các lệnh sau cài header của kernel hiện tại và các gói EVDI:

```bash
sudo apt install "linux-headers-$(uname -r)" evdi-dkms libevdi1
modprobe --showconfig | grep -E '^(options|softdep) evdi '
```

Nếu chưa từng cấu hình EVDI, hãy theo [tài liệu của driver](https://github.com/DisplayLink/evdi/blob/main/module/README.md) để dành sẵn một thiết bị và để driver của card đồ họa thật được nạp trước. Thứ tự nạp dưới đây dành cho máy có cả NVIDIA và AMD; máy khác cần thay bằng driver đồ họa thực tế.

```bash
printf '%s\n' 'options evdi initial_device_count=1' 'softdep evdi pre: nvidia_drm amdgpu' | sudo tee /etc/modprobe.d/crossdesk-evdi.conf
printf '%s\n' evdi | sudo tee /etc/modules-load.d/crossdesk-evdi.conf
```

Nếu Xorg đang chạy đã nhận thiết bị EVDI dành sẵn thì dùng được ngay. Nếu chưa, hãy lưu công việc, khởi động lại máy rồi đăng nhập vào desktop Xorg. Máy bật Secure Boot có thể cần ký module DKMS và đăng ký khóa theo hướng dẫn của bản phân phối. CrossDesk không nạp kernel module hay thêm card đồ họa trong lúc phiên Xorg đang chạy. Việc nối và tháo màn hình ảo chỉ dùng thiết bị đã dành sẵn.

Chạy các lệnh kiểm tra sau trong **đúng phiên đang chạy CrossDesk trên máy được điều khiển**. `DISPLAY` trong SSH hoặc XRDP có thể trỏ tới desktop khác.

```bash
echo "$XDG_SESSION_TYPE $DISPLAY"
cat /sys/devices/evdi/count
ldconfig -p | grep libevdi.so.1
xrandr --listproviders
xrandr --query
```

Cần có ít nhất 1 thiết bị EVDI, người dùng desktop hiện tại có quyền đọc và ghi `/dev/dri/cardN` tương ứng, và Xorg thấy card ảo có `Sink Output`. Card này có thể trùng tên với card khác, nên đừng chỉ dựa vào tên. CrossDesk xác định đầu ra của mình bằng EDID và không thêm timing tùy chỉnh vào màn hình vật lý.

## Tắt màn hình vật lý bằng chế độ riêng tư

Trên máy được điều khiển, mở **Cài đặt → Chế độ riêng tư**, chọn **Tắt màn hình vật lý** rồi lưu. Lần tới khi bật chế độ riêng tư từ thanh công cụ của máy điều khiển, hoặc khi nó tự bật nhờ **Bật chế độ riêng tư khi có kết nối đến**, CrossDesk tạo đầu ra ảo theo độ phân giải desktop hiện tại. Không cần bật **Khớp cửa sổ**. Chế độ mặc định **Màn hình đen** vẫn dùng độc lập được.

Máy điều khiển chỉ báo chế độ riêng tư đã bật khi các đầu ra vật lý đã tắt, đầu ra duy nhất còn bật là màn hình ảo EVDI của CrossDesk, và X11 đã thu được khung hình mới khớp với nó. Nếu EVDI không dùng được, độ phân giải hiện tại không được hỗ trợ hoặc việc chuyển thất bại, đừng cho rằng màn hình tại máy đã được che. Khi đó có thể chọn **Màn hình đen** trên máy được điều khiển rồi thử lại.

Tắt chế độ riêng tư sẽ bật lại màn hình vật lý. Nếu **Khớp cửa sổ** cũng đang dùng màn hình ảo này thì nó vẫn tiếp tục khớp sau khi tắt chế độ riêng tư; hãy chọn một độ phân giải cố định hoặc ngắt máy điều khiển cuối cùng để trở về màn hình vật lý. Nếu cho phép mở khóa tại máy, nhấn phím tắt "Tắt chế độ riêng tư" để bật lại màn hình vật lý. Tổ hợp mặc định là `Ctrl+Alt+Shift+F12`, đổi được trên máy được điều khiển trong phần phím tắt của **Cài đặt**.

## Khớp cửa sổ và khôi phục

1. Hai máy phải dùng bản desktop có hỗ trợ khớp cửa sổ. Trên máy điều khiển, bật **Khớp cửa sổ** trong phần độ phân giải của cài đặt hiển thị, và chỉ giữ một máy điều khiển với một cửa sổ phiên.
2. Thử trước với một kích thước màn hình vật lý không có, ví dụ 1366 × 758. CrossDesk khớp theo chiều rộng và cao logic của vùng hình (không tính thanh tiêu đề), làm tròn về số chẵn. Chế độ tạm dùng khoảng 60 Hz, mỗi cạnh từ 320 đến 4094, và timing phải biểu diễn được trong EDID. Driver và Xorg có thể có giới hạn thấp hơn.
3. Khi chế độ riêng tư đang tắt, lần khớp đầu ưu tiên chế độ có sẵn đúng kích thước. Khi cần kích thước tùy chỉnh, hoặc chế độ riêng tư đang bật và cần đổi kích thước, tiến trình nền bật EVDI trong desktop hiện tại rồi tắt đầu ra vật lý. Các lần đổi sau dùng lại cùng đầu ra. Tiến trình nền cập nhật khung hình EVDI trên một luồng riêng. Máy điều khiển chỉ nhận trả lời thành công khi màn hình ảo đã đưa ra hình đúng kích thước, bố cục RandR đã ổn định và khung hình X11 thu được có đúng kích thước đó.
4. Chế độ riêng tư vẫn do tiến trình nền của nó trên Linux quản lý. Khi nó đang bật, có thể đổi kích thước đầu ra EVDI nhưng không thể chọn chế độ của màn hình vật lý để bật lại màn hình tại máy. Muốn về màn hình vật lý, hãy tắt chế độ riêng tư rồi chọn độ phân giải cố định, hoặc ngắt máy điều khiển cuối cùng.
5. Mất kết nối, ứng dụng thoát bất thường hoặc heartbeat quá hạn đều kích hoạt việc khôi phục. Sau khi tháo màn hình ảo, tiến trình nền kiểm tra lại màn hình chính, độ phân giải, tỉ lệ phóng và kích thước desktop để xử lý trường hợp môi trường desktop sửa bố cục trễ. Việc khôi phục có thể không hoàn tất nếu màn hình cũ đã bị rút, dịch vụ hiển thị đã thoát hoặc driver lỗi. Với nhiều màn hình hoặc khi backend không dùng được, cách khớp cũ vẫn được giữ.

Xem các dòng `X11 resolution matching`, `EVDI:` và `Display resolution:` trong `~/.cache/CrossDesk/logs/crossdesk.log`. `EVDI=true` trong log khả năng chỉ cho biết các điều kiện ban đầu đã đủ; kết quả cuối phải có kích thước đích, `accepted=true`, và `restored=true` sau khi ngắt kết nối. Nếu môi trường desktop đổi về chế độ cũ trong chốc lát sau khi đổi kích thước, tiến trình nền sẽ áp lại kích thước đích. Nếu kích thước đích không giữ được, dòng `kept previous virtual mode` cho biết đã quay về kích thước màn hình ảo dùng được trước đó. Lúc này có thể tạm có viền đen; lần đổi kích thước cửa sổ tiếp theo sẽ thử khớp chính xác lại. Nếu không nối được màn hình ảo hoặc không dùng tiếp được, kết nối hiện tại thôi không thử màn hình ảo nữa. Hãy kiểm tra liên kết PRIME của Xorg, kernel module và quyền truy cập thiết bị DRM.

### Chữ hoặc biểu tượng quá lớn trên GNOME

Sau khi cắm nóng màn hình, GNOME có thể giữ tỉ lệ 2 lần cho ứng dụng X11 dù độ phân giải màn hình ảo đã khớp. Tiến trình nền kiểm tra tỉ lệ màn hình của GNOME và tỉ lệ ứng dụng X11 sau khi chuyển hoặc đổi kích thước. Khi đã xác nhận đầu ra duy nhất đang bật là màn hình ảo của CrossDesk với kích thước đúng, nếu cần, nó dùng cấu hình tạm của Mutter để đưa đầu ra này về 100% rồi kiểm tra lại. Việc này giữ nguyên cỡ chữ người dùng đã chọn và không ghi cấu hình màn hình vĩnh viễn. Không truy cập được giao diện của Mutter thì khớp độ phân giải vẫn hoạt động.

Dòng `applied temporary GNOME UI scale=1` trong log cho biết việc chỉnh đã có hiệu lực. Có thể chạy `xrdb -query | grep Xft.dpi` trong cùng phiên X11 trên máy được điều khiển để xem DPI mà ứng dụng nhận. Với cỡ chữ mặc định, 100% thường ứng với 96 DPI.

## Kiểm tra khi phát triển

```bash
xmake build linux_x11_capture_recovery_test
xvfb-run -a -s "-screen 0 800x600x24" xmake run linux_x11_capture_recovery_test
```
