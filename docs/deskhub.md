# Hướng dẫn DeskHub

[Về trang chủ](../README.md) · [Hướng dẫn sử dụng đầy đủ](USER_GUIDE.md#deskhub) · [Triển khai truyền tải và giao diện](#triển-khai-truyền-tải-và-giao-diện)

DeskHub dùng để xem nhiều máy tính từ xa cùng lúc, sắp xếp thiết bị theo nhóm, phóng to điều khiển một máy hoặc thao tác hàng loạt. Mở từ **DeskHub** ở góc trên trái cửa sổ chính.

## Thêm và kết nối thiết bị

1. Nhấn **Thêm → Thêm bằng ID thiết bị**, nhập ID, mật khẩu và nhóm tùy chọn, rồi nhấn **Thêm và kết nối**.
2. Khi dùng kết nối IP trực tiếp, nhấn **Thêm → Thêm bằng IP**, nhập địa chỉ IP hoặc tên miền, mật khẩu kết nối IP trực tiếp 6 chữ số của máy được điều khiển và nhóm tùy chọn, rồi nhấn **Thêm và kết nối**. Cổng mặc định là `52888`, cũng có thể chỉ định cổng, ví dụ `192.168.1.20:53000` hoặc `[fd00::20]:53000`.
3. Nếu thiết bị đã trong kết nối gần đây, chọn **Thêm từ kết nối gần đây**, đánh dấu thiết bị cần rồi nhập, sau đó thiết lập kết nối qua **Chọn → Kết nối**.
4. Chỉ lưu mật khẩu khi đánh dấu “Nhớ mật khẩu”; nếu chưa lưu, kết nối sẽ nhắc nhập.

Thành viên, nhóm, thứ tự và bố cục cửa sổ được giữ. Sau khi khởi động lại ứng dụng cần kết nối thủ công. Xóa thành viên DeskHub khác với ngắt kết nối hiện tại, hãy chú ý lời nhắc xác nhận.

## Sắp xếp và xem hình ảnh

- Lọc thiết bị qua nhóm; lật trang không ngắt kết nối.
- Kéo đường phân cách lưới để điều chỉnh đồng bộ kích thước thẻ.
- Kéo thiết bị lên thiết bị khác để đổi chỗ; kéo đến mép trái/phải cửa sổ hoặc nút lật trang và dừng một chút để chuyển qua trang.
- Bật **Chế độ thu gọn** để ẩn tên và thanh công cụ quản lý; toàn màn hình mở rộng vùng hình ảnh.
- Trong lưới, hình thu nhỏ và chế độ phóng to chỉ xem, bạn thấy được con trỏ chuột của từng máy. Với máy nhiều màn hình, con trỏ chỉ hiện trên màn hình đang có chuột.
- Nhấn hình ảnh để vào chế độ phóng to chỉ xem. Hình thu nhỏ phía trên dùng chuyển thiết bị, thanh phân cách giữa dùng chỉnh kích thước hình thu nhỏ và hình chính.

## Tiếp quản và nhả điều khiển

Sau khi phóng to hình, nhấn **Tiếp quản điều khiển** thì bàn phím, chuột mới gửi đến máy từ xa. Khi điều khiển một máy, chuyển sang ứng dụng khác sẽ nhả các phím và nút chuột đang giữ trên máy từ xa; quay lại DeskHub để tiếp tục điều khiển. Nhấn **Nhả điều khiển**, nhấn **Ctrl / ⌘ + Shift + Esc** (mặc định) hoặc chuyển thiết bị để kết thúc tiếp quản. Có thể đổi hoặc tắt riêng phím tắt nhả điều khiển trong **Cài đặt → Phím tắt → DeskHub**.

Khi cả hai máy đều bật đồng bộ clipboard, hãy tiếp quản một thiết bị, sao chép tệp hoặc thư mục trong trình quản lý tệp của máy này, quay lại DeskHub rồi nhấn **Ctrl + V** (trong Finder trên macOS dùng **⌘ + V**) tại thư mục đích trên máy từ xa. Việc truyền chỉ bắt đầu khi dán. Xem trước chỉ đọc và điều khiển nhóm không nhận tệp sao chép từ máy này. Để gửi cho nhiều thiết bị, hãy dùng tính năng gửi tệp hàng loạt bên dưới.

Muốn chỉ truyền tệp, đưa chuột lên thẻ thiết bị rồi nhấn biểu tượng thư mục. Nếu chưa kết nối, sau khi xác thực xong cửa sổ tệp hai khung mở trực tiếp, không truyền hình ảnh và âm thanh. Nếu đã kết nối, thiết lập xem trước và âm thanh hiện tại được giữ. Đóng DeskHub không làm gián đoạn phiên truyền tệp độc lập.

Khi cần đầy đủ công cụ như chuyển màn hình, chế độ riêng tư, bạn có thể mở cửa sổ phiên riêng của thiết bị đã kết nối từ “Kết nối gần đây” ở cửa sổ chính. Đóng cửa sổ riêng đó không ngắt kết nối vẫn được DeskHub dùng.

## Phạm vi thao tác điều khiển nhóm

Nhấn **Bật điều khiển nhóm** trong chế độ phóng to để đồng bộ thao tác bàn phím, chuột của thiết bị hiện tại đến **mọi thiết bị đã kết nối**, gồm nhóm khác, trang khác và kết nối không hiển thị trong DeskHub. Phạm vi không bị giới hạn bởi lựa chọn hàng loạt; thiết bị mới kết nối cũng nhận đầu vào tiếp theo.

Các thiết bị nhận cùng tọa độ và phím, không tự chỉnh theo kích thước màn hình khác nhau. Trước khi bật, xác nhận danh sách kết nối và hình từng thiết bị. Nhấn “Dừng điều khiển nhóm” để trở về điều khiển một máy; nhả điều khiển, chuyển thiết bị, cửa sổ mất tiêu điểm hoặc máy điều khiển chính ngắt kết nối cũng kết thúc điều khiển nhóm.

## Kết nối, tắt tiếng và gửi tệp hàng loạt

1. Nhấn **Chọn**, đánh dấu thiết bị hoặc dùng **Chọn tất cả**.
2. Chọn **Kết nối**, **Ngắt kết nối**, hoặc mở **Thêm** để tắt tiếng, bật tiếng và gửi tệp.
3. Ngắt kết nối và gửi tệp liệt kê đối tượng thao tác, thực hiện sau xác nhận.

“Chọn tất cả” gồm mọi trang của nhóm hiện tại. Lật trang giữ lựa chọn, đổi nhóm xóa lựa chọn. Đối tượng thao tác đã gửi không đổi theo lựa chọn sau đó.

Kết nối và gửi tệp khởi động tối đa 4 thao tác cùng lúc, phần còn lại hiện “Đang xếp hàng”. Ngắt kết nối hủy thao tác đang xếp hàng của thiết bị đó; một máy chờ mật khẩu không ảnh hưởng máy khác. Xem tiến độ tệp trong cửa sổ phiên riêng tương ứng. Tác vụ hàng loạt không tiếp tục sau khởi động lại.

Kết nối DeskHub mặc định tắt tiếng. Khi cần âm thanh, thực hiện **Thêm → Bật tiếng** cho thiết bị đã chọn; phóng to hoặc tiếp quản không tự bật âm thanh. Hiện không có lệnh từ xa hay khởi động lại hàng loạt.

## Điều chỉnh độ rõ, tốc độ khung hình và băng thông

Mở **Cài đặt → DeskHub** ở cửa sổ chính, sửa rồi nhấn **Lưu**. Cài đặt áp dụng cho kết nối DeskHub hiện tại và sau đó, không ảnh hưởng kết nối thường.

| Cài đặt | Cách chọn |
| --- | --- |
| Độ phân giải tối đa | Chế độ tự động điều chỉnh theo hình thu nhỏ và hình phóng to; tăng giới hạn khi cần chi tiết, giảm khi cần tiết kiệm mạng |
| Tốc độ khung hình | Theo cài đặt thiết bị hoặc chọn 15 / 30 / 60 / 120 / 144 FPS; có thể giảm khi chủ yếu quan sát |
| Tổng băng thông | Mặc định 20 Mbps, chọn 2 / 5 / 10 / 20 / 50 / 100 Mbps; hình phóng to được ưu tiên băng thông |

Ở đây điều chỉnh hình truyền đi, không đổi độ phân giải hiển thị hệ thống từ xa. Tổng băng thông video là mục tiêu duy trì chung của kết nối DeskHub hỗ trợ tính năng này, không gồm âm thanh, truyền tệp, kết nối thường và ứng dụng cũ không hỗ trợ, cũng không phải trần cứng lưu lượng tức thời.

Máy được điều khiển hỗ trợ tính năng tương ứng tạm dừng video của thiết bị không hiển thị, khôi phục khi hiển thị lại; kết nối và âm thanh đã chủ động bật vẫn giữ. Thiết bị cũ có thể không áp dụng được tùy chọn độ phân giải, tốc độ khung hình hoặc băng thông; khi cần, cập nhật ứng dụng cả hai đầu.

## Xem trạng thái và kết thúc sử dụng

**Trạng thái mạng** phía dưới hiện trực tiếp / relay, mã hóa, tốc độ gửi nhận, độ trễ hình ảnh, tỷ lệ mất gói, độ phân giải và tốc độ khung hình của mọi thiết bị đã kết nối. Danh sách không bị giới hạn bởi nhóm và trang hiện tại. “—” nghĩa là tạm chưa có dữ liệu hợp lệ, không nhất thiết là lỗi kết nối.

**Khi đóng DeskHub, các cửa sổ điều khiển từ xa riêng đang mở vẫn giữ kết nối, kể cả khi đã thu nhỏ.** Thiết bị chỉ dùng trong DeskHub đều bị ngắt kết nối. Muốn giữ mọi kết nối, hãy thu nhỏ DeskHub.

Phiên được giữ lại trở về thiết lập hình ảnh của điều khiển từ xa thông thường, không còn chia sẻ băng thông video với DeskHub. Nếu cửa sổ riêng bị tự động tắt tiếng khi mở DeskHub, âm thanh được khôi phục khi đóng DeskHub. Phiên mà bạn đã tự chỉnh âm thanh trong lúc đó giữ lựa chọn mới nhất.

## Triển khai truyền tải và giao diện

Phần sau giải thích đăng ký xem trước, tương thích phiên bản, phân bổ băng thông và giao diện tầng dưới.

### Xem trước và tương thích


Trong chế độ độ phân giải tự động, phiên do DeskHub khởi tạo hoặc tiếp quản mặc định yêu cầu hình có cạnh dài nhất không quá 320 pixel sau thương lượng khả năng. Khi nhấn thẻ để mở rộng, yêu cầu độ phân giải theo pixel vật lý thực tế của vùng hiển thị video (gồm co giãn HiDPI); tính lại sau khi toàn màn hình, thoát toàn màn hình hoặc đổi kích thước cửa sổ, cập nhật đăng ký sau khi kích thước ổn định 200 mili giây. Về lưới hoặc chuyển thiết bị khác khôi phục kích thước hình thu nhỏ. Thiết bị không hiển thị tạm dừng video; nếu cùng thiết bị vẫn hiện trong cửa sổ luồng riêng đang hiển thị, tiếp tục truyền. Khi cùng phiên đồng thời hiện trong cửa sổ luồng riêng, yêu cầu theo kích thước lớn hơn của hai vùng video đang hiển thị để tránh xem trước nhỏ giảm độ rõ cửa sổ lớn. Chọn độ phân giải cố định hoặc gốc sẽ dùng giới hạn tương ứng; khôi phục tự động lại theo khung nhìn. Phiên khởi tạo từ trang kết nối thường và chưa do DeskHub quản lý giữ hành vi độ phân giải cũ.

Máy được điều khiển co giãn riêng từng kết nối trước mã hóa, giữ đầy đủ tỷ lệ màn hình, không phóng lớn vượt kích thước nguồn hay đổi độ phân giải hệ thống của màn hình máy đó. Chiều rộng và cao yêu cầu là giới hạn trên, thích ứng chất lượng và mạng vẫn có thể giảm kích thước gửi thực tế. Mặc định theo cài đặt tốc độ khung hình của từng phiên. Tốc độ khung hình chỉ định chỉ ảnh hưởng đăng ký DeskHub, tùy chọn chất lượng và tốc độ khung hình ban đầu của thiết bị vẫn được giữ. Âm thanh vẫn cần bật rõ.

Đăng ký 15 khung hình giữ nguyên định dạng truyền cũ; máy được điều khiển bản mới giới hạn từng luồng hiển thị ở 15 FPS trước khi mã hóa, và dùng tốc độ khung hình đó để tính bitrate cũng như ngưỡng tăng giảm độ phân giải. Các mức 15, 30, 60, 120 và 144 FPS đều hỗ trợ Ưu tiên chất lượng, Mượt và Cân bằng. Máy được điều khiển bản cũ đã hỗ trợ 15 FPS vẫn dùng Ưu tiên chất lượng ở mức này. Chỉ máy được điều khiển khai báo `supports_high_frame_rate` mới nhận yêu cầu 120 hoặc 144 FPS; các thiết bị hỗ trợ đăng ký khác được yêu cầu tối đa 60 FPS. Chỉ gửi `fps=15` cho máy từ xa khai báo `supports_deskhub_fps15`; máy từ xa v1／v2 thiếu khả năng này dùng định dạng cũ `fps=60, frame_rate=30` để về 30 FPS, bản cũ hơn chưa khai báo xem trước giữ hành vi cũ. Giao thức vẫn nhận yêu cầu 1／8 khung hình từ máy điều khiển cũ nhưng giao diện cài đặt không còn hai mức này.

Ảnh xem trước được tạo thành hình thu nhỏ có giới hạn trong callback giải mã theo hình nhận được; DeskHub đang hiển thị trình bày khung mới nhất theo nhịp làm mới UI. UI không xử lý chuyển đổi độ phân giải đầy đủ, chỉ giữ ảnh mới nhất của thiết bị đang hiển thị, đánh dấu đứng hình khi hơn 5 giây chưa cập nhật. Hình giữ tỷ lệ, hiển thị hình chữ nhật đầy đủ; ô bảng và hình có khoảng đệm, không cắt nội dung màn hình hay góc hình. Tốc độ hiển thị thực tế chịu ảnh hưởng hiệu năng thiết bị và mạng.

Khi kết nối máy được điều khiển cũ, nếu chỉ khai báo `supports_deskhub_preview`, máy điều khiển gửi đăng ký v1 cũ; nếu chưa khai báo khả năng xem trước, không gửi đăng ký, dùng chiến lược video của nó. Máy điều khiển cũ kết nối máy được điều khiển mới tiếp tục dùng độ phân giải gốc; đăng ký v1 cũng xóa giới hạn kích thước trước đó. Chỉ máy được điều khiển khai báo cả `supports_deskhub_preview` và `supports_deskhub_resolution` mới nhận yêu cầu kích thước v2; bản cũ không cam kết tiết kiệm tài nguyên bên gửi.

### Phân bổ băng thông video

“Cài đặt → DeskHub → Tổng băng thông” cấu hình ngân sách video chung cho mọi phiên DeskHub hỗ trợ thương lượng băng thông, mặc định 20 Mbps, chọn 2, 5, 10, 20, 50, 100 Mbps. Lưu áp dụng ngay, hủy không có hiệu lực, giữ sau khởi động lại; khôi phục mặc định cần lưu. Đây là ngân sách mục tiêu video duy trì, gồm phần bên gửi dành cho sửa lỗi video, truyền lại và chi phí RTP; âm thanh, truyền tệp, kết nối thường và thiết bị cũ không hỗ trợ thương lượng không tính vào, tốc độ tức thời khi gửi khung khóa và chuyển đổi có thể vượt ngân sách.

Máy điều khiển ước lượng trần nhu cầu từng thiết bị theo độ phân giải và tốc độ khung hình yêu cầu. Trước hết dành tối đa 100 Kbps cơ sở cho mỗi thiết bị đang hiển thị (chia đều nếu tổng ngân sách không đủ), rồi chia phần còn lại theo trọng số: hình mở rộng hoặc cửa sổ luồng riêng đang hiển thị có trọng số gấp 4 hình thu nhỏ. Thiết bị cùng quy cách và ưu tiên được chia gần đều; thiết bị đạt trần nhu cầu nhường phần còn lại, không bắt buộc dùng hết tổng ngân sách. Hình thu nhỏ mặc định giới hạn 320 × 320, 30 FPS có ngân sách nhu cầu 500 Kbps. Phân bổ cập nhật theo kết nối, trang, nhóm, khả năng hiển thị cửa sổ và thay đổi độ phân giải／tốc độ khung hình; cửa sổ luồng riêng và hình trong DeskHub dùng chung ngân sách thiết bị. Khi nhu cầu và tổng ngân sách không đổi, tái dùng kết quả, không tính lặp theo làm mới UI.

Sau lật trang, đổi nhóm, ẩn hoặc thu nhỏ DeskHub, phiên trong DeskHub không có hình hiển thị gửi `fps=0` để tạm dừng video, giữ kết nối và âm thanh đã chủ động bật. Khi hiển thị lại, khôi phục nhu cầu hiện tại và yêu cầu khung khóa. Chỉ phân bổ lại băng thông không làm mọi thiết bị đồng thời gửi khung khóa hay đặt lại nhịp gửi 15 FPS.

Ngân sách không đại diện kết quả đo tốc độ. Điều khiển tắc nghẽn cũ từng kết nối vẫn hoạt động; bên gửi dùng giá trị nhỏ hơn giữa băng thông mạng khả dụng và ngân sách thiết bị, rồi phân bổ lại giữa các luồng hiển thị hoạt động của thiết bị. Tốc độ dò video chịu giới hạn cùng thiết bị để tiếp tục tăng tốc sau phục hồi mạng hay mở rộng hình; giảm hạn mức hủy lần dò cũ, tạm dừng video tắt dò và gói đệm. Chỉ máy từ xa khai báo `supports_deskhub_bandwidth` mới nhận trường băng thông; bản cũ hỗ trợ xem trước nhưng không thương lượng băng thông vẫn tạm dừng video không hiển thị, bản cũ hơn giữ hành vi cũ.

### Giao thức và giao diện

`deskhub_preview` v2 trên kênh điều khiển tin cậy giữ trường `request_id`, `fps`, `quality`, `frame_rate`, `preference`, `audio` của v1, thêm số nguyên bắt buộc `width`, `height`, đơn vị pixel vật lý. Cả hai bằng 0 nghĩa là khôi phục giới hạn kích thước nguồn; nếu không, cả hai phải trong 2～16384, giá trị sai hoặc thiếu không được áp dụng. `deskhub_preview_status` trả phiên bản giao thức yêu cầu, ID yêu cầu và `accepted`. ID yêu cầu bỏ qua 0, hỗ trợ quay vòng 32 bit; yêu cầu trùng hoặc hết hạn không ghi đè cài đặt mới. Ngắt phiên xóa đăng ký và khả năng thương lượng 15 FPS, kết nối lại gửi lại nhu cầu hiện tại. Mở rộng 15 FPS thương lượng qua khả năng tùy chọn `supports_deskhub_fps15`, giữ cấu trúc trường v1／v2, dùng `fps=15, frame_rate=30`, giới hạn đầu vào thực tế 15 FPS trước mã hóa.

Mở rộng băng thông giữ v1／v2, thêm số nguyên tùy chọn `max_bitrate_bps` (0～100000000, đơn vị bps), chỉ gửi máy từ xa khai báo `supports_deskhub_bandwidth`. 0 hoặc thiếu nghĩa là bỏ giới hạn ngân sách video bổ sung; tạm dừng video vẫn dùng `fps=0`. Trường sai từ chối toàn bộ đăng ký, ngắt kết nối xóa khả năng, kết nối lại thương lượng lại. `MiniRtcUpdateVideoBitrateLimit(peer, remote_id, remote_id_size, max_bitrate_bps)` của MiniRTC đặt tổng ngân sách cho mọi luồng video của kết nối chỉ định, không đổi gửi âm thanh và dữ liệu; trả 0 nghĩa là đã vào hàng đợi điều khiển tắc nghẽn, -1 nghĩa là tham số, kết nối hoặc truyền tải không hỗ trợ.

MiniRTC thêm giao diện `MiniRtcUpdateVideoResolution(peer, remote_id, remote_id_size, width, height)`, trả 0 nghĩa là đã chấp nhận, -1 nghĩa là tham số, kết nối hoặc kiểu truyền tải không hỗ trợ. Đặt giới hạn kích thước riêng cho mọi luồng hiển thị của máy điều khiển chỉ định, bỏ kết quả mã hóa chưa gửi của cài đặt cũ khi chuyển và yêu cầu khung khóa mới; thích ứng tầng dưới cũng dùng giới hạn này làm kích thước nguồn hiệu dụng.

`MiniRtcSetVideoSendPaused(peer, remote_id, remote_id_size, paused)` và `MiniRtcSetAudioSendPaused(peer, remote_id, remote_id_size, paused)` lần lượt điều khiển mọi kênh gửi video／âm thanh của kết nối chỉ định, `true` tạm dừng, `false` khôi phục. Đặt lặp không tạo thao tác thêm; trả 0 nghĩa là chấp nhận, -1 nghĩa là tham số, kết nối hoặc kiểu truyền tải không hỗ trợ. Tạm dừng video ngăn khung mới vào mã hóa, bỏ kết quả mã hóa cũ, dọn gói video／truyền lại／sửa lỗi chờ gửi trên hàng đợi gửi, dừng dò và đệm; khôi phục yêu cầu khung khóa mới. Tạm dừng âm thanh ngăn mã hóa PCM và dọn âm thanh chờ gửi, khôi phục chỉ gửi âm thanh mới. Gói đã giao mạng không thể rút lại. API giữ kết nối, nguồn ghi hình, cài đặt tốc độ bit và chất lượng cùng kênh đa phương tiện／dữ liệu khác, không đổi trạng thái gửi cho máy điều khiển khác.

DeskHub ánh xạ `fps=0` và `audio=false` vào API trên tương ứng; tầng ứng dụng chỉ giữ tiết lưu tốc độ khung hình thấp, không còn dùng `1 bps` thay tạm dừng video hay lọc âm thanh tắt tiếng trong callback ghi. Bên nhận vẫn giữ cổng tắt tiếng và dọn hàng đợi phát để ngừng ngay âm thanh đang trên mạng. Lệnh `audio_capture` cũ cũng tắt tiếng theo kết nối trên truyền tải hỗ trợ API mới, trạng thái âm thanh đăng ký hiện có được ưu tiên; truyền tải cũ／Web không hỗ trợ API vẫn dùng dự phòng công tắc ghi âm.

## Thao tác hàng loạt và lưu cấu hình

Kết nối và gửi tệp khởi động tối đa 4 thao tác song song. Thẻ thiết bị chưa bắt đầu kết nối hiện “Đang xếp hàng”, đến lượt tự chuyển sang trạng thái kết nối thực tế. Ngắt kết nối thực hiện ngay, đồng thời hủy thao tác xếp hàng và yêu cầu kết nối lại của thiết bị đó, không chờ truyền tệp xong. Một thiết bị chờ mật khẩu không chặn máy khác; có thể nhập mật khẩu trong chế độ phóng to của thiết bị tương ứng. Trạng thái kết nối hiện trên thẻ, chi tiết truyền tệp xem trong cửa sổ luồng riêng của thiết bị.

Thao tác hàng loạt chỉ chạy lần này, không có danh sách tác vụ, lịch sử thao tác hay phục hồi sau khởi động lại. Dữ liệu thành viên và trạng thái cửa sổ (gồm chiều rộng ô chung) lưu trong `deskhub.json` và `deskhub.json.window` ở thư mục bộ nhớ đệm ứng dụng, không chứa mật khẩu thiết bị và nội dung tệp.

`deskhub.json` phiên bản 2 lưu riêng bản ghi nhóm và ID thiết bị DeskHub, dùng `device_order` tùy chọn để lưu thứ tự thủ công và lưu cấu hình sẵn độ phân giải, tốc độ khung hình cùng tổng băng thông video trong `stream_settings`. `lan_endpoints` lưu địa chỉ kết nối trực tiếp đã thêm vào DeskHub để kết nối lại. Mật khẩu kết nối trực tiếp và fingerprint khóa công khai đã nhớ do lịch sử kết nối quản lý. Cấu hình cũ không có thứ tự thủ công tiếp tục dùng cách sắp xếp cũ. Cài đặt thiếu hoặc sai dùng độ phân giải tự động và tốc độ theo thiết bị, không ảnh hưởng thành viên. 1／8 FPS đã lưu tự chuyển thành 15 FPS, giữ cấu hình sẵn độ phân giải gốc; 30／60 FPS cũ không đổi. Vẫn đọc được cấu hình phiên bản 1, giữ thành viên, nhóm và thứ tự cũ; dữ liệu cũ không ghi nguồn thêm nên không tự xóa thành viên hiện có.

Chưa có lệnh từ xa và khởi động lại hàng loạt. Năng lực đồng thời quy mô lớn thực tế cần đo bằng thiết bị thật.

## Kiểm chứng

```sh
xmake build crossdesk
xmake run slint_ui_smoke_test
xmake run crossdesk_wire_test
xmake run keyboard_state_wire_test
xmake run input_frame_test
```
