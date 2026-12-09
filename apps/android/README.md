# CrossDesk Android

[Tải và cài đặt](../../README.md#android) · [Hướng dẫn sử dụng](../../docs/USER_GUIDE.md#android) · [Biên dịch nguồn](#biên-dịch) · [Ký và phát hành](#ký-release)

Đây là ứng dụng điều khiển Android native, sử dụng giao diện Java, JNI và MiniRTC, cùng giao thức signaling, ICE, SRTP và nhập liệu với bản máy tính; không sử dụng WebView. Ứng dụng hỗ trợ điện thoại và máy tính bảng arm64 chạy Android 8.0 (API 26) trở lên. Máy tính, Android, iOS và HarmonyOS dùng chung phiên bản phát hành ứng dụng, nhưng số bản dựng di động độc lập theo từng nền tảng. Chạy `python3 scripts/version.py show client` tại gốc kho để xem hoặc `set client <phiên-bản>` để sửa đồng bộ; xem [quản lý phiên bản thành phần](../../docs/VERSIONING.md).

## Cài đặt và kết nối

Bạn có thể tải APK đã ký từ [trang chủ](https://www.crossdesk.cn/) hoặc [GitHub Releases](https://github.com/kunkundi/crossdesk/releases). Sau khi mở ứng dụng và cấp quyền truy cập mạng, nhập ID 9 chữ số và mật khẩu của máy tính. Nếu tự tạo gói cài đặt, hãy làm theo các bước chuẩn bị bộ công cụ, biên dịch và ký bên dưới.

Khi điện thoại và máy tính thấy nhau trong mạng, bạn cũng có thể dán `IP:cổng` mà máy tính hiển thị vào trang chủ, rồi nhập **Mật khẩu kết nối IP trực tiếp** của máy tính. Trong phiên, mục **Cảm ứng gốc** của menu nổi chuyển cử chỉ nhiều ngón cho máy tính có hỗ trợ nhập liệu cảm ứng. Xem [kết nối IP trực tiếp](../../docs/USER_GUIDE.md#lan-direct) và [các cách điều khiển cảm ứng](../../docs/USER_GUIDE.md#mobile-input).

<<<<<<< origin/mcp
## Chế độ chơi game trên màn hình cảm ứng
=======
## 实体键盘与按键替代

外接键盘连接 Windows 时，Android 16 QPR2（API 36.1）及以上可在远控窗口内直接捕获 Win 和系统允许转发的组合键。长按 Esc 可以退出系统键盘捕获。切到其他应用、仅观看或画中画时，本机恢复处理快捷键。旧版系统或厂商保留的快捷键可通过 CrossDesk 的电脑键盘发送。

远控已连接时，系统返回键或返回手势收起当前打开的悬浮菜单或键盘。没有面板时保持连接。需要断开时，在悬浮菜单中选择「断开连接」并确认。连接建立前仍可用返回取消。

实体 Esc 和鼠标右键会发送到远端。部分设备将它们上报为系统返回键，应用会根据保留的扫描码识别原键。如果设备只上报返回且无法区分原键，会话保持连接，也可用悬浮键盘发送 Esc 或用虚拟鼠标发送右键。

在 **设置 → 实体按键替代** 可独立开启两项，本机保存，默认均关闭：

- **右 Ctrl → 远端 Win**：按住右 Ctrl，再按 `R`、`V` 等相当于远端 `Win+R`、`Win+V`。左 Ctrl 不变；需要使用右 Ctrl 原本的功能时，请关闭该项。
- **Alt+Caps Lock → 远端 Alt+Tab**：先按住同一键盘的左或右 Alt，再点按 Caps Lock。按住 Alt 时可反复点按 Caps Lock 循环选择；长按 Caps Lock 不会连发替代指令。松开 Alt 完成切换。未按 Alt 时，Caps Lock 保留原有输入路径。

这只替换应用在有焦点的前台远程会话中实际收到的实体键事件，不要求无障碍权限，也不能让 Android 或厂商固件保留的原组合键直通。如果系统没有交付替代键本身，映射也不会触发。系统可能在事件到达应用之前就翻转本机 Caps Lock 状态或键盘指示灯，应用不恢复本机状态。画中画、后台和首页不启用替代；系统输入法文字和屏幕快捷键仍可使用。

## 触屏游戏模式
>>>>>>> a427a022

Sau khi kết nối máy được điều khiển, mở “Chế độ chơi game” trong menu nổi của phiên. Cần điều hướng bên trái mặc định ứng với WASD và hỗ trợ di chuyển chéo. Nút thao tác có thể gán phím bàn phím hoặc nút chuột, mặc định là chuột trái, chuột phải, Space và R. Khi kết nối máy Windows, macOS hoặc Linux hỗ trợ nhập chuột tương đối, vuốt vùng trống để xoay hướng liên tục; giữ LMB hoặc RMB rồi kéo để vừa bắn hoặc ngắm vừa xoay. Với máy được điều khiển đời cũ hoặc máy tính HarmonyOS, cần điều hướng và nút thao tác vẫn dùng được; nút chuột nhấp tại vị trí con trỏ hiện tại của ứng dụng.

<<<<<<< origin/mcp
Nhấn biểu tượng bánh răng để vào chế độ sửa, chạm vào nút hoặc cần điều hướng để chọn. Viền vàng và phần trăm đánh dấu điều khiển đang chọn. Kéo một ngón để di chuyển, chụm hoặc mở hai ngón để đổi cỡ từ 50% đến 300%, nhấc một ngón là lưu. Chạm lần nữa vào điều khiển đang chọn để đổi phím, đặt kích thước hoặc xóa nút thao tác. Nhấn “+” để thêm nút thao tác. Trong menu “Bộ bố cục” có thể nhân bản, đặt tên và chuyển bộ bố cục; mỗi bộ có tối đa 12 nút thao tác, máy này lưu được tối đa 12 bộ.
=======
被控端支持触摸输入时，游戏模式下轻点控件外的画面即可选中地图传送点，也可以按住摇杆同时点选。滑动空白区域仍可转向。需要拖动地图或双指缩放时，可同时开启「原生触控」，让游戏直接处理控件外的手势。此时可按住 LMB 或 RMB 拖动转向。

在悬浮菜单中点「退出游戏模式」旁的「编辑游戏按键」，即可在当前画面调整布局。轻点按键或摇杆即可选中。黄色描边和百分比标出当前控件。单指拖动可移动位置，双指捏合或张开可在 50% 至 300% 之间缩放，抬起一指即保存。再点一次选中的控件，可以改键、指定大小或删除动作键。点「+」添加动作键，点「✓」完成编辑并返回游戏。在「布局方案」菜单中可以复制、命名和切换方案，每套最多 12 个动作键，本机可保存 12 套布局。
>>>>>>> a427a022

## Xác thực thiết bị đáng tin cậy

“Cài đặt → Thông tin ghép đôi máy này → Xem fingerprint” cho phép xem fingerprint của máy này và sao chép thông tin ghép đôi. Dán thông tin đó vào “Thiết bị đáng tin cậy → Quản lý → Thêm thiết bị đáng tin cậy” trên máy được điều khiển, đối chiếu fingerprint rồi thêm thiết bị. Sau đó bạn có thể kết nối máy đã bật “Chỉ cho phép thiết bị đáng tin cậy điều khiển”; mật khẩu kết nối vẫn cần được xác minh.

Ứng dụng di động dùng giao thức thách thức–đáp ứng Ed25519 chung. Khóa riêng được mã hóa bằng Android Keystore / AES-GCM và lưu bền vững trong vùng riêng của ứng dụng, không ghi vào bộ nhớ đệm, nhật ký hay thông tin ghép đôi. Khởi động lại, xóa bộ nhớ đệm hoặc đổi máy chủ/ID đăng nhập không làm đổi khóa công khai. Nếu khóa hiện có bị hỏng, không đọc được hoặc bị mất, quá trình khởi tạo sẽ dừng và báo lỗi, không tự thay khóa. Xóa dữ liệu hoặc gỡ rồi cài lại ứng dụng thì cần ghép đôi lại.

## Tính năng hiện tại

<<<<<<< origin/mcp
- Hỗ trợ signaling server WSS chính thức hoặc tự triển khai. Sau khi được cấp quyền, ứng dụng tự đăng ký/đăng nhập danh tính máy này khi trở lại màn hình; trang chủ hiển thị trực tiếp trạng thái kết nối, kết nối lại hoặc lỗi. Khi kết nối máy tính, ứng dụng dùng lại danh tính đó; đổi máy chủ sẽ đăng nhập lại, rút quyền sẽ đóng kết nối. Phiên từ xa đã có ưu tiên duy trì qua PiP hệ thống; khi không có PiP, dịch vụ foreground kèm thông báo kết nối được dùng làm dự phòng. Kết nối signaling rảnh của trang chủ sẽ đóng khi vào nền.
- Hỗ trợ giải mã phần cứng H.265 Main (8 bit 4:2:0) qua MediaCodec; thiết bị có khả năng giải mã phần cứng HEVC sẽ tham gia thương lượng H.265. H.264 và AV1 cũng ưu tiên giải mã phần cứng; khi không dùng được phần cứng, ứng dụng chuyển lần lượt về OpenH264 và dav1d. Đệm giải mã phần cứng được gửi thẳng tới Surface. Luồng hiển thị riêng chuyển đầu ra NV12 phần mềm sang RGBA và chỉ giữ khung chờ mới nhất. Hàng đợi giải mã khung nén chung trước đây của MiniRTC không thay đổi.
- Phát PCM đơn kênh 48 kHz, hỗ trợ tắt tiếng và giới hạn dung lượng hàng đợi âm thanh.
- Hỗ trợ bàn di chuột (touchpad), chế độ chạm trực tiếp và bàn phím/chuột ngoài. Bàn phím ngoài hỗ trợ tổ hợp phím và bàn phím số. Chuột thật có thể giữ nút trái, giữa hoặc phải để kéo và dùng được con lăn ngang lẫn dọc. Chụm hai ngón trên toàn vùng chạm (kể cả viền đen) để thu phóng 1–10 lần quanh điểm chạm. Sau khi phóng, kéo hai ngón để di chuyển ảnh; ở tỷ lệ gốc, vuốt dọc hai ngón điều khiển con lăn. Nhấn một ngón để nhấp, nhấn giữ để nhấp phải, ở chế độ chạm trực tiếp thì nhấn giữ để kéo.
- Sau khi phóng, khi bàn di chuột đưa con trỏ tới gần bốn cạnh màn hình, ảnh sẽ di chuyển theo; di theo đường chéo thì ảnh đi theo cả hai hướng cùng lúc. Giữ nút chuột ảo để kéo cũng được hỗ trợ. Ở tỷ lệ gốc, bàn di chuột vẫn có thể đẩy ảnh ở mép trên và mép dưới. Nhấc tay thì giữ nguyên vị trí hiện tại; chụm về 1 lần hoặc chuyển màn hình sẽ căn giữa lại. Khi di chuyển dọc, phần ảnh còn thấy chiếm ít nhất 20% chiều cao vùng hiển thị; ảnh thấp hơn mức đó thì giữ toàn bộ ảnh.
- Khi bàn phím đang mở, đưa con trỏ tới mép trên của thanh công cụ bàn phím, ảnh từ xa sẽ dịch lên để lộ phần bị che. Tính năng dùng được ở tỷ lệ gốc lẫn khi phóng, và vẫn đi theo khi giữ nút chuột ảo để kéo.
- Sau khi kết nối thành công, phiên tự ẩn thanh trạng thái và thanh điều hướng Android. Vuốt từ mép màn hình để tạm hiện thanh hệ thống; ngắt kết nối sẽ khôi phục. Chia màn hình và PiP dùng bố cục cửa sổ của hệ thống.
- Hiển thị giữ đúng tỷ lệ ngang/dọc và hỗ trợ chuyển giữa nhiều màn hình từ xa. Chất lượng (thấp/trung bình/cao), tốc độ ghi hình (30/60/120/144 fps) và tùy chọn hình ảnh giống iOS: có dò khả năng, xác nhận từ máy tính, quay lại khi lỗi hoặc quá hạn 5 giây và xử lý thứ tự phản hồi khi thao tác liên tiếp.
- “Cài đặt → Hướng màn hình → Khóa hướng ngang sau khi kết nối” mặc định tắt và được lưu trên máy. Khi bật, điện thoại chuyển sang và giữ hướng ngang sau khi kết nối; khi tắt, ứng dụng theo hướng thiết bị. Máy tính bảng và chế độ đa cửa sổ không chịu ảnh hưởng. Thoát phiên sẽ khôi phục hướng trang chủ; quay lại phiên nền sẽ dùng hướng của phiên đó. Logic phát hiện tư thế điện thoại rồi bỏ khóa ngang ban đầu đã được loại bỏ.
- Tham số ban đầu dựa trên khả năng giải mã và kích thước màn hình thường gặp của thiết bị di động: cạnh dài màn hình không quá 1280 pixel mặc định dùng chất lượng thấp (tối đa 720p)/30 fps; các trường hợp khác dùng chất lượng trung bình (tối đa 1080p)/30 fps. Tùy chọn hình ảnh người dùng đã lưu không thay đổi; bạn vẫn có thể chọn thủ công chất lượng cao hoặc tốc độ khung hình cao hơn.
- Trạng thái mạng hiển thị tốc độ gửi/nhận và tỷ lệ mất gói riêng cho video, âm thanh, dữ liệu và tổng, cùng tốc độ khung hình thực được gửi để hiển thị, độ phân giải, độ trễ hình ảnh, RTT đã làm mượt, P2P/TURN và trạng thái SRTP thực tế. Dữ liệu làm mới mỗi giây; phép đo hết hạn hoặc không hợp lệ hiển thị “—”.
- Bóng điều khiển nổi có thể kéo được và menu điều khiển có ba cột. Mặc định ứng dụng dùng bộ gõ hệ thống, giữ gợi ý từ, tự sửa và đọc chính tả; văn bản đã xác nhận được nhập trực tiếp vào máy từ xa. Bàn phím máy tính cố định ở dưới, gồm hai trang “Chữ cái và chữ số / Ký hiệu và phím chức năng”, dùng chung bố cục hai dòng cuối và thích ứng ngang/dọc theo chiều cao bàn phím hệ thống. Nút chuyển, thu gọn và phản hồi xúc giác bàn phím Android được thống nhất.
- Khi ảnh từ xa xuất hiện, chuột ảo 140 × 68 dp mặc định hiện ở góc dưới bên phải. Kéo mép trên của thanh chuột để di chuyển mũi tên ở góc trên bên trái. Chạm vào ảnh từ xa hoặc nhấn nút trái ảo đều nhấp trái tại đầu mũi tên; nhấn nút phải ảo để nhấp phải tại cùng vị trí. Khi con trỏ tới mép màn hình, ảnh sẽ dịch để các nút chuột luôn nhìn thấy được. Có thể “Ẩn chuột” trong menu nổi, mở lại trong cùng phiên sẽ giữ vị trí. Giữ nút trái hoặc phải rồi kéo cùng ngón tay để kéo thả; ra ngoài phạm vi nút vẫn tiếp tục, nhả tay thì kết thúc. Bạn cũng có thể dùng ngón khác di chuyển con trỏ trên ảnh. Các nút tách rời, phẳng và không chữ; con lăn giữa có hình thức 18 × 30 dp, cả ba nút vẫn giữ vùng chạm 44 × 44 dp và được ngăn bằng khoảng trống. Không có bóng, hiệu ứng nổi/lõm hoặc dịch chuyển khi nhấn; chỉ màu sắc thay đổi. Vạch ngang đồng màu chuyển động lặp theo ngón tay lên/xuống và dừng khi nhả. Bạn có thể vuốt dọc vượt phạm vi nút và vẫn điều khiển cuộn từ xa sau khi phóng ảnh. Đổi chế độ, đổi màn hình, vào nền hoặc hủy chạm đều nhả nút. Menu trạng thái bung đủ chiều cao nội dung, chỉ cuộn khi vùng an toàn không đủ chỗ.
- Menu nổi có công tắc “Chế độ riêng tư” trực tiếp, không cần mở trang chi tiết. Nút hiển thị “Đã bật chế độ riêng tư” hoặc “Đã tắt chế độ riêng tư” theo trạng thái máy tính xác nhận, dùng cùng màu cho bật và tắt. Chuyển đổi bình thường không thêm thông báo chữ, chỉ báo khi có bất thường. Khi bật, chuột/phím cục bộ trên máy tính bị chặn như ở bản máy tính. Sau khi khai báo khả năng điều khiển, ứng dụng có thể dùng thiết lập tự bật khi kết nối của máy tính. Quá 5 giây không cập nhật thì không còn hiển thị thành công; lệnh chưa được xác nhận sau 15 giây sẽ báo quá hạn. Duy trì nền và phục hồi PiP dùng cùng trạng thái phiên.
- Khi chưa xác nhận được chế độ riêng tư, ảnh từ xa sẽ cảnh báo rằng người ngồi trước máy có thể thấy thao tác của bạn. Sau khi máy tính báo lỗi và xác nhận lớp che đã tắt, cảnh báo hiển thị “Màn hình chưa được bảo vệ”. Thu gọn cảnh báo rồi vẫn xem được nguyên nhân lỗi trong menu nổi; nhấn nút Chế độ riêng tư để thử lại.
- Thanh điều khiển nổi hỗ trợ chọn/gửi tệp, nhận tệp từ máy tính, xem tiến độ đã xác nhận và lưu tệp nhận được. Ctrl+Alt+Del dùng dịch vụ hệ thống Windows từ xa; nếu dịch vụ chưa bật, ứng dụng sẽ hiển thị gợi ý.
- Danh tính thiết bị và mật khẩu kết nối được chọn lưu đều mã hóa bằng Android Keystore / AES-GCM; lần đầu truy cập mạng cần có sự đồng ý. Khi đổi ứng dụng trong phiên từ xa, ứng dụng tự dùng PiP hệ thống; nếu không khả dụng thì tự duy trì kết nối bằng thông báo.
- Thẻ trang chủ, các mục trạng thái/thông báo/cài đặt ở trên, bảng mật khẩu và trang cài đặt theo nhóm giống iOS. Kết nối gần đây được tách theo máy chủ; nhấn giữ để xóa bản ghi và mật khẩu.
- Trang chủ máy tính bảng hỗ trợ ngang/dọc và chia màn hình, tự thích ứng chiều rộng khả dụng: từ 900 dp, phần kết nối và gần đây nằm cạnh nhau; cửa sổ hẹp hơn thì xếp dọc. Danh sách gần đây có 1–4 cột theo chiều rộng, còn điện thoại ở chiều rộng thông thường vẫn hai cột. Trang chủ rộng tối đa 1200 dp; cài đặt, thông báo và trang đọc tối đa 720 dp. Trong cửa sổ rộng, hộp mật khẩu và quyền riêng tư được căn giữa, giới hạn chiều rộng. Xoay hoặc chỉnh chia màn hình chỉ bố trí lại trang hiện có, giữ nội dung nhập, phần cài đặt đang sửa và phiên hiện tại; trang chủ điện thoại toàn màn hình vẫn giữ hướng dọc.
- Chuyển trang theo cách tương tác của iOS: cài đặt, quyền riêng tư, giới thiệu và thông báo trượt vào từ phải, quay lại trượt ngược và trang nền đi theo nhẹ. Vào/thoát phiên từ xa dùng hiệu ứng mờ dần 0.2 giây, tuân theo công tắc và tốc độ hoạt ảnh của Android.
- Điều khiển chuột và tùy chọn hình ảnh trong cài đặt, cùng chất lượng, tốc độ khung hình và tùy chọn hình ảnh trên thanh nổi, dùng nền lựa chọn trượt trong 0.2 giây. Nhấn liên tiếp sẽ đổi hướng từ vị trí hiện tại; máy tính từ chối hoặc quá hạn thì trượt về mượt mà; hệ thống tắt hoạt ảnh thì chuyển ngay.
- Thông báo dùng chung giao thức signaling với iOS, hỗ trợ huy hiệu chưa đọc, phân trang, kéo làm mới, cập nhật đẩy, chi tiết và liên kết web. Trạng thái đã đọc/xóa lưu trên máy theo máy chủ, danh tính máy này và phiên bản thông báo.
- Sau khi kết nối và nhận thông tin máy từ xa, ứng dụng kiểm phiên bản máy tính theo cùng quy tắc phiên bản/bản vá của iOS. Bản cũ hiện “Khuyến nghị cập nhật”; nhấn “Đã hiểu” để tiếp tục điều khiển. Mỗi kết nối chỉ kiểm/nhắc tối đa một lần; phiên bản thiếu hoặc không hợp lệ được nhắc như bản cũ, lỗi kiểm tra không làm gián đoạn kết nối. Chỉ lấy siêu dữ liệu phiên bản HTTPS công khai, không tải lên danh tính hay phiên bản máy từ xa. Chưa cấp quyền thì không yêu cầu; ngắt hoặc vào nền thì hủy kiểm tra và bỏ phản hồi hết hạn.
- Có tùy chọn lưu ảnh xem trước từ xa, mặc định tắt. Sau khi xác nhận bật, từ kết nối tiếp theo ứng dụng lưu một ảnh 640×360 cho thẻ kết nối gần đây. Bạn có thể xóa ảnh xem trước; tắt tùy chọn hoặc rút quyền sẽ xóa ảnh đã có.
- “Giới thiệu CrossDesk” đồng nhất với iOS về trang phiên bản, giấy phép phần mềm, thành phần nguồn mở và nguồn/hướng dẫn biên dịch, gồm thông báo OpenFEC, chi tiết thành phần và toàn văn giấy phép có thể chọn/sao chép ngoại tuyến. Số phiên bản đọc từ APK hiện tại; quá trình biên dịch ghi phiên bản nền của ứng dụng và MiniRTC.
=======
- 官方或自托管 WSS 信令服务器；授权后进入前台即自动注册或登录本机身份，首页实时显示连接、重连及失败状态。发起桌面连接时复用该身份；切换服务器会重新登录，撤回授权会关闭连接。已有远程会话优先通过系统画中画保持连接，画中画不可用时由带连接通知的前台服务兜底；首页空闲信令在后台关闭。
- 支持通过 MediaCodec 硬件解码 H.265 Main（8 位 4:2:0），设备具备 HEVC 硬解能力时参与 H.265 协商。H.264 和 AV1 也优先使用硬解，硬解不可用时分别回退到 OpenH264 和 dav1d。硬件解码缓冲区直接提交 Surface。软件解码时，显示线程只保留最新待显示帧。支持 YV12 和色彩空间设置的 Surface 直接接收 YUV 数据，其余设备使用 RGBA。MiniRTC 原有的通用压缩帧解码队列保持不变。
- 48 kHz 单声道 PCM 播放，支持静音，音频队列有容量限制。
- 支持相对鼠标（触控板）、绝对位置模式和外接键鼠。外接键盘支持组合键和数字小键盘。实体鼠标可按住左、中、右键拖动，并可使用横向和纵向滚轮。在鼠标模式下，两指同向滑动控制远端纵向或横向滚轮，原始比例和放大后均可用；捏合只缩放本机画面（1–10 倍，可从黑边开始），放大后用三指拖动平移本机画面。单指轻触点击，长按或双指轻点可右击。双指轻点在绝对模式下点击两指中点，在相对模式下点击当前指针位置。绝对模式下按住可拖动。
- 触控指针、虚拟鼠标和外接鼠标会按被控端上报的形态显示文本光标、手形或调整大小箭头。光标已嵌入视频时不再叠加本地指针。本地光标在屏幕上保持固定大小，普通箭头可见高度约为 15 dp。自定义光标按可见部分等比缩放，点击热点随位图对齐。位图尚未到达或无法解码时使用标准形态。
- 初始倍率下，移动光标时画面保持原位。放大后，相对鼠标靠近屏幕四边时画面会跟随平移，沿对角线移动时两个方向可同时跟随。按住虚拟鼠标键拖动也支持跟随。松手保留当前位置，捏合缩回 1 倍或切换显示器时恢复居中。横向和纵向分别判断：该方向有画面被遮住时，光标可以带动画面，直到画面边缘与屏幕边缘贴齐。
- 在「自动平移」模式下，打开键盘会将最近点击的远端位置移到工具栏上方，已经可见时保持原位。捏合结束后按新倍率重新避让，收起键盘会撤销临时上移；手动平移过则保留所选位置。画面放大后，也可以把光标移到工具栏上沿来浏览被遮住的内容，按住虚拟鼠标键拖拽时同样有效。
- 连接成功后，会话自动隐藏 Android 状态栏和导航栏。从屏幕边缘滑动可临时唤出系统栏，断开连接后恢复。分屏和画中画使用系统窗口布局。
- 横竖屏等比例显示、远端多显示器切换。与 iOS 一致的画面质量（低/中/高）、采集帧率（30/60/120/144 fps）、画面偏好；支持能力检测、电脑端确认、失败/5 秒超时回退及连续操作的应答排序。
- 手机全屏会话默认开启“自动旋转屏幕”，随手机方向旋转；关闭后保持横屏。可在会话控制栏即时切换，也可在“设置 → 会话设置 → 屏幕方向”修改。开启设备专属设置后，选择随被控设备保存，否则使用全局默认值。平板和多窗口沿用系统方向。
- 根据常见移动设备解码能力和屏幕尺寸设置起始参数：显示长边不超过 1280 像素时默认低画质（最高 720p）/30 fps，其余默认中画质（最高 1080p）/30 fps。用户保存的画面偏好不变，仍可手动选择高画质或更高帧率。
- 网络状态按视频、音频、数据、合计展示收发速率和丢包率，并显示实际提交帧率、分辨率、画面延时、平滑 RTT、P2P/TURN 和实际 SRTP 状态。每秒刷新，过期或无效测量显示“—”。
- 可拖动的悬浮控制球、三列控制菜单；默认使用系统输入法，保留候选词、纠错和听写，确认文字后直接输入远端。电脑键盘固定底部，分“字母数字 / 符号功能”两页，共用末两行布局，按系统键盘高度适配横竖屏；统一切换、收起按钮和 Android 键盘触感反馈。
- 远端画面出现时，右下角默认显示 140 × 68 dp 的虚拟鼠标。拖动顶边可单独摆放按键面板。在「鼠标控制」中开启「虚拟鼠标按键跟随指针」后，拖动顶边会同时移动指针和面板。相对模式下轻点画面或按虚拟左键，会在箭头尖端左击。绝对模式下轻点画面会点击手指所在位置。按虚拟右键可在同一位置右击。开启按键跟随和画面自动平移后，在放大状态下将指针移到屏幕边缘时，画面可平移到对应边缘，鼠标按键保持在屏幕内。在悬浮菜单中可收起或展开鼠标，松开后同一会话内再展开会保留位置。显隐是独立于相对/绝对鼠标的偏好：会话中的切换与设置页「鼠标控制」里的「虚拟鼠标」使用同一项保存值，断开后重新连接或重启应用都会沿用上次的选择；游戏模式、原生触控、画中画和等待首帧只是临时隐藏，不改变该偏好，升级后默认仍为显示。按住左键或右键后，同一根手指拖动即可拖拽，滑出按键范围仍继续，松开结束；也支持另一指在画面上移动光标。采用无文字的扁平分体按键，中间滚轮外观为 18 × 30 dp，三键均保留 44 × 44 dp 触控范围，通过留白分隔。无阴影、凹凸或按压位移，按压仅变色。等色横条随手指上下循环移动，松手停止；上下滑动可超出按键范围，在画面放大后仍控制远端滚动。切换模式、显示器、进入后台或取消触摸会释放按键。状态菜单按内容高度完整展开，只有安全区域空间不足时才滚动。
- 悬浮菜单提供“隐私屏”直接开关，无需进入详情页；按钮按电脑确认的状态显示“隐私屏已开启”或“隐私屏已关闭”，开启与关闭使用相同配色，正常切换不显示额外文字，仅在异常时显示提示。开启时与桌面端一致屏蔽电脑本地键鼠；声明控制能力后可使用电脑的连接时自动开启设置。状态超过 5 秒未更新时停止显示成功，指令 15 秒未确认时提示超时；后台保活与画中画恢复沿用同一会话状态。
- 隐私保护无法确认时，远控画面会提示现场可能看到你的操作。电脑报告异常并确认遮罩已退出后，提示显示“当前屏幕未受保护”。收起提示后仍可在悬浮菜单查看失败原因，点击隐私屏按钮即可重试。
- 悬浮控制栏支持选择并发送文件、接收电脑端文件、查看确认进度及保存收到的文件。
- 设备身份与选择保存的连接密码使用 Android Keystore / AES-GCM 加密；首次联网需同意。远程会话在切换应用时自动使用系统画中画，不可用时自动使用通知保活。
- 与 iOS 一致的首页卡片、顶部状态/公告/设置入口、密码弹层及分组设置页；最近连接按服务器隔离，长按可删除记录及密码。
- 平板首页支持横竖屏和分屏，按当前可用宽度自动适配：900 dp 起连接与最近连接并排，较窄窗口纵向排列；最近连接随宽度显示 1–4 列，手机常规宽度仍为两列。首页最大宽度为 1200 dp，设置、公告及阅读页最大宽度为 720 dp，宽窗口中的密码和隐私弹窗居中限宽。旋转或调整分屏直接重排现有页面，保留输入、设置编辑和当前会话；手机全屏首页保持竖屏。
- 页面转场沿用 iOS 的交互方式：设置、隐私、关于及公告页面进入时从右滑入，返回时反向滑出，背景页面轻微跟随；进入和退出远程会话使用 0.2 秒淡入淡出。遵循 Android 系统动画开关及速度设置。
- 设置页的鼠标控制、画面偏好，以及悬浮控制栏的画质、帧率和画面偏好使用 0.2 秒的选中底块滑动动画；连续点击从当前位置转向，电脑端拒绝或超时后平滑回退，系统关闭动画时直接切换。
- 通知公告与 iOS 共用信令协议，支持未读角标、分页、下拉刷新、更新推送、详情和网页链接；已读及删除状态按服务器、本机身份和公告版本保存在本机。
- 连接建立并收到对端信息后，按 iOS 相同的版本号及补丁规则检查桌面端版本；旧版本弹出“升级提示”，点击“知道了”继续控制。每次连接最多检查、提醒一次；缺失或无效版本按旧版提醒，检查失败不打断连接。仅获取公共 HTTPS 版本元数据，不上传对端身份或版本；未授权不请求，断开及进入后台取消检查并忽略过期回复。
- 可选保存远程画面预览：默认关闭，经确认开启后，从下一次连接起保存一张 640×360 预览，用于最近连接卡片。支持清除预览，关闭选项或撤回授权会清除已有图片。
- “关于 CrossDesk”对齐 iOS 的版本、软件许可、开源组件及源码与构建说明页面，包含 OpenFEC 告知、组件详情和可离线选择复制的完整许可；版本号读取当前 APK，构建时记录应用与 MiniRTC 的基础版本。
>>>>>>> a427a022

Hiện chưa có chức năng Android được điều khiển hoặc toàn bộ tính năng bổ sung của iOS. Khả năng phần cứng tùy thiết bị và định dạng mã hóa; khi chuyển về phần mềm, độ phân giải hoặc tốc độ khung hình cao có thể tăng điện năng. Bạn có thể giảm chất lượng hoặc tốc độ ghi hình trong menu nổi. Hiện chỉ biên dịch `arm64-v8a`, không hỗ trợ giả lập x86 hoặc thiết bị 32 bit.

## Gợi ý cập nhật máy này

Sau khi được cấp quyền mạng, ứng dụng kiểm tệp phiên bản công khai một lần mỗi khi khởi động hoặc từ nền về, và kiểm lại sau khi kết thúc kết nối từ xa ở foreground. Các lần kích hoạt đồng thời dùng chung yêu cầu đang chạy. Không kiểm định kỳ hoặc tự thử lại; khi lỗi, ứng dụng giữ thông báo bản mới đã phát hiện và chờ lần kích hoạt sau hoặc kiểm thủ công. Vào nền hoặc rút quyền sẽ hủy yêu cầu và bỏ phản hồi hết hạn.

Máy này chỉ đọc `downloads.android-arm64`, dùng lại quy tắc so sánh phiên bản/bản vá của PC. Chỉ đổi ngày biên dịch thì không nhắc nâng cấp; thiếu trường phiên bản nền tảng được coi là kiểm tra thất bại. Khi có bản mới, góc trên phải nút cài đặt ở trang chủ hiện huy hiệu chấm than trắng trên nền đỏ, cùng cỡ và vị trí với huy hiệu thông báo. “Giới thiệu” trong cài đặt hiện “Phiên bản mới” và chấm đỏ; trang “Giới thiệu” hiển thị số mới, liên kết cập nhật trên trang chủ và “Kiểm tra cập nhật”. Chức năng này độc lập với lời nhắc nâng cấp máy tính được điều khiển.

## Biên dịch

Cài trên macOS hoặc Linux:

<<<<<<< origin/mcp
- JDK 17 trở lên (có thể dùng JBR kèm Android Studio).
- Android SDK Platform 36, Build Tools 36.0.0, NDK `28.2.13676358`.
- Xmake **3.1.1 trở lên**, Python 3.9+, Git, CMake và công cụ biên dịch máy chủ.
- setuptools, wheel Python để biên dịch công cụ máy chủ của phụ thuộc.
=======
- JDK 17 或更新版本（可使用 Android Studio 自带 JBR）。
- Android SDK Platform 36.1、Build Tools 36.0.0、NDK `28.2.13676358`。
- Xmake **3.1.1 或更新版本**、Python 3.9+、Git、CMake 和主机编译工具。
- Python 的 setuptools、wheel，用于构建依赖的宿主工具。
>>>>>>> a427a022

Khởi tạo submodule tại gốc kho trước:

```sh
git submodule update --init --recursive
```

Ví dụ dòng lệnh macOS:

```sh
export ANDROID_HOME="$HOME/Library/Android/sdk"
export JAVA_HOME="/Applications/Android Studio.app/Contents/jbr/Contents/Home"
# Dùng Xmake trong PATH (tối thiểu 3.1.1), hoặc chỉ định tệp khác qua XMAKE_BIN.
cd apps/android
./gradlew :app:assembleDebug
```

Bạn cũng có thể mở `apps/android` bằng Android Studio và cài các phiên bản trên trong SDK Manager. IDE có thể ghi vị trí SDK vào `local.properties` đã bỏ qua. Nếu Xmake không nằm trong PATH của IDE, hãy đặt `XMAKE_BIN` trước khi mở IDE.

Đầu ra `app/build/outputs/apk/debug/app-debug.apk`, đã ký bằng khóa debug Android máy này:

```sh
"$ANDROID_HOME/platform-tools/adb" install -r app/build/outputs/apk/debug/app-debug.apk
```

Bản Release dùng `./gradlew :app:assembleRelease`, mặc định xuất APK chưa ký; bạn cần cấu hình chữ ký riêng trước khi phát hành. Debug APK cũng dùng thư viện native Release đã tối ưu để bảo đảm hiệu năng giải mã phần mềm.

Lần biên dịch đầu sẽ tải và biên dịch phụ thuộc từ nguồn, thời gian tùy mạng; các lần sau dùng lại bộ nhớ đệm. Android biên dịch trực tiếp nguồn trong `deps/submodules/minirtc`. Sản phẩm và đệm phụ thuộc ở `.native/`, cấu hình dự án Xmake ở `native/.xmake/`, lưu riêng với máy tính và iOS:

- Gradle 9.9.0, AGP 9.1.0, NDK r28c cố định trong dự án.
- Kho phụ thuộc Xmake theo chính sách PC: dùng kho mặc định hoặc kho do môi trường gọi chỉ định, không cố định hay kiểm commit kho. Sản phẩm Android và đệm gói cài đặt vẫn lưu riêng.
- `scripts/build_native.py` gọi `native/xmake.lua` độc lập, trực tiếp đưa vào định nghĩa biên dịch của submodule MiniRTC. Quá trình biên dịch không sao chép nguồn MiniRTC hay áp bản vá.
- Nhánh Android trong nguồn MiniRTC bật codec phần mềm OpenH264, SVT-AV1, dav1d và các công thức phụ thuộc, tương thích header Android của OpenFEC và tắt UPnP. SVT-AV1 dùng khả năng dò ARM CPU tích hợp. Ứng dụng hiện là bên điều khiển chỉ nhận video, nhưng thư viện đồng thời cung cấp mã hóa AV1. Xác minh TLS nằm trong MiniRTC; STUN, TURN UDP/TCP và kết nối trực tiếp vẫn do MiniRTC cung cấp.
- `thirdparty/openssl/xmake.lua` của MiniRTC quản lý chung công thức iOS và Android. Android dùng tường minh công cụ lập chỉ mục archive của NDK, tránh `ranlib` macOS làm hỏng thư viện tĩnh ELF.
- Mã hóa SVT-AV1 và giải mã dav1d đã được kiểm chứng trên giả lập Android 15 arm64 / 16 KB, gồm mã hóa phần mềm, quay về phần mềm khi yêu cầu tăng tốc phần cứng, cập nhật bitrate, ép khung khóa và chuyển độ phân giải 320×192 → 256×144 → 320×192. Mỗi nhóm trong hai nhóm thử đều mã hóa/giải mã thành công 24 khung. Đây là kiểm chứng tính đúng đắn của codec, không đại diện hiệu năng mã hóa thời gian thực trên máy thật.
- Phụ thuộc liên kết tĩnh vào `libcrossdesk_android.so`, giữ căn chỉnh ELF / APK 16 KB.

Sau khi sửa mã native, chỉ cần chạy lại Gradle. Khi đổi phiên bản hoặc công thức phụ thuộc, hãy kiểm đồng bộ nội dung giấy phép; nếu cần, xóa `.native/packages` rồi biên dịch lại. Thay đổi nguồn và công thức MiniRTC được lưu trực tiếp trong submodule; hãy commit MiniRTC trước rồi cập nhật tham chiếu submodule trong kho chính.

## GitHub Actions

Bạn có thể chạy riêng [`Build Android`](../../.github/workflows/build-android.yml) thủ công trên trang Actions. PR sửa Android, MiniRTC, giao thức chung hoặc tài liệu giấy phép cũng kích hoạt quy trình. [`Build and Release`](../../.github/workflows/build.yml) hiện có gọi cùng quy trình khi đẩy nhánh, đẩy nhãn hoặc chạy thủ công. Phát hành nhãn `v` chờ Android biên dịch và ký thành công, rồi thêm Release APK đã ký vào GitHub Release và tập sản phẩm trên máy chủ tải hiện có. Trước khi đẩy kho chính, hãy bảo đảm commit MiniRTC được tham chiếu đã được đẩy tới remote submodule; nếu không, CI không thể checkout xong.

Phát hành riêng dùng [`Release Mobile`](../../.github/workflows/release-mobile.yml). Trước hết chạy `python3 scripts/version.py set client <phiên-bản>` tại gốc kho để đồng bộ phiên bản mọi ứng dụng và số bản dựng di động; kiểm và commit thay đổi rồi tạo nhãn `android-v<versionName>-YYYYMMDD` cho commit đó, ví dụ:

```sh
git tag android-v1.7.6-20261112
git push origin android-v1.7.6-20261112
```

Nhãn này chỉ kích hoạt biên dịch Android. Quy trình ký bằng khóa phát hành cố định, xác minh Release APK rồi phát hành lên GitHub Release riêng và máy chủ tải hiện có. Nếu ký thất bại hoặc thiếu Secrets ký, quy trình dừng, không chuyển sang APK chưa ký. Phiên bản nhãn bắt buộc khớp ứng dụng và ngày phải hợp lệ. Để thử lại, chạy `Release Mobile` thủ công ở Actions và điền nhãn đã có vào `source_tag`; dù kích hoạt từ nhánh khác, quy trình vẫn checkout nguồn của nhãn đó. Tài liệu nguồn APK ghi nhãn Android cùng commit chính xác của ứng dụng và MiniRTC.

Phát hành di động riêng giữ nguyên nhãn `latest` máy tính và lựa chọn Release mới nhất trên GitHub. Khi tải APK lên xong, địa chỉ máy chủ được hợp vào `downloads.android-arm64` của `https://version.crossdesk.cn/version.json` chung, cùng phiên bản và ngày phát hành Android trong mục đó; thông tin phiên bản máy tính cấp cao nhất và mục tải nền tảng khác được giữ nguyên. Tải lên máy chủ giữ tệp nền tảng khác và dùng lại Secrets `SERVER_HOST`, `SERVER_USER`, `SERVER_KEY` hiện có. Nhãn phiên bản máy tính thông thường vẫn phát hành mọi nền tảng qua `Build and Release` và cập nhật từng mục tải; mọi tác vụ cập nhật tệp phiên bản dùng chung một hàng đợi. Chạy riêng `Build Android` vẫn chỉ tải lên sản phẩm biên dịch Actions.

Nếu Release đã có cần tải bổ sung lên máy chủ hoặc làm mới thông tin tải, bạn có thể chạy `Update version.json from Release` thủ công và điền `source_tag` đã có, không cần biên dịch lại.

<<<<<<< origin/mcp
Quy trình dùng Ubuntu 24.04, JDK 17, Python 3.13, SDK 36, Build Tools 36.0.0, NDK r28c và kiểm biên dịch bằng Xmake tối thiểu 3.1.1; cục bộ cho phép Xmake mới hơn. Gradle dùng Wrapper trong dự án; trình biên dịch native chọn kho Xmake như PC. SDK/NDK dùng đệm riêng theo hệ thống máy chủ, kiến trúc và phiên bản bộ công cụ. Trúng đệm thì bỏ cài SDK; không trúng thì lưu đệm ngay sau khi cài, để lần sau dùng lại dù bước biên dịch APK sau đó thất bại. Môi trường thực thi Xmake và tải pip cũng có đệm riêng; công cụ hệ thống Ubuntu chỉ cài những mục còn thiếu.
=======
工作流使用 Ubuntu 24.04、JDK 17、Python 3.13、SDK 36.1、Build Tools 36.0.0、NDK r28c，并使用最低支持的 Xmake 3.1.1 验证构建；本地允许使用更新的 Xmake。Gradle 使用工程内的 Wrapper，原生构建器沿用 PC 端的 Xmake 仓库选择方式。SDK/NDK 使用独立目录缓存，按宿主系统、架构和工具链版本区分；命中缓存时跳过 SDK 安装，未命中时在安装完成后立即保存，即使后续 APK 构建失败，下次也可复用。Xmake 可执行环境和 pip 下载也有各自的缓存；Ubuntu 系统工具只安装缺失项。
>>>>>>> a427a022

Đệm Gradle và đệm phụ thuộc native Android được quản lý riêng. Đệm native tách theo kiến trúc máy chủ, script biên dịch và công thức MiniRTC, không dùng lại cấu hình hay object của máy tính/iOS. Runner GitHub vẫn là môi trường mới mỗi lần khởi chạy, nên lần đầu hoặc khi đệm mất hiệu lực vẫn cần cài đặt. Nhánh và nhãn khác có thể đọc đệm nhánh mặc định; vì vậy nên chạy `Build Android` một lần trên nhánh mặc định để làm nóng đệm trước khi tạo nhãn phát hành.

CI biên dịch/đóng gói Debug và Release APK, kiểm tên gói, `versionName` / `versionCode`, arm64 ABI, căn chỉnh ELF / ZIP 16 KB, chính sách quyền riêng tư, thông tin mã nguồn, hướng dẫn biên dịch kèm gói và chữ ký Debug. Unit test, kiểm giao thức C++/hàng đợi khung cục bộ, Lint và kiểm thử thiết bị chạy cục bộ theo nhu cầu; kiểm thử thiết bị chạy trên điện thoại hoặc giả lập arm64 theo quy trình bên dưới.

<<<<<<< origin/mcp
Phát hành chung `v*` trích phiên bản số từ nhãn và ghi vào `versionName` APK qua thuộc tính Gradle; phiên bản trong ứng dụng đọc cùng thông tin gói. Phiên bản sản phẩm, ngày và số hotfix tùy chọn khớp bản máy tính, ví dụ `v1.6.1-20261010` hoặc `v1.6.1-2-20261010`. Biên dịch nhánh và phát hành riêng `android-v*` dùng phiên bản trong `gradle.properties`; phát hành riêng kiểm nhãn khớp cấu hình. Ngày biên dịch theo múi giờ Thượng Hải; nhãn có ngày giữ ngày trên nhãn như iOS. Actions cung cấp:
=======
统一 `v*` 发布将版本和可选热修复编号写入 APK 的 `versionName`，供应用展示版本和检查更新。产物文件名另含构建日期。例如，`v1.6.1-20261010` 对应包内版本 `1.6.1`，`v1.6.1-2-20261010` 对应 `1.6.1-2`。分支构建和独立 `android-v*` 发布使用 `gradle.properties` 中的版本，独立发布会检查标签与配置一致。构建日期采用上海时区；带日期的版本标签沿用标签中的日期，与 iOS 一致。Actions 提供：
>>>>>>> a427a022

- `crossdesk-android-arm64-<phiên-bản>.apk`: Release APK đã ký, phát hành Android riêng/nhãn toàn nền tảng lấy APK này, cài thẳng được.
- `crossdesk-android-arm64-unsigned-<phiên-bản>.apk`: sản phẩm trung gian quy trình, dùng tự ký/kiểm bản sửa được.
- `crossdesk-android-arm64-debug-<phiên-bản>.apk`: ứng dụng debug cài được, giữ 14 ngày.

Debug APK dùng chứng chỉ debug tạm cho mỗi lần chạy, nên có thể không ghi đè được bản đã ký khác trên điện thoại. Gỡ ứng dụng cũ sẽ xóa kết nối và mật khẩu cục bộ. Để nâng cấp ghi đè liên tục, bạn nên ký Release APK bằng cùng khóa riêng và tăng `crossdeskVersionCode` trong `gradle.properties` mỗi lần phát hành mới, kể cả phát hành chung và hotfix. Số thứ tự nâng cấp cài đặt này độc lập với phiên bản hiển thị, không suy từ ngày hay số lần chạy CI. APK chưa ký đã được căn chỉnh; bạn có thể ký bằng SDK `apksigner sign --ks <kho-khoa-cua-ban> --out <da-ky.apk> <chua-ky.apk>`, rồi kiểm bằng `apksigner verify`.

### Ký Release

[`Sign Android Release`](../../.github/workflows/sign-android.yml) ký trong job riêng, không checkout hay thực thi nguồn ứng dụng. Job biên dịch và biên dịch PR không nhận khóa phát hành. Job ký dùng Build Tools 36.0.0, chạy `zipalign -P 16` trước, rồi truyền mật khẩu cho `apksigner` qua biến môi trường. Sau khi xác minh chữ ký và căn chỉnh 16 KB, job tải lên APK đã ký. Kho khóa tạm được dọn cuối bước; sản phẩm không chứa khóa hay mật khẩu.

Trước phát hành đầu, cấu hình trong Settings → Secrets and variables → Actions của kho:

| Secret | Nội dung |
| --- | --- |
| `ANDROID_KEYSTORE_BASE64` | Nội dung Base64 tệp kho khóa phát hành |
| `ANDROID_KEYSTORE_PASSWORD` | Mật khẩu kho khóa |
| `ANDROID_KEY_ALIAS` | alias khóa riêng phát hành |
| `ANDROID_KEY_PASSWORD` | Mật khẩu khóa riêng phát hành |

Ký APK không cần tài khoản nhà phát triển Google Play. Nếu chưa có khóa phát hành, bạn có thể tạo một lần bằng `keytool` của JDK, lưu kho khóa ngoài dự án và sao lưu khóa cùng mật khẩu:

```sh
keytool -genkeypair -storetype PKCS12 -keystore /path/outside/repo/crossdesk-release.p12 \
  -alias crossdesk-release -keyalg RSA -keysize 4096 -validity 10000
```

PKCS12 dùng cùng mật khẩu cho kho khóa và khóa riêng; hãy cấu hình nó vào cả hai Secrets mật khẩu. Bạn có thể dùng `gh secret set` ghi Secrets từ stdin để tránh đặt mật khẩu trong tham số dòng lệnh. Ví dụ tải kho khóa trên macOS:

```sh
base64 -i /path/outside/repo/crossdesk-release.p12 | gh secret set ANDROID_KEYSTORE_BASE64 --repo kunkundi/crossdesk
gh secret set ANDROID_KEYSTORE_PASSWORD --repo kunkundi/crossdesk
gh secret set ANDROID_KEY_ALIAS --repo kunkundi/crossdesk
gh secret set ANDROID_KEY_PASSWORD --repo kunkundi/crossdesk
```

Các phiên bản sau tiếp tục dùng Secrets này; không được tạo khóa mới mỗi lần biên dịch hay commit khóa/mật khẩu vào Git. Với Android Release chưa ký đã có, bạn có thể chạy riêng `Sign Android Release` và điền `source_tag`, không cần biên dịch lại. Tác vụ thủ công này chỉ tải lên sản phẩm Actions đã ký, không sửa Release đã phát hành. Quy trình phát hành thông thường tự ký, tải lên máy chủ và trỏ `downloads.android-arm64` tới APK đã ký. Khi Release cũ giữ cả APK đã ký và chưa ký, tệp phiên bản ưu tiên tệp đã ký cùng phiên bản.

## Sử dụng và an toàn kết nối

Sau khi được cấp quyền, trang chủ tự kết nối máy chủ. “Đã kết nối máy chủ” màu xanh nghĩa là đăng nhập signaling hoàn tất; nếu lỗi, bạn có thể nhấn trạng thái để thử lại. Trang cài đặt hiển thị ID máy này. Giữ máy tính trực tuyến, nhập ID thiết bị 9 chữ số trên trang chủ Android rồi nhấn “Kết nối”; lần đầu, nhập mật khẩu trong bảng bật lên ở dưới và có thể chọn lưu mã hóa. Sau khi lưu thành công, nhấn kết nối gần đây hoặc nhập lại cùng ID sẽ dùng trực tiếp mật khẩu đã lưu theo máy chủ, kể cả sau khi khởi động lại ứng dụng. Nếu không đọc được mật khẩu hoặc máy từ xa từ chối, bảng nhập sẽ hiện lại. Chỉ thay mật khẩu mới sau khi kết nối thành công; hủy hoặc kết nối lỗi không ghi đè mật khẩu cũ. Với máy chủ tự triển khai, mở “Cài đặt → Máy chủ” để sửa hostname và cổng, không nhập `https://`, đường dẫn hoặc URL đầy đủ. Mặc định là `api.crossdesk.cn:9099`.

Như iOS, thẻ kết nối gần đây hiển thị biểu tượng khóa cho mật khẩu đã lưu và trạng thái trực tuyến／ngoại tuyến cạnh ID. Thiết bị trực tuyến được ưu tiên, cùng trạng thái thì giữ thứ tự kết nối gần đây trước đó. Sau khi cấp quyền và đăng nhập máy chủ, ứng dụng đăng ký `recent_connections_presence` qua signaling danh tính, nhận snapshot đầy đủ và `presence_update`. Dữ liệu làm mới mỗi 30 giây; quá 60 giây không cập nhật thì hiển thị ngoại tuyến. Mất kết nối, đổi máy chủ hoặc vào nền sẽ xóa trạng thái trực tuyến; kết nối lại sẽ đợi snapshot mới. Dịch vụ tự triển khai cần hỗ trợ cùng giao thức trạng thái trực tuyến thiết bị.

Tin cậy chứng chỉ lấy từ các chứng chỉ gốc do TrustManager mặc định Android xuất ra; Network Security Configuration của ứng dụng tin tường minh CA hệ thống và CA do người dùng cài. Sau khi JNI đặt đường dẫn tệp chứng chỉ, nhánh Android MiniRTC tải tường minh bằng `SSL_CTX_load_verify_locations`, xác minh chuỗi chứng chỉ và tên máy DNS / IP, không bỏ qua TLS. Tiến trình ứng dụng Android mang cờ `AT_SECURE`, nên không thể dựa vào trình tải đường dẫn mặc định OpenSSL để đọc `SSL_CERT_FILE`; nếu làm vậy, mọi máy chủ đều không dựng được chuỗi tin cậy. Máy chủ tự triển khai có thể dùng chứng chỉ được hệ thống tin hoặc cài CA ký chứng chỉ máy chủ qua cài đặt Android. Sau khi cài/gỡ CA, hãy khởi động lại CrossDesk rồi kết nối; chứng chỉ máy chủ cần còn hạn và chứa tên miền hoặc IP khớp địa chỉ kết nối.

Danh tính lưu riêng theo hostname và cổng; sao lưu và chuyển thiết bị không chứa dữ liệu ứng dụng. Mật khẩu không ghi vào bản ghi kết nối, chỉ ghi vào kho mã hóa riêng khi bật rõ “Lưu mật khẩu”; nếu không bật thì chỉ dùng cho phiên hiện tại. Thông báo kết nối thành công chỉ xử lý một lần, callback truyền tải sẵn sàng lặp không lưu lại mật khẩu hay dựng lại trang phiên; kho mật khẩu từ chối giá trị rỗng ghi đè. Mật khẩu bản cũ đã bị giá trị rỗng ghi đè không thể khôi phục. Gặp bản ghi đó, ứng dụng nhắc nhập lại một lần và giữ “Lưu mật khẩu” bật. Vì nhật ký chẩn đoán MiniRTC chứa danh tính đăng nhập, lớp cầu nối Android tắt nhật ký phiên của nó. Kho danh tính hỏng sẽ báo lỗi, không âm thầm đăng ký lại.

<<<<<<< origin/mcp
Sau khi sao chép văn bản trên điện thoại, mở “Clipboard” trong menu phiên để xem trước hoặc chỉnh sửa. Nhấn “Gửi văn bản” rồi dán trên máy tính hoặc trong bàn phím từ xa là dùng được. Bạn cũng có thể nhập văn bản trực tiếp vào ô nhập. Mỗi lần gửi tối đa 128 KiB (tính theo số byte UTF-8). Văn bản từ xa nhận được trước hết giữ trong phiên; chỉ khi nhấn “Sao chép văn bản từ xa” mới ghi vào clipboard điện thoại. Thoát phiên sẽ xóa nội dung phiên. Phím bổ trợ của bàn phím máy tính được chọn cục bộ, chỉ áp dụng cho phím tiếp theo và tự đặt lại sau khi gửi; tên hiển thị theo máy từ xa là Win / Super / Cmd và Alt / Option. Bàn phím hệ thống dò khả năng qua `supports_text_input`; máy Windows/macOS hỗ trợ UTF-8 có thể nhận trực tiếp tiếng Trung, emoji và văn bản đọc chính tả. Máy khác hoặc bản cũ chuyển về phím ASCII; văn bản không hỗ trợ sẽ gợi dùng clipboard, không xóa nội dung từ xa trước. Chữ đang ghép chưa xác nhận không được gửi; tự sửa chỉ thay hậu tố đã thay đổi của văn bản đã gửi. Nhấn vào máy từ xa, thu gọn, đổi bàn phím hoặc vào nền đều xóa ngữ cảnh nhập cục bộ.
=======
在手机上复制文本后，打开会话菜单中的“剪贴板”即可预览或编辑。点击“发送文本”后，在电脑上或远程键盘中粘贴即可使用。也可以直接在输入框中输入文本。单次发送上限为 128 KiB（按 UTF-8 字节数计算）。收到的远端文本先留在会话内，点击“复制远端文本”才写入手机剪贴板。退出会话后清除会话内容。电脑键盘的修饰键在本地选中，仅应用于下一个按键，发送后自动复位；连接 Windows 时，点 Win 打开或收起远端开始菜单，点 Win+ 再点字母可发送组合键，例如 Win+R。其他远端保留 Cmd / Super 修饰键。系统键盘通过 `supports_text_input` 检测远端能力，支持 UTF-8 的 Windows 和 macOS 被控端可直接输入中文、表情和听写文本；其他端或旧版使用 ASCII 按键回退，不支持的文本会提示使用剪贴板，不会先删除远端内容。输入法尚未确认的组字不会发送，自动纠错仅替换已发送文本的变化后缀；点击远端、收起、切换键盘或进入后台会清除本地输入上下文。
>>>>>>> a427a022

Nhập văn bản Windows dùng sự kiện bàn phím Unicode, không cần đổi bộ gõ trên máy tính hay ghi đè clipboard. Bản Windows hỗ trợ chuyển tiếp văn bản sẽ gửi đầy đủ UTF-8 qua dịch vụ Windows tới màn hình khóa, đăng nhập và desktop an toàn UAC, giữ nguyên số, chữ hoa/thường, ký hiệu, dấu cách và chữ Trung, không đổi mật khẩu thành phím số hoặc ASCII. Kênh này cần cập nhật đồng thời ứng dụng Windows, CrossDesk Service và chương trình trợ giúp phiên. Chỉ cập nhật Android hoặc chỉ xác nhận dịch vụ cũ đang chạy đều không bật bản sửa. Bản cũ có thể đã khai `supports_text_input` nhưng chỉ hỗ trợ nhập ở desktop thông thường, nên vẫn có thể gặp “bàn phím máy tính nhập được, bộ gõ hệ thống như Sogou không nhập được”. Hiệu quả nhập trên màn hình khóa cần kiểm chứng trong môi trường Windows đã cập nhật.

“Gửi tệp” gọi bộ chọn tệp hệ thống, đọc tệp đã chọn ở nền rồi truyền bằng cùng giao thức `file` / `file_feedback` của máy tính, hỗ trợ tệp rỗng và tên tiếng Trung. Mỗi lần gửi một tệp, chia khối 64 KiB và giới hạn tối đa 1 MiB dữ liệu chưa xác nhận để khống chế hàng đợi gửi. Tiến độ theo xác nhận của bên nhận; 30 giây không có tiến triển hợp lệ sẽ báo thất bại. Khi nhận, ứng dụng kiểm kích thước và theo dõi phạm vi byte đầy đủ, cho phép callback khác luồng đến đảo thứ tự; tệp chưa xong không có mục lưu. Tệp trùng tên lưu riêng, không ghi đè tệp có sẵn. “Lưu tệp đã nhận” xuất tệp nhận gần nhất; nếu nhận liên tiếp nhiều tệp, nên lưu từng tệp.

Trong khi chọn hoặc lưu tệp, phiên được giữ và PiP tự động tạm tắt; hủy chọn không ngắt kết nối. Nếu ở đó quá 5 phút mà ứng dụng vẫn không ở foreground, phiên sẽ kết thúc. Bản sao gửi và tệp nhận tạm lưu trong đệm riêng của ứng dụng, xóa khi kết thúc phiên. Bạn nên xuất tệp nhận cần giữ trước khi ngắt; ứng dụng không xin quyền truy cập toàn bộ bộ nhớ lưu trữ.

## Kết nối nền và hình trong hình

Như iOS, ứng dụng dùng PiP hệ thống để hiển thị video từ xa thực và duy trì phiên. Sau khi kết nối thành công và đã có hình từ xa, Android 12 trở lên bật PiP tự động hệ thống; Android 8–11 thử vào PiP khi rời ứng dụng. Thiết bị cần hỗ trợ và hệ thống cần cho CrossDesk dùng tính năng này. Chưa kết nối, chưa có hình hoặc đang mở bộ chọn tệp thì không tự vào.

Đủ phiên bản Android không có nghĩa firmware cung cấp PiP; một số thiết bị ở chế độ ít bộ nhớ sẽ tắt tính năng. Kết quả dò `FEATURE_PICTURE_IN_PICTURE` của hệ thống là căn cứ; chỉ cấp quyền PiP không bổ sung được khả năng còn thiếu. Nếu không có PiP hệ thống hoặc bị cấm quyền, ứng dụng tự khởi động dịch vụ foreground dự phòng sau khi kết nối; vào PiP thất bại cũng thử dùng dự phòng này. Menu điều khiển không có nút “Hình trong hình” hay “Duy trì nền”, cả hai tự xử lý khi đổi ứng dụng.

PiP chỉ hiển thị toàn bộ ảnh từ xa, ẩn con trỏ cục bộ, bóng nổi, thanh chuột và bàn phím, đồng thời nhả phím từ xa. Ứng dụng dùng Surface video và kết nối RTC cũ, không đóng âm thanh/video khi vào cửa sổ nhỏ. Bạn có thể quay lại toàn màn hình từ cửa sổ hệ thống để tiếp tục thao tác. Tỷ lệ ảnh cập nhật theo kích thước từ xa; ảnh quá rộng hoặc dài hiển thị đầy đủ kèm viền đen trong phạm vi tỷ lệ hệ thống cho phép.

PiP bình thường không khởi động dịch vụ dự phòng. Cửa sổ nhỏ đang hiển thị giữ Activity ở trạng thái started; vào PiP chỉ tạm dừng tương tác. Đóng cửa sổ nhỏ sẽ kết thúc phiên, không tự chuyển thành kết nối nền ẩn.

Chế độ dự phòng giữ kết nối RTC/signaling native qua dịch vụ foreground và hiển thị thông báo thường trực với “Quay lại”/“Ngắt kết nối”. Ở nền, ứng dụng dừng render cục bộ và phát âm thanh, không tạo cửa sổ nổi; truyền tải và giải mã video không tạm dừng ở lớp giao thức. Quay lại ứng dụng sẽ gắn Surface lại, yêu cầu khung khóa và phục hồi trạng thái tắt tiếng, màn hình, cài đặt hình ảnh cũ, không đăng nhập hay kết nối từ xa lại. Trạng thái phiên độc lập với Activity, nên trang bị hệ thống thu hồi vẫn khôi phục được; nếu cả tiến trình bị chấm dứt thì không khôi phục kết nối cũ.

Dịch vụ chỉ dùng cho phiên từ xa do người dùng chủ động tạo và đã kết nối thành công, không dùng để chờ ở trang chủ. Android 14 trở lên dùng loại dịch vụ foreground `specialUse` và khai mục đích kết nối điều khiển từ xa. Android 13 trở lên xin quyền thông báo khi lần đầu bật dự phòng; nếu từ chối, hệ thống chỉ hiển thị dịch vụ trong trình quản lý ứng dụng đang hoạt động. CPU wake lock một phần chỉ giữ khi phiên dự phòng ở nền, nhả khi trở lại màn hình, ngắt, xóa tác vụ hoặc hủy dịch vụ. Ngắt từ thông báo, ngắt từ xa, xóa tác vụ, rút quyền và buộc dừng đều kết thúc phiên/dịch vụ, không tự kết nối lại. Bộ chọn tệp vẫn có giới hạn năm phút nói trên; hệ thống buộc kết thúc hoặc mất mạng vẫn có thể làm hết kết nối.

<<<<<<< origin/mcp
“Tùy chọn hình ảnh” trong cài đặt trang chủ lưu cục bộ làm mặc định cho kết nối sau; thiết lập trong phiên chỉ ảnh hưởng kết nối hiện tại như iOS. Chất lượng ban đầu là thấp nếu cạnh dài không quá 1280 pixel, hoặc trung bình nếu lớn hơn, với tốc độ ghi 30 fps. Máy tính báo hỗ trợ rồi ứng dụng tự gửi thiết lập; bản cũ chưa báo thì các điều khiển bị vô hiệu. FPS trên trang mạng đếm khung thực gửi tới Android Surface; độ trễ hình ảnh ước từ thời điểm ghi đã hiệu chỉnh của MiniRTC tới lúc gửi hiển thị, chưa hiệu chỉnh thì hiện “—”. RTT làm mượt với trọng số 0.25; dữ liệu 3 giây không cập nhật sẽ hết hạn. Chuyển màn hình xóa FPS, độ phân giải và trễ hình cũ, giữ thống kê mạng.
=======
首页设置和会话共用当前配置。默认使用全局设置，也可在“会话设置”中为最近连接的设备开启专属设置。鼠标模式、虚拟鼠标显隐、原生触控和游戏模式会沿用上次选择。画质、采集帧率和画面偏好在电脑确认后保存。首次使用时按屏幕长边推荐低或中画质，默认 30 fps。若保存了 120 或 144 fps，连接仅支持 30/60 fps 的电脑时会使用 60 fps，保留已保存的高帧率供兼容设备使用。

网络页的 FPS 统计实际提交给 Android Surface 的帧，画面延时使用 MiniRTC 校准后的采集时间至提交时刻的估计值，未完成校准时显示“—”；RTT 使用 0.25 权重平滑，3 秒未更新的数据会过期。切换屏幕清除旧画面的帧率、分辨率和画面延时，保留网络统计。
>>>>>>> a427a022

Tính hợp lệ của thời điểm ghi được kiểm lúc nhận; thời gian giải mã và chờ hiển thị cục bộ được tính vào trễ hình ảnh. Trễ thực quá 5 giây vẫn tiếp tục hiển thị, không bị lọc như timestamp không hợp lệ. Luồng hiển thị tái dùng đệm CPU NV12 của bộ giải mã, chỉ giữ một khung chờ; đổi màn hình hoặc Surface sẽ xóa khung cũ. Khi kết thúc phiên, luồng hiển thị dừng trước khi hủy kết nối native.

## Đồng ý chính sách quyền riêng tư

Nếu chưa đồng ý chính sách quyền riêng tư, ứng dụng tự mở chính sách ngoại tuyến khi khởi động lần đầu hoặc trở về từ nền. Bạn cần chủ động chọn đã đọc và đồng ý mới truy cập mạng, giống iOS. Chọn chưa đồng ý sẽ không lặp hộp trong lần ở lại này, nhưng vẫn xem được cài đặt và bản ghi kết nối cục bộ. Cài đặt → Quyền riêng tư → Quyền riêng tư và cấp quyền cho phép đọc ngoại tuyến hoặc rút quyền; sau khi rút, lần vào tiếp theo sẽ hỏi lại.

## Xem trước màn hình từ xa

“Lưu ảnh xem trước màn hình từ xa” trong Cài đặt → Quyền riêng tư mặc định tắt, chỉ có thể bật sau khi cấp quyền mạng. Như iOS, trước khi bật ứng dụng giải thích ảnh có thể chứa thông tin cá nhân/công việc. Mỗi kết nối chỉ lưu một ảnh sau khi hình thực được hiển thị, cắt giữa thành 640×360 và dùng JPEG chất lượng 78. Ảnh lấy từ Surface video từ xa, không có menu nổi, bàn phím, con trỏ cục bộ hay viền đen ngoài ảnh. Nén, đọc/ghi và giải mã chạy tuần tự ở luồng nền, không sao chép bitmap 4K đầy đủ hoặc chụp liên tục.

Ảnh ở thư mục riêng `RecentConnectionThumbnails`, không được sao lưu, tải lên hoặc ghi vào album hệ thống. Tệp tách theo máy chủ và ID từ xa; thẻ gần đây tải bất đồng bộ. Khi chưa bật, không có ảnh hoặc ảnh hỏng, thẻ vẫn dùng bìa nền tảng. Xóa hoặc loại bản ghi kết nối sẽ xóa ảnh tương ứng.

“Xóa ảnh xem trước” giữ bản ghi kết nối, mật khẩu và công tắc, nên kết nối sau vẫn lưu ảnh mới. Tắt lưu hoặc rút quyền mạng sẽ tắt chức năng lưu và xóa toàn bộ ảnh. Thao tác xóa vô hiệu ngay yêu cầu chụp/đọc chưa xong; xóa và lưu dùng cùng hàng đợi tuần tự để tác vụ chụp cũ không ghi ảnh trở lại. Lỗi xóa có thông báo và có thể thử lại.

## Thông báo chung

Chuông trang chủ đếm mọi thông báo chưa đọc, trên 99 hiển thị 99+. Khi đăng nhập signaling danh tính, ứng dụng gửi kèm phiên bản danh mục thông báo của máy này. Khi danh mục thay đổi hoặc chưa có bộ nhớ đệm, máy chủ gửi theo từng đợt tiêu đề, thời gian và phiên bản của từng thông báo; ứng dụng dựa vào đó tính số chưa đọc. Mở chi tiết chỉ yêu cầu phần nội dung còn thiếu của phiên bản đã chọn. Máy chủ cũ tiếp tục dùng giao thức danh sách phân trang. Danh sách hỗ trợ làm mới, cuộn tải thêm, nhấn giữ hoặc vuốt trái để xóa; xóa cần xác nhận và chỉ ẩn phiên bản hiện tại trên máy này. Mở chi tiết đánh dấu đã đọc; máy chủ sửa phiên bản thì thông báo hiện lại và tính chưa đọc. Nội dung giữ văn bản thuần/xuống dòng, hỗ trợ HTTP(S) và liên kết `[văn bản](https://...)`, không thực thi HTML hay giao thức khác.

Dấu đã đọc/xóa lưu nguyên tử trong tệp ở `AnnouncementReads`, không sao lưu, tách theo hostname, cổng và ID máy này. Ghi thất bại sẽ báo lỗi và giữ trạng thái cũ. Danh mục đầy đủ và nội dung đã mở được đệm trong thư mục riêng của ứng dụng, dùng lại được sau khi khởi động lại với cùng máy chủ và thiết bị. Chỉ khi nhận đủ mọi phần của cùng một phiên bản danh mục, bộ đệm cục bộ mới được thay; thông báo bị thu hồi sẽ bị loại cùng danh mục. Lỗi yêu cầu hoặc quá hạn 12 giây có thể thử lại. Chưa cấp quyền thì không truy cập mạng, vào nền thì dừng yêu cầu. Dịch vụ tự triển khai cần hỗ trợ cùng giao thức thông báo của máy tính/iOS.

## Kiểm chứng

Kết nối thiết bị arm64 hoặc mở giả lập arm64, chạy tại `apps/android`:

```sh
./gradlew :app:assembleDebug :app:assembleDebugAndroidTest :app:lintDebug
"$ANDROID_HOME/platform-tools/adb" install -r app/build/outputs/apk/debug/app-debug.apk
"$ANDROID_HOME/platform-tools/adb" install -r app/build/outputs/apk/androidTest/debug/app-debug-androidTest.apk
"$ANDROID_HOME/platform-tools/adb" shell am instrument -w -r cn.crossdesk.mobile.test/androidx.test.runner.AndroidJUnitRunner
"$ANDROID_HOME/platform-tools/adb" uninstall cn.crossdesk.mobile.test
python3 test/verify_apk.py app/build/outputs/apk/debug/app-debug.apk
python3 test/run_native.py
```

Quy trình trên cài ứng dụng và chỉ gỡ gói kiểm thử, giữ dữ liệu ứng dụng hiện có. Nếu có nhiều thiết bị, thêm `-s <so-se-ri-thiet-bi>` vào mỗi lệnh `adb`. `connectedDebugAndroidTest` có thể gỡ ứng dụng được kiểm thử và dữ liệu của nó; không dùng trên thiết bị có kết nối hoặc mật khẩu đã lưu.

<<<<<<< origin/mcp
Nguồn, tài nguyên, điểm kiểm thử tập trung `test/`:
=======
实体按键替代的 Android 系统派发和 Windows 快捷键行为可按 [#495 的真机验证矩阵](https://github.com/Altairpaca/crossdesk/blob/3764ba9a9fefe2d97a89f840c53aaa5a1866bb91/apps/android/test/HARDWARE_KEYBOARD.md)复测。

测试源码、资源和检查入口统一位于 `test/`：
>>>>>>> a427a022

- `test/native/`: hồi quy giao thức C++, hàng khung/trễ hình cục bộ, `test/run_native.py` biên dịch/chạy.
- `test/android/java/`: hồi quy chức năng Android không UI, logic cần Android API/JNI, gồm làm mới/hết hạn trực tuyến, kết nối lại signaling. Source set `androidTest` Gradle trỏ tường minh vào đây.
- `test/android/assets/tls/`: chứng chỉ TLS loopback cục bộ, chỉ vào APK kiểm thử.
- `test/verify_apk.py`: kiểm APK phát hành arm64 ABI, căn ELF / ZIP 16 KB, giấy phép đầy đủ, tài liệu nguồn.

Hồi quy thiết bị chỉ giữ các kiểm tra chứng chỉ TLS, mã hóa xác thực/cách ly máy chủ, vòng đời kết nối native, ánh xạ phím, trạng thái hình ảnh, hình học thu phóng/tọa độ, mẫu thống kê mạng, lưu thông báo/xem trước và tương thích phiên bản. Kiểm kho ảnh dùng bitmap màu thuần được sinh ra, không ghi màn hình hay video.

<<<<<<< origin/mcp
Cử chỉ cần kiểm thủ công trong phiên từ xa: ở cả hai chế độ chuột, kiểm chụm phóng tới 10 lần, thu về 1 lần, di hai ngón sau khi phóng và giới hạn biên. Ở tỷ lệ gốc, vuốt hai ngón vẫn điều khiển con lăn; chụm và di ảnh không nên tạo nhấp hoặc kéo từ xa. Sau khi phóng, kiểm vị trí nhấp khớp con trỏ, tọa độ đúng sau khi đổi ngang/dọc và chuyển màn hình/kết nối lại đặt về 1 lần. Hồi quy tự động chỉ bao phủ hình học, không chèn cử chỉ UI.
=======
画面手势仍需在实机远程会话中验证：两种鼠标模式均检查原始比例和放大后的四向滚轮、捏合缩放和三指平移，以及滚轮落点是否和预期一致。捏合及平移不应产生远端点击或滚轮；缩回 1 倍、切换显示器或重新连接后画面应恢复居中。自动化用例向 Android 视图注入合成触点并检查对会话发出的事件，不连接远端。
>>>>>>> a427a022

Kiểm chứng UI đều thực hiện thủ công, không duy trì ca tự động cho điều hướng trang, bố trí, hoạt ảnh, cửa sổ nổi hay chụp ảnh màn hình. `test/verify_apk.py` kiểm tính đầy đủ của giấy phép và tài liệu biên dịch.

<<<<<<< origin/mcp
Tích hợp thanh điều khiển cần kiểm trong phiên thật: chọn/hủy chọn tệp, nội dung tệp gửi/nhận khớp, xuất sau khi nhận và mất kết nối giữa lúc truyền. Với Windows từ xa, kiểm riêng Ctrl+Alt+Del khi dịch vụ hệ thống bật và tắt.
=======
控制栏联调需在真实远程会话中验证文件选择及取消、收发文件内容一致性、接收后导出和传输中断线。连接 Windows 时，从远程键盘的“更多 → 系统 → 安全选项”验证系统服务开启与关闭时的 Ctrl+Alt+Del 行为。
>>>>>>> a427a022

PiP cần kiểm trong phiên thật: tự vào khi đổi ứng dụng, hình tiếp tục cập nhật khi ứng dụng khác ở foreground, trở lại toàn màn hình, đóng cửa sổ nhỏ, tắt tiếng, ảnh quá rộng hoặc dọc, hủy bộ chọn tệp, hệ thống tắt PiP và khóa màn hình.

Dịch vụ foreground dự phòng cần kiểm trên máy thật không có PiP gốc: vào/ra nền, tái dùng phiên sau khi dựng lại Activity, ngắt từ thông báo, cách ly thông báo cũ, nhả wake lock khi từ xa ngắt và phục hồi mạng/hình ảnh thực tế. Trước và sau kiểm thử thiết bị, nên sao lưu, đối chiếu và khôi phục cài đặt máy chủ cùng các thiết lập ứng dụng, tránh để lại địa chỉ thử cục bộ khi kiểm thử bị ngắt.

## Mã hóa và giải mã MediaCodec

Triển khai theo phân lớp NVCodec của MiniRTC: `src/media/mediacodec/` phụ trách backend phần cứng, hỏi khả năng và tài nguyên JNI/Surface; `src/media/video/encode/mediacodec/` và `src/media/video/decode/mediacodec/` lần lượt nối giao diện mã hóa/giải mã, đồng thời xử lý quay về phần mềm với cùng định dạng. Dự án Android biên dịch trực tiếp các nguồn này. API chung chỉ cần bật `hardware_acceleration` và `native_video_output`. Lớp thích ứng JNI Android đặt JavaVM vào triển khai riêng của backend trong `JNI_OnLoad`; cầu nối không được cài làm header SDK hay xuất symbol thư viện động. Hiện hỏi khả năng và tạo SurfaceTexture phụ thuộc JNI; thiếu JavaVM vẫn dùng codec phần mềm được. Luồng xuất riêng vẫn lấy khung cuối sau khi hình ngừng cập nhật và ngủ khi rảnh.

- H.264 / AV1 chọn thành phần phần cứng qua truy vấn khả năng hệ thống, hỗ trợ chỉnh bitrate mã hóa, yêu cầu khung khóa và đổi độ phân giải. Đầu vào mã hóa là NV12 8 bit; phần cứng cần nhận NV12 / I420 ByteBuffer, không đáp ứng thì quay về OpenH264 / SVT-AV1. Ứng dụng hiện vẫn là bên điều khiển; khả năng mã hóa của thư viện không có nghĩa đã triển khai Android được điều khiển.
- Đầu ra giải mã native là đệm MediaCodec có thể giữ/nhả, được luồng hiển thị gửi trực tiếp tới Surface. Đổi màn hình, hủy Surface hoặc quay về đầu ra phần mềm đều bỏ gắn Surface cũ. Đệm không được hiển thị lại sau khi dựng lại hoặc hủy bộ giải mã; đệm chưa hiển thị tự được trả về.
- Khi tắt đầu ra gốc, ứng dụng hỗ trợ chuyển đầu ra NV12 / I420 phần cứng thành NV12 gọn theo stride, chiều cao đệm và vùng cắt; bố trí không rõ sẽ quay về phần mềm.
- `OMX.sprd.av1.decoder` trên Retroid Pocket 2S thực tế tải dav1d phần mềm. Dù hệ thống đánh dấu là thành phần phần cứng, nó vẫn bị loại tường minh và AV1 quay về phần mềm. H.264 có thể dùng `OMX.sprd.h264.encoder` / `OMX.sprd.h264.decoder`.

Đường AV1 phần cứng chưa được kiểm chứng trên máy thật tương ứng; Retroid dùng dav1d phần mềm.

## Tài liệu nguồn mở

Ứng dụng dùng GPL-3.0-only, MiniRTC dùng LGPL-3.0-only, thành phần khác giữ giấy phép riêng. `scripts/generate_notices.py` tái dùng thông báo phụ thuộc hiện có của kho, chọn các thành phần Android thực dùng; `licenses/additional-notices.json` bổ sung OpenH264, GNU libiconv và runtime NDK / LLVM. Trang thông tin nguồn mở trong APK cung cấp toàn văn. Bạn có thể sửa nguồn thư viện, liên kết lại rồi ký/cài bằng khóa Android riêng.

Cài đặt → Giới thiệu có cùng nhóm và mục với iOS: phiên bản, giấy phép phần mềm, thành phần nguồn mở, nguồn/hướng dẫn biên dịch. Trang giấy phép phần mềm cho đọc riêng GNU GPL phiên bản 3 và thông báo quyền phần mềm nguồn mở. Trang thành phần trình bày riêng thông báo OpenFEC, còn lại liệt kê tên và giấy phép; chi tiết có phiên bản, nguồn, quy trình build áp dụng và từng tài liệu giấy phép. Nội dung được sinh theo bản biên dịch Android, không hiển thị phụ thuộc iOS không dùng, và hướng dẫn ký Android thay hướng dẫn Apple.

APK giữ đầy đủ `THIRD_PARTY_NOTICES.txt`, đồng thời sinh chỉ mục nhẹ `ThirdPartyLicenses.json`, 72 tài liệu giấy phép riêng và `SourceMetadata.json`. Chỉ đọc thân tài liệu khi mở; văn bản dài chia thành đoạn có giới hạn, hỗ trợ chọn, sao chép và liên kết web. Quá trình biên dịch vẫn sinh/đóng gói tài liệu giấy phép, nhưng CI và kiểm APK không còn kiểm nội dung, hash hay danh sách thành phần. Trang nguồn hiển thị nhãn/commit và gợi ý thay đổi chưa phát hành; liên kết nguồn trỏ về commit nền. Hướng dẫn biên dịch Android, script và công thức MiniRTC, OpenSSL, SVT-AV1 hiện tại kèm APK ngoại tuyến, tránh liên kết bản phát triển trỏ về tệp Android chưa có trong commit nền.

## Phím tắt và tùy chỉnh

Thanh công cụ 44 dp trên bàn phím hệ thống có dải phím tắt thường dùng cuộn ngang, mặc định Esc, Tab, sao chép, dán, cùng mục “Thêm”. Bảng Thêm chia nhóm “Thường dùng / Phím / Hệ thống / Của tôi”, thay vùng bàn phím và giữ chiều cao bộ gõ. Preset thích ứng Windows, macOS và Linux từ xa; preset Linux cần chọn GNOME hoặc KDE Plasma thủ công, nền tảng không rõ chỉ có phím chung. Tùy chọn bảo mật Windows tiếp tục dùng kênh dịch vụ Ctrl+Alt+Del.

“Quản lý và tùy chỉnh” dùng cửa sổ cục bộ riêng, nội dung sửa không gửi từ xa. Có thể lưu tối đa 16 tổ hợp tùy chỉnh, ghim tối đa 8 cho mỗi nền tảng từ xa, hỗ trợ sắp xếp, bỏ ghim, sửa và xóa. Tổ hợp tùy chỉnh giữ phím bổ trợ thực người dùng đã chọn. Toàn bộ tổ hợp được xếp hàng, các phím bổ trợ nhả theo thứ tự ngược. Trước khi thực thi phím tắt, ứng dụng gửi văn bản đã xác nhận và đặt lại ngữ cảnh tự sửa; nếu còn ghép từ thì nhắc chọn từ hoặc hủy trước.
