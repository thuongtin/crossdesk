# Đối chiếu tính năng ứng dụng điều khiển di động HarmonyOS và Android

[Biên dịch và cài HarmonyOS](README.md) · [Thao tác di động](../../docs/USER_GUIDE.md#harmonyos)

Điện thoại, máy tính bảng dùng `pages/Mobile`, vai trò cố định điều khiển. Chuẩn đối chiếu là `apps/android` trong kho này, không gồm khả năng PC được điều khiển. HAP riêng di động khai báo `INTERNET`, `KEEP_BACKGROUND_RUNNING`, `MICROPHONE` và `READ_PASTEBOARD`. Tự động gửi văn bản mới sao chép cần [quyền đọc clipboard](README.md#quyền-clipboard-trên-di-động).

Ứng dụng chỉ xin quyền ghi âm khi bạn bật chia sẻ micrô trong menu nổi. Lần đầu kết nối, chia sẻ micrô mặc định tắt; sau khi chia sẻ thành công, lựa chọn được nhớ theo từng thiết bị, và lần kết nối sau chỉ thử bật lại khi ứng dụng đang ở tiền cảnh và đã có quyền ghi âm. Nếu bạn tự tắt thì lần sau vẫn giữ tắt. Chuyển nền, chuyển sang chỉ xem hoặc ngắt kết nối sẽ dừng chia sẻ nhưng vẫn giữ lựa chọn lần trước.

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
| Tự đăng nhập tiền cảnh, dừng nền khi rảnh, cách ly máy chủ | identity peer riêng; chỉ tạo controller peer khi chủ động điều khiển; từ chối mọi kết nối được điều khiển đến |
| Kết nối IP trực tiếp | Nhập địa chỉ IP hoặc tên miền của máy tính trên trang chủ, có thể chỉ định cổng. Khi kết nối dùng mật khẩu kết nối IP trực tiếp của máy tính, xem [hướng dẫn kết nối IP trực tiếp](../../docs/USER_GUIDE.md#lan-direct) |
| Màn hình riêng tư máy tính | Bật/tắt trực tiếp menu nổi, không trang chi tiết; nút theo trạng thái máy tính xác nhận hiện “Đã bật màn hình riêng tư” hoặc “Đã tắt màn hình riêng tư”, cùng màu khi bật/tắt, đổi thường không thêm chữ, chỉ gợi ý khi lỗi; bật thì chặn bàn phím/chuột cục bộ như máy tính; trạng thái hết hạn 5 giây, lệnh quá hạn 15 giây, cách ly phiên |
| Xác nhận quyền riêng tư lần đầu, rút lại, đọc ngoại tuyến | Trước đồng ý không yêu cầu mạng danh tính/thông báo/trực tuyến/phiên bản; rút lại kết thúc phiên và xóa xem trước |
| Danh tính mã hóa, tùy chọn nhớ mật khẩu truy cập | Asset Store hệ thống, đọc sau mở khóa thiết bị đầu tiên, cấm đồng bộ thiết bị; Preferences thường không lưu mật khẩu |
| Tự mở khóa Windows | Khi kết nối máy tính đang khóa màn hình bằng ID thiết bị hoặc IP trực tiếp, cần chọn lưu mật khẩu kết nối trước. Trong hộp mở khóa, đánh dấu riêng “Tự đăng nhập lần sau”; sau khi xác minh thành công, mật khẩu Windows được lưu trong Asset Store của máy này và chỉ dùng khi điều khiển cùng thiết bị và tài khoản ở tiền cảnh. |
| Kết nối gần đây, xóa, trực tuyến | 20 máy gần nhất, ưu tiên trực tuyến, đăng ký tín hiệu thật, làm mới 30 giây/hết hạn 60 giây; xóa đồng thời mật khẩu/xem trước |
| H.265 Main | Thiết bị điều khiển có khả năng giải mã phần cứng HEVC thì tham gia thương lượng H.265, ưu tiên để OHCodec đưa thẳng khung hình vào XComponent Surface; khi không xuất được ra Surface thì dùng NV12 giải mã phần cứng và hiển thị bằng GLES |
| H.264 / AV1 | Ưu tiên cùng đường giải mã phần cứng và hiển thị như H.265. Khi không giải mã phần cứng được thì dùng OpenH264 hoặc dav1d tương ứng, hiển thị NV12 bằng GLES |
| Âm thanh từ xa, tắt tiếng | OHAudio hai kênh 48 kHz, tắt tiếng đồng bộ menu/PiP, kết nối lại dùng lựa chọn lần trước |
| Hình con trỏ | Con trỏ cảm ứng và chuột ảo theo hình dạng chuẩn mà máy được điều khiển báo về; khi con trỏ đã nằm trong video thì không hiển thị lặp. Con trỏ cục bộ giữ cỡ cố định trên màn hình, mũi tên thường cao khoảng 15 vp khi nhìn thấy. Con trỏ tùy chỉnh được thu phóng theo phần nhìn thấy, điểm nhấp căn theo ảnh bitmap. Khi bitmap chưa tới hoặc không giải mã được thì dùng hình dạng chuẩn. |
| Chuột tương đối/tuyệt đối, chạm | Ở cả chế độ chuột tương đối lẫn tuyệt đối, chạm một ngón để nhấp trái, chạm hai lần liên tiếp để nhấp đúp, vuốt thẳng để di chuyển con trỏ. Để kéo tệp, nhấn giữ trên mục cần kéo, chờ nút trái được giữ rồi mới di chuyển, nhấc tay để thả. Chạm hai ngón một lần hoặc nhấn nút phải ảo để nhấp phải. Vuốt hai ngón để cuộn ngang hoặc dọc, chụm để thu phóng 1–10 lần, kéo ba ngón để di chuyển ảnh đã phóng to. Con trỏ chỉ kéo ảnh theo hướng còn phần ảnh bị che, dừng khi mép tương ứng khớp mép màn hình. Ở 1 lần, di con trỏ thì ảnh đứng yên, vuốt hai ngón để cuộn nội dung từ xa. Ở chế độ tự động di chuyển khung hình, mở bàn phím hoặc chụm xong sẽ để lộ vị trí vừa nhấp trên máy từ xa. Thu bàn phím sẽ hoàn tác lần dịch lên tạm thời, nếu đã tự di chuyển ảnh thì giữ vị trí đã chọn. Khi phóng, đưa con trỏ sát mép trên bàn phím sẽ đẩy ảnh lên. |
| Bàn phím/chuột ngoài | Ánh xạ phím vật lý, giữ nút trái, giữa hoặc phải của chuột để kéo, con lăn ngang và dọc. Mất tiêu điểm, chuyển nền, ngắt kết nối và chuyển màn hình thì nhả nhập |
| Cảm ứng gốc và chế độ chơi game | Bật Cảm ứng gốc trong menu nổi để chuyển cử chỉ nhiều ngón tới máy được điều khiển có hỗ trợ. Chế độ chơi game có cần điều hướng, nút thao tác và bố cục tùy chỉnh được. Khi mở chuột ảo, kéo mép trên bảng nút để di chuyển con trỏ, vuốt vùng trống vẫn xoay được góc nhìn. Xem [các cách điều khiển cảm ứng](../../docs/USER_GUIDE.md#mobile-input) và [sửa bố cục](README.md#chế-độ-chơi-game-trên-di-động) |
| Phiên tự toàn màn hình | Điện thoại kết nối thành công thì ẩn thanh trạng thái và thanh điều hướng dưới, về trang chủ thì khôi phục. Khi chia màn hình, hệ thống quản lý việc hiển thị các thanh. |
| Điều khiển nổi | Bóng thương hiệu kéo được, menu ba cột (bốn khi ngang thấp), bộ gõ hệ thống, bàn phím máy tính hai trang neo ở cuối màn hình, tổ hợp phím đầy đủ, chuột ảo 140×68 (ban đầu ở góc dưới bên phải; kéo mép trên để đặt riêng bảng nút; chế độ tương đối chạm ảnh sẽ nhấp tại đầu mũi tên, chế độ tuyệt đối chạm thẳng vào mục tiêu trên ảnh; nút trái/phải ảo đều tác động tại đầu mũi tên). Chạm con lăn để nhấp nút giữa, vuốt thẳng lên xuống để cuộn. Giữ con lăn khoảng 350 ms rồi vuốt để kéo bằng nút giữa, nhấc tay để kết thúc. Khi bật “Đi theo con trỏ”, con trỏ di chuyển cùng bảng nút, đầu mũi tên luôn nằm phía trên bên trái bảng nút. Khi bảng nút chạm mép màn hình hoặc bàn phím, tiếp tục kéo mép trên để di chuyển ảnh, giúp con trỏ nhắm tới bốn góc màn hình từ xa. “Đi theo con trỏ” và “Ghim con trỏ” loại trừ nhau; tắt cả hai thì bảng nút trở về vị trí đã đặt thủ công. Sau khi bật “Ghim con trỏ chuột ảo”, màn hình từ xa ban đầu được căn giữa, bảng nút cố định ở vùng dưới bên phải và cách mép dưới một khoảng, con trỏ nằm phía trên bên trái bên ngoài bảng nút; kéo màn hình từ xa bằng một ngón để nhắm mục tiêu. Khi bật cảm ứng gốc, chuột ảo vẫn dùng được. |
| Cài đặt phiên | Chọn thiết bị trong danh sách gần đây rồi bật cài đặt riêng để sao chép trạng thái tắt tiếng, công tắc đồng bộ clipboard, cạnh neo và độ cao tương đối của nút nổi, cùng cài đặt chuột, cảm ứng gốc, chơi game và tùy chọn hình ảnh từ giá trị mặc định chung hiện tại. Tắt thì quay về giá trị mặc định chung. |
| Thiết lập video | Chất lượng thấp/trung bình/cao, 30/60/120/144 fps, Mượt/Ưu tiên chất lượng/Cân bằng. Thay đổi tường minh trong phiên được lưu sau khi máy được điều khiển xác nhận. Máy được điều khiển không hỗ trợ FPS cao thì dùng 60 fps cho giá trị mặc định FPS cao. HarmonyOS làm máy được điều khiển thì ghi hình tối đa 60 FPS. Hỗ trợ thương lượng khả năng, số yêu cầu, bỏ ACK cũ, từ chối quay lại và quá hạn 5 giây |
| Chẩn đoán mạng | Lưu lượng video/âm thanh/dữ liệu/tổng, tốc độ hai chiều, mất gói, FPS/kích thước gửi thực, trễ hình, RTT mượt, P2P/TURN, SRTP; hết hạn 3 giây |
| Nhiều màn hình, Ctrl+Alt+Del | Chuyển theo danh sách từ xa; chỉ gửi SAS khi dịch vụ Windows từ xa báo khả dụng |
| Bảng nhớ tạm | Mặc định tự đồng bộ văn bản hai chiều (tối đa 128 KiB UTF-8), có thể tắt trong cài đặt hoặc menu phiên. Sau khi kết nối, khôi phục điều khiển hoặc bật lại, đồng bộ bắt đầu từ lần sao chép kế tiếp. Tạm dừng khi chạy nền hoặc hình trong hình; quay lại foreground thì kiểm tra văn bản mới sao chép trên máy này. Hỗ trợ dán, sửa, gửi và sao chép văn bản từ xa thủ công; thoát phiên xóa bản nháp và văn bản đã nhận. |
| Truyền tệp hai chiều | Duyệt thư mục máy từ xa và chọn nhiều tệp để tải xuống, chọn nhiều tệp trên máy này để xếp hàng gửi, tiến độ từng mục, thử lại riêng tệp gửi lỗi và lưu độc lập các tệp nhận trùng tên. Dùng chung logic chia khối, ACK, ghép lại sai thứ tự và dọn khi quá hạn với Android. |
| PiP hệ thống, duy trì nền | VIDEO_LIVE PiP với tắt tiếng, tác vụ truyền dữ liệu nền/thông báo dự phòng; chặn PiP trong chọn tệp, hệ thống từ chối nền thì kết thúc phiên |
| Thông báo | Tóm tắt 200/trang, nội dung 20/trang, đã đọc/xóa/sửa, phân trang, làm mới, quá hạn 12 giây, cách ly danh tính/máy chủ, lọc trả lời trễ |
| Gợi ý phiên bản | Mỗi phiên kiểm phiên bản từ xa; cập nhật máy này dùng `harmony-arm64`, thiếu mục phát hành thì báo rõ không có thông tin bản HarmonyOS |
| Xem trước từ xa | Mặc định tắt, xác nhận riêng, từ kết nối sau mỗi phiên một ảnh 640×360, đệm riêng, không tải lên; tắt/rút lại xóa, tác vụ bất đồng bộ không khôi phục nội dung đã rút |
| Giới thiệu và tuân thủ nguồn mở | Phiên bản gói thực, giấy phép/danh sách thành phần ngoại tuyến, xác minh SHA-256 tài liệu, phiên bản nguồn/hướng dẫn biên dịch |
| Bố trí điện thoại/máy tính bảng | Ngưỡng hai cột 900 vp, gần đây 1–4 cột, thân tối đa 1200/720 vp, trang chủ điện thoại dọc, phiên toàn màn hình trên điện thoại có thể khóa hướng ngang/dọc hiện tại, máy tính bảng và chế độ nhiều cửa sổ theo cài đặt xoay của hệ thống, chuyển trang/tùy chọn 200 ms |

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
