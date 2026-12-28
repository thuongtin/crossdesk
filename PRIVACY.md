# CrossDesk Privacy Policy

Last updated: December 27, 2026

[Tiếng Việt](#tiếng-việt) | [English](#english)

## Tiếng Việt

Cập nhật ngày: 27 tháng 12 năm 2026

CrossDesk coi trọng việc bảo vệ thông tin cá nhân và quyền riêng tư của bạn. Chính sách này giải thích cách chúng tôi xử lý thông tin liên quan khi cung cấp dịch vụ máy tính từ xa, cũng như cách bạn quản lý quyền đã cấp, nội dung đã lưu và yêu cầu dữ liệu. Hãy đọc và tìm hiểu chính sách trước khi sử dụng. Bản tiếng Việt này là bản dịch của chính sách gốc tiếng Trung.

### I. Phạm vi áp dụng

Chính sách này áp dụng cho ứng dụng máy tính CrossDesk, ứng dụng di động iOS, Android và HarmonyOS, cùng các dịch vụ mạng mặc định do những người bảo trì dự án CrossDesk (sau đây gọi là “chúng tôi”) cung cấp.

Nếu bạn tự triển khai hoặc dùng máy chủ do nhà vận hành khác cung cấp, nhà vận hành tương ứng chịu trách nhiệm về thông tin máy chủ xử lý, thời hạn lưu và quản lý bảo mật. Hãy tìm hiểu chính sách quyền riêng tư của họ trước khi sử dụng. Các giải thích về xử lý dữ liệu cục bộ của ứng dụng trong chính sách này vẫn áp dụng.

### II. Thông tin chúng tôi xử lý và mục đích sử dụng

**Kết nối thiết bị và xác thực danh tính.** Để đăng ký thiết bị, xác minh quyền kết nối, truy vấn trạng thái trực tuyến và thiết lập kết nối từ xa, ứng dụng và máy chủ xử lý ID thiết bị, thông tin xác thực và trạng thái trực tuyến. Máy chủ còn lưu danh tính thiết bị và thông tin kiểm tra xác thực, thời điểm trực tuyến và ngoại tuyến, phiên bản và nền tảng ứng dụng, bản ghi liên kết thiết bị, đồng thời tạo nhật ký vận hành và bảo mật cần thiết để duy trì dịch vụ, khắc phục sự cố và ngăn lạm dụng.

**Chẩn đoán sự cố.** Ứng dụng máy tính, di động và dòng lệnh lưu cục bộ một ID chẩn đoán ngẫu nhiên riêng cho từng dịch vụ signaling và gửi kèm yêu cầu khi đăng nhập. Máy chủ dùng ID này để liên kết nhật ký đăng nhập, yêu cầu điều khiển từ xa và ngắt kết nối, đồng thời cấp mã sự kiện cho yêu cầu đăng nhập và yêu cầu điều khiển từ xa. Ứng dụng giữ thông tin về lần lỗi signaling hoặc lỗi mạng gần nhất, gồm địa chỉ máy chủ, thời gian, mã lỗi và mã sự kiện nếu có, để bạn chủ động sao chép khi phản hồi. ID chẩn đoán không dùng làm thông tin xác thực truy cập.

**Thông tin mạng cần thiết.** Thiết lập kết nối, xuyên NAT và relay cần xử lý thông tin mạng như địa chỉ IP, cổng. Thông tin này dùng cho liên lạc và chẩn đoán mạng, không đồng nghĩa với truy cập quyền vị trí của thiết bị. Dịch vụ kết nối, dịch vụ relay và yêu cầu mạng có thể tạo nhật ký tương ứng.

**Đồng bộ thời gian qua mạng (tùy chọn).** Tùy chọn “Dùng thời gian mạng của bên thứ ba” trên ứng dụng máy tính mặc định tắt. Khi bật, nếu cho phép kết nối bằng ID và không dùng proxy, ứng dụng gửi yêu cầu Roughtime tới các dịch vụ thời gian của bên thứ ba `time.txryan.com`, `rough.time.nl` và `roughtime.gnpk.zip`. Các dịch vụ này thấy được địa chỉ IP nguồn. Yêu cầu không chứa ID thiết bị, mật khẩu hay nội dung phiên. Kết quả thời gian chỉ giữ trong bộ nhớ.

**Nội dung phiên từ xa.** Sau khi bạn bắt đầu hoặc chấp nhận kết nối từ xa, phần mềm truyền hình ảnh, âm thanh, thao tác bàn phím và chuột, văn bản clipboard và tệp giữa các thiết bị tham gia phiên, tùy tính năng sử dụng. Nội dung phiên có thể chứa thông tin cá nhân hoặc công việc; hãy chỉ kết nối thiết bị bạn sở hữu hoặc được phép sử dụng, quản lý nội dung chia sẻ theo nhu cầu.

Lần đầu kết nối tới mỗi thiết bị từ xa, chuyển tiếp micrô mặc định tắt. Sau khi bạn tự bật và chia sẻ thành công, máy điều khiển ghi nhớ lựa chọn này cho thiết bị đó ngay trên máy, và ở lần kết nối sau tới thiết bị đó sẽ tự thử thu lại và gửi âm thanh micrô. Nếu bạn tự tắt chia sẻ thì lần kết nối sau vẫn giữ tắt. Ngắt kết nối hoặc chuyển sang chế độ chỉ xem sẽ dừng thu nhưng vẫn giữ lựa chọn lần trước. Ứng dụng di động Android, iOS và HarmonyOS chỉ chia sẻ khi đang ở foreground và đã được cấp quyền micrô; chuyển về nền thì dừng thu.

**Kiểm tra phiên bản.** Ứng dụng máy tính lấy thông tin phiên bản sau khi khởi động; ứng dụng iOS và Android lấy thông tin phiên bản máy tính mới nhất sau khi kết nối thành công và nhận thông tin phiên bản từ xa để nhắc nâng cấp. Yêu cầu này không mang ID thiết bị hoặc số phiên bản từ xa, nhưng dịch vụ mạng xử lý thông tin mạng cần thiết để hoàn tất yêu cầu.

CrossDesk không tích hợp phân phối quảng cáo, theo dõi quảng cáo hoặc phân tích hành vi người dùng. Ứng dụng không chủ động tải lên nhật ký chẩn đoán, báo cáo sự cố hay dữ liệu phân tích hành vi người dùng. Khi chủ động gửi sự cố hoặc nhật ký cho chúng tôi, hãy xóa thông tin cá nhân và thông tin xác thực kết nối không liên quan trước.

### III. Truyền dữ liệu và các dịch vụ liên quan

Chúng tôi cung cấp dịch vụ đăng ký thiết bị, thương lượng kết nối, relay và kiểm tra phiên bản. Ngay cả khi bạn dùng dịch vụ kết nối self-host, ứng dụng vẫn truy cập dịch vụ phiên bản do chúng tôi cung cấp theo các điều kiện đã nêu.

Nội dung phiên từ xa ưu tiên truyền trực tiếp giữa thiết bị tham gia, khi cần sẽ qua relay server được cấu hình. Dịch vụ relay dùng để chuyển tiếp theo thời gian thực, không cung cấp ghi hình phiên hay lưu trữ tệp. Ảnh xem trước và tệp nhận được lưu cục bộ trên ứng dụng được xử lý theo các phần liên quan trong chính sách này.

Máy chủ self-host do nhà vận hành bạn chọn quản lý. Sau khi đổi máy chủ kết nối, nhà vận hành tương ứng sẽ xử lý đăng ký thiết bị, thương lượng kết nối và dữ liệu chuyển tiếp.

### IV. Lưu thông tin và biện pháp bảo mật

**Dữ liệu cục bộ của ứng dụng.** Phần mềm lưu cài đặt kết nối, tùy chọn người dùng, lịch sử kết nối gần đây và nhật ký vận hành cần thiết trên máy này để hỗ trợ sử dụng sau và khắc phục sự cố. Thông tin đăng nhập máy này và mật khẩu kết nối từ xa bạn chọn ghi nhớ trên iOS được lưu trong chuỗi khóa hệ thống, không đồng bộ qua Chuỗi khóa iCloud; thông tin đăng nhập máy này trong tùy chọn cũ được xóa sau khi chuyển thành công vào chuỗi khóa.

Trên Android, danh tính thiết bị và mật khẩu truy cập bạn chọn lưu được mã hóa bằng khóa Android Keystore rồi lưu trên máy này; dữ liệu cục bộ ứng dụng không nằm trong bản sao lưu thiết bị.

**Tự động mở khóa Windows trên thiết bị di động.** Trên Android, iOS / iPadOS và HarmonyOS di động, bạn có thể chọn riêng “Tự đăng nhập lần sau” trong cửa sổ mở khóa. Sau khi Windows xác minh thành công, ứng dụng gắn mật khẩu màn hình khóa với tài khoản đó. Bạn cũng có thể sửa mật khẩu kết nối và mật khẩu màn hình khóa đã lưu trên máy này trong mục kết nối gần đây. Hai loại mật khẩu được lưu riêng trong kho bảo mật của máy này. Mật khẩu màn hình khóa chưa gắn với tài khoản chỉ được gửi sau khi bạn xác nhận lúc mở khóa. Lần sau khi kết nối tới cùng thiết bị và tài khoản từ nền trước, ứng dụng mã hóa mật khẩu rồi gửi tới thiết bị đó để yêu cầu mở khóa. Xóa bản ghi kết nối gần đây cũng xóa mật khẩu màn hình khóa tương ứng.

**Ảnh xem trước màn hình từ xa.** iOS và Android mặc định không lưu ảnh xem trước màn hình từ xa. Chỉ sau khi bạn bật riêng và xác nhận trong “Cài đặt → Quyền riêng tư”, từ lần kết nối tiếp theo, mỗi lần kết nối mới lưu một ảnh màn hình từ xa để xem trước kết nối gần đây. Ảnh xem trước chỉ lưu trên máy này, không tải lên và được đặt không đưa vào bản sao lưu thiết bị. Bạn có thể xóa riêng ảnh xem trước; tắt lưu hoặc rút lại chấp thuận quyền riêng tư cũng xóa ảnh hiện có. Ảnh được bản cũ lưu mà chưa có lựa chọn này sẽ được dọn sau khi nâng cấp.

**Tệp nhận được.** Tệp nhận trên iOS lưu trong thư mục tệp của ứng dụng này; bạn có thể quản lý hoặc xóa bằng ứng dụng “Tệp” của hệ thống. Xóa ảnh xem trước không xóa tệp nhận hay lịch sử kết nối gần đây.

**Bản ghi máy chủ.** Để hỗ trợ kết nối lại, vận hành dịch vụ và điều tra bảo mật, danh tính, trạng thái, bản ghi liên kết thiết bị và nhật ký vận hành có thể tiếp tục được lưu sau khi kết nối kết thúc. Phạm vi và thời hạn lưu chịu ràng buộc bởi nhu cầu vận hành dịch vụ, quy tắc triển khai và yêu cầu lưu giữ áp dụng. Bạn có thể dùng thông tin liên hệ dưới đây để hỏi về thông tin liên quan thiết bị của mình và thời hạn lưu hoặc yêu cầu xóa. Rút lại chấp thuận quyền riêng tư, xóa lịch sử cục bộ hoặc gỡ ứng dụng không tự xóa bản ghi máy chủ đã tạo; nhật ký, bản sao lưu và ảnh chụp nhanh cần được kiểm tra và xử lý riêng.

iOS bảo vệ dữ liệu cục bộ tương ứng bằng chuỗi khóa hệ thống và cơ chế bảo vệ tệp; kết nối signaling mặc định xác minh chứng chỉ TLS. Hãy bảo quản thiết bị và thông tin xác thực kết nối, tránh chia sẻ mật khẩu truy cập cho người không liên quan.

Kết nối signaling mặc định trên Android và HarmonyOS di động cũng xác minh chứng chỉ TLS.

HarmonyOS di động dùng Asset Store hệ thống để mã hóa và lưu danh tính thiết bị cùng mật khẩu truy cập bạn chọn lưu, cấm rõ việc đồng bộ thông tin xác thực giữa các thiết bị. Cài đặt và lịch sử kết nối tách riêng theo máy chủ. Xem trước từ xa mặc định tắt; sau khi xác nhận riêng, từ lần kết nối sau lưu một ảnh 640×360; ảnh ở bộ nhớ đệm riêng của ứng dụng, không tải lên, có thể xóa bất kỳ lúc nào và cũng có thể bị hệ thống thu hồi. Tắt xem trước hoặc rút lại quyền kết nối mạng sẽ xóa ảnh xem trước. Tệp nhận lưu trong thư mục riêng của ứng dụng; bạn có thể xuất qua trình chọn tệp hệ thống trong phiên.

### V. Quyền trên thiết bị di động và lựa chọn cấp quyền

**Chấp thuận quyền riêng tư.** Khi dùng iOS, Android và HarmonyOS di động lần đầu hoặc nâng cấp từ bản cũ chưa cung cấp lựa chọn này, bạn cần đọc chính sách, chủ động đánh dấu chọn và nhấn đồng ý trước khi ứng dụng đăng ký danh tính máy này, kết nối dịch vụ signaling và truy vấn trạng thái trực tuyến thiết bị. Nếu từ chối, bạn vẫn xem được cài đặt, chính sách quyền riêng tư ngoại tuyến và lịch sử kết nối cục bộ, tính năng kết nối từ xa tạm không khả dụng. Khi chưa chấp thuận, mở lại ứng dụng hoặc trở về từ nền sẽ nhắc lại.

**Rút lại sự đồng ý.** Bạn có thể xem chính sách quyền riêng tư, trạng thái chấp thuận hoặc rút lại chấp thuận trong “Cài đặt → Quyền riêng tư → Quyền riêng tư và sự đồng ý”. Ứng dụng dừng phiên từ xa, kết nối signaling và kiểm tra phiên bản, tắt và xóa ảnh xem trước cục bộ. Cần đồng ý lại trước khi dùng lại tính năng kết nối; đồng ý lại không tự bật lưu ảnh xem trước. Việc rút lại không ảnh hưởng xử lý thông tin đã diễn ra trước đó, cũng không đồng nghĩa xóa dữ liệu máy chủ.

**Quyền hệ thống và tính năng phiên.** Ứng dụng iOS đóng vai trò máy điều khiển nhận hình ảnh và âm thanh máy tính từ xa, không thu màn hình hay camera máy này. Quyền truy cập mạng cục bộ dùng để kết nối thiết bị trong mạng cục bộ; bạn có thể quản lý trong cài đặt hệ thống. Tệp gửi được chọn qua trình chọn tệp hệ thống, không yêu cầu mở toàn bộ thư viện tệp.

Ứng dụng Android cũng đóng vai trò máy điều khiển nhận hình ảnh và âm thanh từ xa, không thu màn hình hay camera máy này. Gửi và lưu tệp qua trình chọn tệp hệ thống, không yêu cầu mở toàn bộ thư viện tệp.

**Clipboard văn bản trên điện thoại và máy tính bảng (iOS, iPadOS, Android và HarmonyOS).** Khi điều khiển từ xa, đồng bộ tự động hai chiều mặc định bật. Bạn có thể tắt đồng bộ trước khi kết nối trong “Cài đặt → Clipboard” hoặc trong phiên qua “Menu nổi → Clipboard” để chuyển sang truyền thủ công. Ứng dụng nhớ lựa chọn của bạn trên máy này. Khi bật đồng bộ, bắt đầu từ lần sao chép kế tiếp, lúc ở foreground CrossDesk gửi văn bản mới sao chép trên máy này tới máy từ xa và ghi đè clipboard hệ thống của máy này bằng văn bản từ xa nhận được. Văn bản sao chép trong ứng dụng khác có thể chứa thông tin nhạy cảm và cũng được gửi khi bạn quay lại CrossDesk. Ở nền và khi dùng hình trong hình, ứng dụng tạm dừng tự động đọc và ghi clipboard máy này. Khi chỉ xem, đồng bộ dừng; sau khi khôi phục điều khiển, đồng bộ tiếp tục từ lần sao chép kế tiếp theo cài đặt đã lưu. Khi ngắt kết nối, đồng bộ dừng và văn bản từ xa được lưu đệm trong ứng dụng bị xóa; nội dung trong clipboard hệ thống do hệ điều hành quản lý.

Phiên từ xa Android ưu tiên hình trong hình hệ thống để tiếp tục hiển thị hình ảnh khi bạn chuyển ứng dụng. Khi hình trong hình không khả dụng, dịch vụ foreground và thông báo kết nối giữ kết nối từ xa bạn đã thiết lập; ở nền, tạm dừng hiển thị hình ảnh cục bộ và phát âm thanh, không yêu cầu quyền cửa sổ nổi. Thông báo cho phép quay lại phiên hoặc ngắt kết nối; CPU wake lock giữ CPU hoạt động trong thời gian phiên ở nền, được nhả khi trở lại màn hình hoặc kết thúc phiên. Bạn có thể ngắt trong ứng dụng hoặc thông báo kết nối; xóa tác vụ ứng dụng cũng kết thúc phiên và dịch vụ duy trì kết nối.

Điện thoại và máy tính bảng HarmonyOS chỉ làm máy điều khiển, không yêu cầu quyền ghi màn hình, gửi sự kiện bàn phím/chuột hay camera máy này. Bạn chọn tệp qua bộ chọn tệp của hệ thống. Khi bật đồng bộ, lần đầu phát hiện văn bản mới sao chép, ứng dụng mới xin quyền đọc clipboard. Nếu chưa cấp quyền, văn bản của máy này không tự gửi đi, bạn vẫn có thể nạp thủ công bằng nút dán của hệ thống. Muốn ngăn văn bản từ xa ghi vào clipboard máy này, hãy tắt đồng bộ.

Trên điện thoại và máy tính bảng HarmonyOS, phiên đã thiết lập ưu tiên hình trong hình hệ thống khi về nền, có điều khiển tắt tiếng; nếu không khả dụng thì yêu cầu tác vụ nền truyền dữ liệu và hiện thông báo hệ thống. Nếu hệ thống không cho phép hoặc dừng tác vụ nền trong khi hình trong hình không khả dụng, phiên sẽ ngắt. Chuyển về nền nhả phím từ xa; ứng dụng rảnh ở nền không giữ kết nối signaling. Sau khi cấp quyền kết nối mạng, ứng dụng kiểm tra phiên bản HarmonyOS máy này ở foreground và kiểm tra phiên bản từ xa sau kết nối; yêu cầu phiên bản không mang danh tính thiết bị hay phiên bản từ xa.

Ứng dụng và thành phần liên lạc dùng siêu dữ liệu tệp cục bộ, tùy chọn ứng dụng và giao diện thời gian để truyền tệp, lưu cài đặt và đo thời gian mạng, không dùng thông tin này để tạo fingerprint thiết bị hay theo dõi quảng cáo.

### VI. Yêu cầu truy vấn và xóa

Bạn có thể quản lý lịch sử kết nối gần đây cục bộ, ảnh xem trước đã lưu và tệp nhận được. Xóa một bản ghi kết nối gần đây cũng xóa ảnh xem trước và mật khẩu kết nối từ xa đã lưu của nó.

Để truy vấn, nhận bản tóm tắt dữ liệu hoặc xóa bản ghi liên quan thiết bị của bạn trong dịch vụ mặc định, hãy liên hệ qua email dưới đây, nêu ID thiết bị và phạm vi yêu cầu. Để tránh tiết lộ hoặc xóa trái phép, chúng tôi xác minh quyền của người yêu cầu; không gửi mật khẩu truy cập, khóa riêng hoặc thông tin xác thực nhạy cảm khác qua email.

Sau khi xóa danh tính thiết bị trên máy chủ, danh tính gốc và thông tin xác thực tương ứng mất hiệu lực; kết nối lại có thể đăng ký thành thiết bị mới. Xóa bản ghi cơ sở dữ liệu không có nghĩa nhật ký, bản sao lưu hoặc nội dung đã nhận trên thiết bị khác cũng bị xóa. Khi dùng dịch vụ self-host, hãy gửi yêu cầu dữ liệu máy chủ đến nhà vận hành máy chủ tương ứng.

### VII. Thay đổi chính sách và thông tin liên hệ

Chính sách này có thể cập nhật theo thay đổi tính năng và cách cung cấp dịch vụ; nội dung mới và ngày cập nhật sẽ công bố trong chính sách quyền riêng tư. Bạn có thể xem văn bản chính sách hiện đi kèm ứng dụng trong cài đặt bất kỳ lúc nào.

Nếu có thắc mắc về chính sách này hoặc việc xử lý thông tin cá nhân, hãy liên hệ:

Email: [junkun.di@hotmail.com](mailto:junkun.di@hotmail.com)

---

## English

Updated: December 27, 2026

CrossDesk respects your privacy. This policy explains how information is processed when we provide remote desktop services and how you can manage consent, locally saved content and data requests. Please read this policy before using the software.

### 1. Scope

This policy applies to the CrossDesk desktop, iOS, Android and HarmonyOS mobile clients and the default network services provided by the CrossDesk project maintainers ("we" or "us").

If you deploy your own server or choose a server provided by another operator, that operator is responsible for its data processing, retention and security practices. Please review its privacy policy before use. The descriptions of local client data processing in this policy still apply.

### 2. Information processed and its purposes

**Device connections and authentication.** To register devices, verify connection permissions, query availability and establish remote connections, the clients and server process device IDs, authentication information and presence. The server also retains device identity and authentication verification records, online and offline times, client versions and platforms, and device associations. Necessary operational and security logs support service operation, troubleshooting and abuse prevention.

**Diagnostics.** Desktop, mobile, and command-line clients store a separate random diagnostic ID for each signaling service and send it during login. The server uses the ID to correlate login, remote connection and disconnect logs. Login and remote connection requests also receive event references. The client keeps details of its latest signaling or network failure, including the server, time, error code and available event reference, for you to copy when reporting a problem. Diagnostic IDs have no authentication privileges.

**Necessary network information.** Connections, network address translation traversal and relay forwarding require IP addresses, ports and other network information. This supports communication and network diagnostics and does not involve reading the device's location permission. Connection services, relay services and network requests may generate related logs.

**Optional network time.** The desktop setting **Use third-party network time** is off by default. When enabled with ID connections allowed and no proxy configured, the client sends Roughtime requests to `time.txryan.com`, `rough.time.nl`, and `roughtime.gnpk.zip`. These providers can see the source IP address. Requests contain no device IDs, passwords, or session content. The client keeps time results in memory only.

**Remote-session content.** After you initiate or accept a remote connection, the software transfers content between participating devices according to the features used. This includes screens, audio, keyboard and mouse input, clipboard text and files. Such content may contain personal or work information. Connect only to devices you own or are authorized to access, and manage shared content accordingly.

Microphone forwarding is off the first time you connect to each device. After you turn it on and successfully share audio, the controller saves your choice locally for that device. It will try to resume capturing and sending microphone audio the next time you connect to that device. Turn sharing off to keep it off on future connections. Disconnecting or switching to view-only mode stops capture without changing your saved choice. On Android, iOS and HarmonyOS, sharing requires microphone permission and stops when the app enters the background.

**Version checks.** The desktop client retrieves release information after startup. After connecting and receiving the remote host's version, the iOS and Android clients retrieve the latest desktop release information to suggest updates. These requests do not contain device IDs or the remote host's version, but the service processes network information necessary to complete the request.

CrossDesk does not integrate advertising, advertising tracking or behavioral analytics. The clients do not proactively upload diagnostic logs, crash reports or behavioral analytics data. If you choose to submit an issue or logs, remove unrelated personal information and connection credentials first.

### 3. Data transmission and related services

We provide device registration, connection negotiation, relay forwarding and version checks. Even when you use a self-hosted connection service, the client still accesses our version service under the conditions described above.

Remote-session content is transmitted directly between participating devices where possible, or through the configured relay server when needed. The relay service forwards content in real time and does not provide session recording or file archiving. Locally saved previews and received files are handled as described in this policy.

Self-hosted servers are managed by the operator you choose. If you change the connection server, the corresponding operator will process device registration, connection negotiation and relay data.

### 4. Storage and security measures

**Local client data.** The software stores connection settings, preferences, recent connections and necessary operational logs on the device for subsequent use and troubleshooting. On iOS, local login credentials and remote connection passwords you choose to remember are stored in the system Keychain without iCloud Keychain synchronization. Legacy local login credentials in preferences are removed after successful migration to the Keychain.

On Android, device identities and access passwords you choose to save are encrypted with Android Keystore keys and stored locally. The app's local data is excluded from device backups.

**Automatic Windows unlock on mobile.** On Android, iOS, iPadOS and HarmonyOS mobile, you can select “Sign in automatically next time” in the unlock dialog. After Windows accepts the password, the app links it to that account. You can also edit the saved connection and lock-screen passwords in recent connections. The app keeps them separately in local secure storage. If the lock-screen password is not yet linked to an account, the app asks you to confirm before sending it. When you reconnect to the same device and account in the foreground, the app sends the encrypted password to that device to request an unlock. Removing the recent connection also deletes its saved Windows password.

**Remote desktop previews.** Saving previews is off by default on iOS and Android. Only after you separately enable and confirm it in Settings → Privacy will the app save one remote frame per connection, starting with the next connection, for recent-connection previews. Previews remain local, are not uploaded and are marked as excluded from device backups. You can clear them separately. Disabling saving or withdrawing network consent also clears them. Previews saved by older versions without this choice are cleared on upgrade.

**Received files.** Received files on iOS are stored in the app's file directory and can be managed or deleted through Files. Clearing previews does not delete received files or recent-connection records.

**Server records.** Device identities, presence, associations and operational logs may remain after a connection ends to support reconnection, service operation and security troubleshooting. Their scope and retention depend on operational needs, deployment rules and applicable retention requirements. You can contact us below to ask about records and retention periods related to your device or request deletion. Withdrawing network consent, deleting local records or uninstalling the client does not automatically delete existing server records. Logs, backups and snapshots require separate review and handling.

On iOS, the system Keychain and file protection mechanisms protect the relevant local data, and default signaling connections validate TLS certificates. Keep your devices and connection credentials secure and avoid sharing access passwords with unrelated people.

Default signaling connections on Android and HarmonyOS mobile also validate TLS certificates.

HarmonyOS mobile uses the system Asset Store to encrypt device identities and saved access passwords, with cross-device credential synchronization disabled. Settings and connection records are scoped to the server. Remote previews are off by default. After separate confirmation, one 640×360 preview is saved per connection starting with the next connection. Previews remain in private app cache, are never uploaded, can be cleared and may be reclaimed by the system. Disabling previews or withdrawing network consent clears them. Received files remain in private app storage and can be exported through the system document picker during the session.

### 5. Mobile permissions and consent choices

**Privacy authorization.** On first use of iOS, Android or HarmonyOS mobile, or when upgrading from a version without this choice, you must read this policy, actively select the checkbox and agree before the client registers a local identity, connects to signaling or queries device presence. If you decline, settings, the offline policy and local connection history remain available, while remote connections are unavailable. Without consent, reopening the app or returning from the background presents the notice again.

**Withdrawal.** You can review the privacy policy and your authorization status or withdraw consent in Settings → Privacy → Privacy and Authorization. The client stops remote sessions, signaling and version checks, disables preview saving and clears local previews. Consent is required again before reconnecting. Agreeing again does not automatically enable preview saving. Withdrawal does not undo processing that already occurred or delete server data.

**System permissions and session features.** The iOS client receives remote computer screens and audio as a controller; it does not capture the local screen or camera. Local network access supports connections to devices on your network and can be managed in system settings. File sending uses the system document picker without requiring access to the entire file library.

The Android client also receives remote screens and audio as a controller and does not capture the local screen or camera. Sending and saving files uses the system document picker without requiring access to the entire file library.

**Clipboard text on iOS, iPadOS, Android and HarmonyOS phones and tablets.** Automatic two-way sync is on by default during remote control. To use manual transfers, turn sync off in **Settings → Clipboard** before connecting or in **Clipboard** in the floating menu during a session. CrossDesk saves your choice on this device. Sync starts with the next copy. While CrossDesk is in the foreground, it sends newly copied text to the remote computer and replaces your system clipboard with newly received text. Text copied in another app may contain sensitive information and is sent when you return to CrossDesk. Automatic clipboard access pauses in the background and in picture-in-picture. View-only mode stops sync. When you resume control, your saved setting applies starting with the next copy. Disconnecting stops sync and clears the remote text cached in the app. The operating system manages the contents of the system clipboard.

Android remote sessions prefer system picture-in-picture to continue displaying video when you switch apps. If picture-in-picture is unavailable, a foreground service and connection notification maintain the remote connection you have established. Local video rendering and audio playback pause in the background; no overlay permission is requested. Notification permission provides return and disconnect actions. A CPU wake lock helps maintain the connection while the session is backgrounded and is released on foreground return or session end. You can disconnect in the app or its connection notification; removing the app task also ends the session and its foreground service.

HarmonyOS phones and tablets act only as controllers and do not request local screen recording, input injection or camera permissions. You choose files through the system file picker. When sync is on, CrossDesk requests permission to read the clipboard as needed when it first detects newly copied text. Without permission, local text is not sent automatically. You can still use the system paste button to load it manually. Turn off sync to prevent incoming text from replacing your clipboard.

On HarmonyOS phones and tablets, an established session prefers system picture-in-picture with a mute control when backgrounded. If unavailable, the app requests a data-transfer background task with a system notification. The session ends if the system disallows or stops that task while picture-in-picture is unavailable. Backgrounding releases remote keys; idle background sessions do not retain signaling. After network consent, the foreground app checks the local HarmonyOS version and checks the remote version after connection. These requests contain neither device identity nor the remote version.

The app and its communication components use local file metadata, preferences and timing APIs for file transfer, settings and network timing, not for device fingerprinting or advertising tracking.

### 6. Access and deletion requests

You can manage local recent connections, saved previews and received files. Removing a recent connection also removes its preview and remembered remote connection password.

To request access to information, a data summary or deletion of records associated with your device in the default service, contact the email address below with the device ID and scope of your request. We verify the requester's authority to avoid unauthorized disclosure or deletion. Do not send access passwords, private keys or other sensitive credentials by email.

Deleting a server-side device identity invalidates that identity and its credentials; reconnecting may register a new device. Deleting database records does not mean that logs, backups or content already received by other devices are also deleted. For a self-hosted service, direct server-side data requests to its operator.

### 7. Policy changes and contact

This policy may be updated as features and services change. Updated text and its date will be published in the privacy policy. You can review the policy bundled with your app in its settings at any time.

For questions about this policy or the processing of personal information, contact:

Email: [junkun.di@hotmail.com](mailto:junkun.di@hotmail.com)
