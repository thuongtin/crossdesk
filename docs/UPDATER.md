# Cập nhật CrossDesk

[Về trang chủ](../README.md) · [Cài đặt và cập nhật](USER_GUIDE.md#settings) · [Biên dịch và phát hành](#biên-dịch-và-phát-hành-trình-nâng-cấp)

Ứng dụng máy tính kiểm tra phiên bản khi khởi động, sau đó cứ 6 giờ kiểm tra lại một lần. Bạn cũng có thể kiểm tra thủ công tại **Menu chính → Giới thiệu → Kiểm tra cập nhật**.

## Tự tải và cài khi rảnh

Bản cài đặt trên máy tính có hỗ trợ cập nhật trong ứng dụng bật sẵn **Tự động tải bản cập nhật**. Khi nâng cấp từ bản cũ chưa có tùy chọn này, tùy chọn cũng được bật sẵn; lựa chọn đã lưu được giữ nguyên. Muốn tắt, vào **Menu chính → Cài đặt → Chung → Khởi động và chạy nền**, tắt tùy chọn rồi nhấn **Lưu**.

Khi tự tải, góc dưới bên phải cửa sổ chính hiện thanh tiến độ và phần trăm; nhấn vào đó để xem chi tiết bản cập nhật. Khi tải xong và gói cài đặt qua kiểm tra, góc dưới bên phải đổi thành **Cài phiên bản mới**. Nhấn vào đó để mở ngay cửa sổ xác nhận cài đặt.

Tải nền và cài thủ công trên macOS, Windows và Linux dùng chung một logic tải. Khi máy chủ hỗ trợ tải theo đoạn, ứng dụng tự điều chỉnh số kết nối song song theo tốc độ thực tế, tối đa 8 phân đoạn cùng lúc. Khi máy chủ không hỗ trợ, ứng dụng tải cả gói qua một kết nối. Tiến độ đạt 100% nghĩa là kích thước và SHA-256 của gói cài đặt đều đã qua kiểm tra.

Khi việc tự tải nền bị gián đoạn do lỗi mạng tạm thời hoặc máy chủ giới hạn tần suất, CrossDesk xóa tệp tải dở rồi lần lượt chờ 1, 5, 15, 30 phút để tải lại cả gói. Sau đó, mỗi lần thất bại sẽ chờ 6 giờ. Nếu máy chủ yêu cầu chờ lâu hơn qua `Retry-After`, ứng dụng theo thời gian máy chủ chỉ định. Trong thời gian chờ, bạn vẫn có thể thử lại thủ công.

Tắt tự tải hoặc khi bản cập nhật bị thu hồi sẽ hủy việc chờ. Khi phát hiện bản cập nhật hợp lệ mới hơn, ứng dụng tải ngay phiên bản mới; khởi động lại ứng dụng cũng kiểm tra cập nhật lại. Lỗi xác minh chữ ký hoặc hash, lỗi ghi tệp, lỗi cài đặt hoặc cấp quyền sẽ không tự thử lại.

**macOS và Linux** chỉ có tự tải. Trên macOS, bạn xác nhận cài trong CrossDesk; cập nhật trong ứng dụng không hỏi mật khẩu quản trị viên, xem [Cài đặt bản cập nhật](#cài-đặt-bản-cập-nhật). Trên Linux, bạn xác nhận cài rồi cấp quyền theo lời nhắc của hệ thống. Kể cả khi cấu hình cũ từng bật cài khi rảnh, ứng dụng cũng không tự cài hay tự mở cửa sổ cấp quyền.

Chỉ **Windows** có công tắc riêng **Tự cài bản cập nhật khi rảnh**, mặc định tắt. Bảng dưới liệt kê cách kết hợp hai tùy chọn trên Windows.

| Tự động tải bản cập nhật | Tự cài bản cập nhật khi rảnh | Sau khi phát hiện bản mới xác minh được |
| --- | --- | --- |
| Tắt | Tắt | Báo có bản mới, chỉ tải sau khi bạn xác nhận cài |
| Bật | Tắt | Tải và kiểm tra ngay trong nền, chờ bạn xác nhận cài (mặc định) |
| Tắt | Bật | Tải và cài sau 5 phút rảnh liên tục |
| Bật | Bật | Tải và kiểm tra trong nền trước, rồi cài sau 5 phút rảnh liên tục |

“Rảnh” ở đây tính theo cách dùng CrossDesk. Đang kết nối, đang điều khiển hoặc bị điều khiển, thao tác hàng loạt trên DeskHub, truyền tệp và đang sửa cài đặt đều làm hoãn việc cài. Có hoạt động trong lúc chờ thì tính giờ lại từ đầu. Nếu có kết nối hoặc lượt truyền mới trong lúc chuẩn bị tự cài, ứng dụng hủy lần cài này. Windows không tự cài khi chưa xác nhận được trạng thái tiến trình chủ chạy nền.

Nhấn **Hủy** trong cửa sổ cập nhật để bỏ qua việc tự cài gói cập nhật này trong lần chạy hiện tại; việc tải nền đã bật vẫn tiếp tục. Có thể mở lại chi tiết bản cập nhật trong **Giới thiệu** để xem tiến độ tải hoặc cài thủ công. Riêng việc tải không đóng CrossDesk. Trên Windows và Linux, việc cài vẫn cần hệ thống cấp quyền; macOS không hỏi mật khẩu quản trị viên. Cài xong CrossDesk sẽ khởi động lại.

## Cài đặt bản cập nhật

1. Lưu nội dung đang sửa trên máy từ xa, chờ truyền tệp hoàn tất. Cài đặt sẽ ngắt kết nối.
2. Nhấn **Cài đặt bản cập nhật** và xác nhận. Ứng dụng kiểm tra lại gói cài đặt đã tải; chỉ tải lại khi chưa có bản lưu tạm hợp lệ.
3. Cấp quyền cài đặt theo lời nhắc hệ điều hành (Windows, Linux). Trên macOS, các bản phát hành sau
   v1.7.10-2 không bao giờ hỏi mật khẩu quản trị viên khi cập nhật trong ứng dụng: helper cập nhật cài
   cùng gói nhận việc cài; khi helper không dùng được (bị tắt trong Login Items hoặc bị trình dọn dẹp như
   Mole gỡ), CrossDesk thay ứng dụng tại chỗ nếu làm được bằng quyền của bạn, còn không thì báo cách sửa.
   Lần cập nhật **từ** một bản cũ hơn lên vẫn do trình nâng cấp của bản cũ chạy, nên có thể hỏi mật khẩu
   một lần như trước (từ v1.7.7-6 trở về trước, hoặc khi helper bị gỡ hay bị tắt). Xem
   [Helper cập nhật trên macOS](#helper-cập-nhật-trên-macos).
4. Cài xong, chờ CrossDesk mở lại, xác nhận phiên bản trong “Giới thiệu”, rồi kết nối lại máy từ xa.

Trên macOS / Linux, hủy cấp quyền ở giai đoạn chuẩn bị giữ chương trình và kết nối cũ. Tải xuống hoặc xác minh thất bại không đóng chương trình chính, bạn có thể kiểm tra mạng rồi thử lại.

## Vì sao chỉ có nút tải xuống

Các trường hợp sau cần cài thủ công:

- Dùng bản portable hoặc bản tự biên dịch chưa cấu hình khóa công khai xác minh cập nhật.
- Vị trí cài không được cập nhật trong ứng dụng hỗ trợ.
- Gói phát hành hiện tại không có thông tin cập nhật đã ký khả dụng hoặc xác minh không thành công.

Tải gói cài đầy đủ khớp hệ thống và kiến trúc của bạn từ [trang Releases của CrossDesk Postcard](https://github.com/thuongtin/crossdesk/releases), đóng CrossDesk rồi cài. Giữ loại cài đặt cũ; chọn bản Linux thường hoặc màn hình ảo theo nhu cầu thực tế.

Không cài gói từ trang web hay trang Releases của dự án gốc `kunkundi/crossdesk`: gói đó thay bản
Postcard bằng bản upstream, mất cấu hình máy chủ báo hiệu nội bộ và nguồn cập nhật của bản fork.

## Lưu ý từng nền tảng

| Nền tảng | Cách cập nhật và yêu cầu |
| --- | --- |
| Bản cài đặt Windows | Dùng gói đầy đủ cập nhật chương trình chính, dịch vụ và trình trợ giúp; cần quyền quản trị viên |
| Bản Windows portable | Tải và giải nén gói portable đầy đủ; nếu đã đăng ký dịch vụ, còn cần cập nhật thư mục dịch vụ trỏ đến, xem [quản lý dịch vụ](USER_GUIDE.md#windows-service-development-update) |
| macOS | `/Applications/CrossDesk.app` hỗ trợ tự tải; cài cần bạn xác nhận trong ứng dụng. Vị trí khác cài PKG thủ công. Sau v1.7.10-2, cập nhật trong ứng dụng không bao giờ hỏi mật khẩu quản trị viên: dùng helper cập nhật, hoặc thay ứng dụng tại chỗ khi quyền người dùng đủ, không thì báo cách sửa. Cập nhật lên từ bản cũ hơn vẫn có thể hỏi một lần |
| Linux | Bản cài DEB hỗ trợ tự tải; cài cần bạn xác nhận. Hệ thống cần thành phần cấp quyền và trình quản lý gói khả dụng; cập nhật chọn gói thường hoặc màn hình ảo theo loại đã cài |
| iOS / iPadOS | Cập nhật từ App Store; ứng dụng tự ký cài lại theo cách ký cũ |
| Android | Tải bản cập nhật trong **Cài đặt → Giới thiệu CrossDesk**, rồi xác nhận cài đè trong giao diện hệ thống Android. Lần đầu dùng cần cho phép CrossDesk cài ứng dụng không rõ nguồn gốc |
| HarmonyOS | Tải qua liên kết do ứng dụng hoặc trang phát hành cung cấp, cài bằng cách ký tương thích |

Nếu Linux tự cấu hình systemd hoặc trình giám sát tiến trình khác, dừng dịch vụ tương ứng trước rồi cài cập nhật, sau đó khởi động lại. Nếu không, tiến trình cũ có thể ngăn cài đặt.

## Xử lý khi cập nhật thất bại

| Hiện tượng | Cách xử lý |
| --- | --- |
| Không tải được hoặc xác minh thất bại | Kiểm tra mạng, giờ hệ thống và nguồn tải, thử lại hoặc tải thủ công gói chính thức đầy đủ |
| Yêu cầu cấp quyền nhưng không tiếp tục | Xác nhận cửa sổ cấp quyền hệ thống; trên Linux kiểm tra tác nhân cấp quyền màn hình có khả dụng không |
| Báo chương trình vẫn chạy | Thoát CrossDesk trong phiên người dùng khác và dừng dịch vụ giám sát tự cấu hình rồi thử lại |
| macOS báo không thể tự cập nhật ở vị trí này nếu không có mật khẩu quản trị viên | Bật CrossDesk trong **System Settings → General → Login Items & Extensions → Allow in the Background** rồi thử lại, hoặc tải gói cài PKG và mở nó |
| Không tự mở sau cài đặt | Chạy CrossDesk thủ công; nếu vẫn thất bại, sửa cài đặt bằng gói đầy đủ |
| Windows báo “Chưa nâng cấp xong dịch vụ” hoặc trình cài đặt trả về mã 42 | Mở **CrossDesk Service Repair** từ menu Start của Windows |
| Trình cài đặt Windows trả về mã 43 | Chưa thay xong tệp. Đóng CrossDesk trong các phiên khác và các trình cài đặt khác, kiểm tra dung lượng trống trên ổ hệ thống và ổ cài đặt rồi thử lại |
| Trình cài đặt Windows trả về mã 44 | Chưa khôi phục xong tệp. Giữ thư mục `.crossdesk-update-*` trong thư mục cài đặt, dùng gói cài đầy đủ cùng kiến trúc cài đè vào đúng thư mục cũ |
| macOS báo không xác nhận được tính toàn vẹn của bản cài và đã dừng tự khởi động lại | Giữ tệp khôi phục trong `/Applications/.crossdesk-update-*`, cài lại bằng gói PKG đầy đủ cùng kiến trúc |
| Linux báo không xác nhận được tính toàn vẹn của bản cài và đã dừng tự khởi động lại | Kiểm tra lỗi do trình quản lý gói của hệ thống báo, sửa lần cài chưa hoàn tất rồi cài lại bằng gói DEB đầy đủ cùng loại |
| Nhập liệu màn hình khóa không dùng được sau cập nhật | Xác nhận chương trình chính, dịch vụ và trình trợ giúp phiên Windows cùng phiên bản |
| Chỉ khác ngày biên dịch nhưng không nhắc cập nhật | Cập nhật so sánh phiên bản số và số bản vá, chỉ đổi ngày không kích hoạt nâng cấp |

Cài đặt gián đoạn không bảo đảm tự quay lui, trừ đường thay ứng dụng tại chỗ trên macOS (giữ bản cũ và tự
đưa về khi bản mới không khởi động được, xem [Khi helper không dùng được](#khi-helper-không-dùng-được)). Không chỉ thay một tệp thực thi để sửa cài đặt; nên dùng gói đầy đủ của nền tảng tương ứng. Nếu vẫn không khôi phục được, xuất log qua **Phản hồi và góp ý → Xuất nhật ký chẩn đoán** rồi gửi gói ZIP cho quản trị viên CrossDesk, kèm phiên bản trước/sau và nội dung lỗi.

### Windows chưa nâng cấp xong dịch vụ

Với bản cài đặt Windows đã bật “Tự khởi động cùng hệ thống”, sau khi cập nhật trình cài đặt kiểm tra đường dẫn đăng ký và đường dẫn đang chạy của dịch vụ, rồi so mã bản dựng mà dịch vụ và tiến trình không giám sát tự báo với mã của gói cài đặt. Tiến trình không giám sát được chờ khởi động tối đa khoảng hai phút. Việc kiểm tra chạy được ở màn hình đăng nhập Windows và cả trên thiết bị chỉ kết nối trực tiếp qua IP. Lần đầu nâng cấp từ bản cũ ngay trong ứng dụng, trình nâng cấp cũ có thể chỉ hiện lỗi cài đặt chung chung.

1. Trên máy Windows được điều khiển, tìm và mở **CrossDesk Service Repair** trong menu Start. Cũng có thể nhấp đúp `Repair-CrossDesk-Service.cmd` trong thư mục cài đặt theo đường dẫn trong thông báo lỗi.
2. Chọn “Yes” trong cửa sổ cấp quyền quản trị của Windows. Script khởi động lại dịch vụ, nên phiên điều khiển từ xa hiện tại có thể ngắt trong giây lát. Sau đó script kiểm tra đường dẫn đăng ký và phiên bản đang chạy của dịch vụ. Khi đã bật “Tự khởi động cùng hệ thống”, script còn kiểm tra phiên bản đang chạy của tiến trình không giám sát. Bản cài khởi động thủ công thông thường không cần bật tự khởi động chỉ để sửa. Cửa sổ được giữ lại để xem kết quả.
3. Khi thấy “Đã sửa dịch vụ và xác minh phiên bản”, hãy đăng nhập Windows và xác nhận biểu tượng CrossDesk đã có trong khay hệ thống. Kết nối lại, mở nút tệp, xác nhận thấy thư mục của cả hai bên và gửi thử một tệp nhỏ.

Script hiện thông báo bằng tiếng Việt khi ngôn ngữ hiển thị của Windows là tiếng Việt, các trường hợp khác bằng tiếng Anh. Nếu script báo chưa bật tự khởi động mà thiết bị này cần điều khiển từ xa trước khi đăng nhập, hãy bật “Tự khởi động cùng hệ thống” trong cài đặt của ứng dụng rồi chạy lại script. Nếu thư mục cài đặt thiếu script, mã bản dựng không khớp hoặc việc kiểm tra liên tục quá thời gian, hãy cài đè gói cài đặt đầy đủ có kèm script sửa lỗi, cùng kiến trúc, vào đúng thư mục cũ. Nếu vẫn lỗi, xuất gói ZIP qua **☰ → Phản hồi và góp ý → Xuất nhật ký chẩn đoán**, kèm lỗi trong cửa sổ script và thời điểm xảy ra sự cố.

## Bản tự biên dịch

Bản máy tính tự biên dịch không đặt khóa công khai cập nhật vẫn chạy và kiểm tra phiên bản bình thường nhưng cần tải và cài thủ công. Khi bật cập nhật trong ứng dụng máy tính, cần cấu hình [tham số biên dịch](BUILD.md#update-public-key) và [ký phát hành](#khóa-phát-hành) bên dưới. Android dùng chứng chỉ ký của APK; gói cập nhật phải có cùng chữ ký với bản đang cài.

## Biên dịch và phát hành trình nâng cấp

Lõi nâng cấp Windows, macOS và Linux ở `apps/desktop/src/updater`, triển khai nền tảng ở `apps/desktop/src/platform/<nền-tảng>/updater`. Bản cài đặt biên dịch trình nâng cấp cùng chương trình chính; bản portable chỉ tải thủ công.

Bản CrossDesk Postcard không phát hành bằng GitHub Actions. Gói, chữ ký và feed được tạo bằng
`scripts/release/release.sh` theo [hướng dẫn phát hành](RELEASE.md); feed
`crossdesk-desktop-update.json` nằm trên nhánh `desktop-updates` của `thuongtin/crossdesk` và
được ký bằng khóa riêng của bản fork. Các mục về `Build and Release`, Actions variable và
`update_version_manifest.py` bên dưới mô tả quy trình của upstream, giữ lại để đối chiếu khi đồng bộ.

### Tải theo phân đoạn

Gói cài đặt lớn hơn 1 MiB được chia thành các phân đoạn 1 MiB. Sau khi phân đoạn đầu xác nhận máy chủ trả đúng khoảng byte và tổng kích thước tệp, ứng dụng tải với 4 kết nối song song và đo tổng tốc độ mỗi 2 giây.

- Khi đạt 1,6 MiB/s, thử 6 kết nối. Nếu lần đo kế tiếp nhanh hơn lúc dùng 4 kết nối trên 20%, thử tiếp 8 kết nối.
- Tăng kết nối mà tốc độ tăng dưới 10% thì lùi về mức trước. Khi thời gian còn lại ước tính dưới 3 giây thì không tăng thêm.
- Nhận HTTP 429 thì tạm dừng yêu cầu mới, giảm một nửa giới hạn kết nối song song, tối thiểu 1. Thời gian chờ theo `Retry-After` của máy chủ. Mỗi đợt giới hạn chỉ giảm một lần; các yêu cầu đang chạy được phép hoàn tất.
- Phân đoạn gặp lỗi mạng tạm thời hoặc bị giới hạn sẽ thử lại tối đa hai lần, lần lượt chờ ít nhất 1 giây và 2 giây. Lần tải này không tăng kết nối nữa. Khi hủy, các phân đoạn chưa kiểm tra không được giữ lại cho lần sau.

### Quy trình phối hợp cài đặt

1. Ứng dụng kiểm tra vị trí cài đặt, chữ ký manifest, nền tảng và phiên bản. Khi bật tự tải, chương trình chính tải bất đồng bộ vào `updates/package.partial` trong bộ nhớ đệm của người dùng, kiểm tra kích thước và SHA-256 rồi đổi tên thành `package`. Chỉ lưu một gói hoàn chỉnh; sau khi khởi động lại, gói được kiểm tra lại theo manifest đã ký hiện tại. Giai đoạn này không tạo tác vụ cài đặt, không khởi động trình nâng cấp.
2. Sau khi người dùng xác nhận cài (kết nối và truyền tệp sẽ bị ngắt), hoặc khi Windows thỏa điều kiện cài khi rảnh, chương trình chính sao chép gói đã kiểm tra vào thư mục tạm riêng và kiểm tra bản sao. Không có bản lưu tạm hợp lệ thì tải thẳng vào thư mục tạm riêng rồi kiểm tra. Tự cài phải thỏa điều kiện rảnh cho tới trước khi gửi xác nhận cài.
3. Trình nâng cấp khởi động từ thư mục tạm riêng. Trên Windows, tiến trình điều phối lấy khóa bảo trì cho thư mục cài đặt tương ứng.
4. macOS/Linux yêu cầu quyền hệ thống trước, sau đó tiến trình cài đã nâng quyền xác minh lại chữ ký,
   sao chép gói vào thư mục riêng chỉ quản trị viên ghi được, xác minh bản sao rồi lấy khóa bảo trì hệ thống cho đường dẫn cài đặt. Chỉ sau các bước này mới
   thông báo chương trình chính thoát; trong khi chờ cấp quyền, kết nối từ xa vẫn chạy, hủy cấp quyền không đóng
   chương trình chính. Giai đoạn chuẩn bị chờ tối đa năm phút. macOS không xin quyền: trình nâng cấp gửi gói
   cho [helper cập nhật](#helper-cập-nhật-trên-macos) qua XPC; helper chạy bằng root làm đúng các bước xác minh,
   sao chép và lấy khóa bảo trì này rồi mới trả lời sẵn sàng. Không có helper thì trình nâng cấp tự làm các bước
   xác minh tương ứng bằng quyền người dùng trong một thư mục tạm cạnh ứng dụng, xem
   [Khi helper không dùng được](#khi-helper-không-dùng-được).
5. Khi nhận thông báo sẵn sàng, chương trình chính gửi xác nhận cài và thoát bình thường. Windows giữ quy trình cũ:
   chờ GUI và tiến trình nền cùng người dùng thoát trước, rồi chạy tiến trình cài nâng quyền để xác minh bản sao.
   Tự cài trên Windows còn chờ tiến trình chủ chạy nền xác nhận khóa bảo trì và trạng thái rảnh, tránh có phiên mới
   kết nối trong lúc chờ hệ thống cấp quyền.
6. Sau khi xác nhận chương trình liên quan đã thoát, tiến trình cài gọi trình cài nền tảng. macOS/Linux không cài nếu chưa nhận
   xác nhận cài của chương trình chính, nhận thông báo hủy hoặc hết thời gian chờ xác nhận.
7. Sau khi xác nhận được phép khởi động lại, trình nâng cấp mở lại chương trình bằng danh tính bên gọi ban đầu. Chương trình mới xác nhận khởi động sau khi vào vòng lặp sự kiện GUI;
   nếu không nhận xác nhận trong 90 giây thì ghi nhận thất bại. Xác nhận khởi động không phụ thuộc kết nối máy chủ từ xa.

Ký mã hệ thống không phải cơ chế xác minh nguồn cập nhật ở đây: nguồn được xác minh bằng envelope Ed25519.
Ở helper và đường thay ứng dụng tại chỗ trên macOS, chữ ký Developer ID và Team ID là lớp kiểm thêm, không thay
envelope. Kiểm tra bảo mật Windows/macOS, quyền quản trị viên và xử lý quyền trong gói cài macOS hiện có vẫn áp dụng.

## Khóa phát hành

Ứng dụng tích hợp một khóa công khai Ed25519, bên phát hành giữ khóa riêng tương ứng. Không commit khóa riêng vào
kho mã, cũng không cung cấp cho quy trình biên dịch thường hay PR không đáng tin cậy.

Dùng OpenSSL tạo khóa trong môi trường đáng tin cậy:

```sh
openssl genpkey -algorithm ED25519 -out crossdesk-update-private.pem
openssl pkey -in crossdesk-update-private.pem -pubout -outform DER -out crossdesk-update-public.der
python3 -c "from pathlib import Path; p=Path('crossdesk-update-public.der').read_bytes(); assert len(p)==44 and p[:12].hex()=='302a300506032b6570032100'; print(p[12:].hex())"
```

Cấu hình trong kho GitHub:

- Actions variable `CROSSDESK_UPDATE_PUBLIC_KEY`: Khóa công khai 64 ký tự thập lục phân viết thường ở trên.
- Actions secret `CROSSDESK_UPDATE_PRIVATE_KEY`: Toàn bộ nội dung tệp khóa riêng PEM.

Quy trình biên dịch máy tính truyền khóa công khai cho Xmake. Chỉ bước tạo manifest phát hành đọc khóa riêng.
Lần đầu cần cài thủ công phiên bản chứa trình nâng cấp, khóa công khai và siêu dữ liệu cài đặt mới.

Khi đóng gói thủ công từ nhánh bằng GitHub Actions, trong `Run workflow` của
`Build and Release`, nhập `desktop_version` (ví dụ `1.7.2`), giữ `patch` là
`0`. Ba nền tảng máy tính dùng cùng phiên bản số và thêm ngày biên dịch. Bản biên dịch nhánh
để trống dùng `0.0.0-ngày`; biên dịch tag phiên bản tiếp tục dùng số phiên bản trong tag.
`desktop_version` chỉ ảnh hưởng gói cài máy tính, không đổi phiên bản di động.

Tác vụ tiền đề `prepare-version` tạo thống nhất phiên bản máy tính đầy đủ, truyền qua job outputs cho
Linux, macOS, Windows và tác vụ phát hành. Tag không có ngày dùng ngày theo giờ Bắc Kinh vào ngày chạy tác vụ tiền đề,
tag có ngày rõ ràng dùng ngày trong tag; tác vụ sau không tính lại.
Khi biên dịch qua nửa đêm hoặc chạy lại riêng tác vụ phát hành, tiếp tục dùng phiên bản tác vụ tiền đề đã xác định.

Không dùng tên nhánh như `vauto-update-20261020` làm số phiên bản để kiểm chứng nâng cấp.
Phiên bản mới phải tăng phiên bản số hoặc patch; chỉ đổi ngày không được coi là nâng cấp. Ví dụ cài thủ công
`v1.7.2-20261020` trước, rồi kiểm chứng nâng cấp lên `v1.7.3-20261020`.
Biên dịch nhánh thủ công chỉ tải sản phẩm biên dịch Actions lên, không tự phát hành manifest phiên bản.

Script phát hành so sánh phiên bản số và patch, bỏ qua ngày biên dịch. Khi sửa hoặc phát hành lại Release máy tính
cũ, giữ manifest hiện có trên máy chủ và nêu lý do bỏ qua trong nhật ký Actions;
cùng phiên bản vẫn có thể cập nhật ghi chú phát hành, bản mới phát hành bình thường. Bản ghi tải xuống từng nền tảng cũng không bị phiên bản thấp hơn
ghi đè, kể cả phát hành di động riêng và gói di động kèm Release máy tính.

Phiên bản đầy đủ của mọi gói cài máy tính và gói portable trong Release máy tính phải khớp phiên bản tag sau khi bỏ
tiền tố `v`, gồm cả vị trí ngày và patch; không được chỉ so sánh phiên bản số.
Nếu bất kỳ gói nào không khớp, script báo tag, nền tảng, tên tệp và phiên bản hai bên, dừng tạo manifest,
không ghi tệp đầu ra. Khi phát hành thủ công, nên dùng tag phiên bản đầy đủ khớp gói cài, ví dụ
`v1.7.4-20261021`. Gói cài iOS, Android giữ phiên bản độc lập.

Biên dịch cục bộ có thể đặt biến môi trường cùng tên hoặc dùng:

```sh
xmake f --CROSSDESK_UPDATE_PUBLIC_KEY=<khóa-công-khai-64-ký-tự-thập-lục-phân-viết-thường>
xmake b crossdesk
```

Bản biên dịch không có khóa công khai vẫn chạy và kiểm tra phiên bản bình thường, chỉ cung cấp liên kết tải thủ công:
ứng dụng đọc phiên bản trong mục `downloads` của đúng nền tảng rồi mở trang Releases để tải thủ công.
Bản Linux tự biên dịch không có dấu `package-name` cũng tải thủ công như vậy, theo mục gói thường cùng
kiến trúc (`linux-amd64` hoặc `linux-arm64`).
Nếu khóa riêng và công khai không khớp, tạo manifest thất bại. Hiện chỉ hỗ trợ một khóa công khai; trước khi đổi khóa cần
thiết kế phiên bản chuyển tiếp, không được thay thẳng khóa riêng phát hành rồi để ứng dụng cũ tiếp tục tự nâng cấp.

## Định dạng manifest

`.github/scripts/update_version_manifest.py` ghi `size`, `sha256` cho gói cài.
Sau khi cấu hình khóa riêng, gói cài máy tính còn chứa:

```json
{
  "update": {
    "payload": "{\"filename\":\"...\",\"platform\":\"windows-x64\",\"schema\":1,\"sha256\":\"...\",\"size\":123,\"url\":\"...\",\"version\":\"...\"}",
    "signature": "chữ-ký-Ed25519-128-ký-tự-thập-lục-phân-viết-thường"
  }
}
```

Chữ ký bao phủ byte UTF-8 gốc của chuỗi `payload`; ứng dụng xác minh chữ ký trước rồi phân tích.
Chữ ký gồm phiên bản, nền tảng, tên gói, địa chỉ tải, kích thước và hàm băm để tránh tráo bản ghi tải xuống.
Bản fork chỉ chấp nhận địa chỉ gói `https://github.com/thuongtin/crossdesk/releases/download/v<phiên-bản>/<tên-gói>`,
với tên gói khớp phiên bản và nền tảng. Chuyển hướng tải xuống chỉ được đi tới CDN tài sản release
của GitHub (`release-assets.githubusercontent.com` hoặc `objects.githubusercontent.com`) qua HTTPS;
giới hạn kích thước gói 2 GiB, cấm cài cùng phiên bản và hạ cấp.
Bản portable không tự cài: ứng dụng chỉ đọc phiên bản trong mục `downloads` của đúng nền tảng
(mục portable, nếu chưa có thì mục gói cài của cùng nền tảng; bản Linux portable chạy ngoài gói
`.deb` dùng `linux-amd64`/`linux-arm64`) rồi mở trang Releases của bản fork.
Giao diện máy tính chạy trên HarmonyOS cũng vậy: chỉ đọc mục `harmony-arm64`, nên bản phát hành
không có gói HarmonyOS không được báo là có cập nhật.
Gói portable không có lối cập nhật trong ứng dụng này. Manifest đã ký này chỉ dùng cho gói cài máy tính;
cập nhật Android dùng chứng chỉ ký của APK phát hành cùng kích thước và SHA-256 của mục tải xuống.

## Ranh giới nền tảng

- Windows: Thư mục cài phải khớp `InstallLocation` trong bản ghi gỡ cài HKLM.
  Dừng dịch vụ CrossDesk và chờ thoát; sau khi xác nhận mọi chương trình chính cùng đường dẫn đã kết thúc,
  gọi NSIS bằng `/S /CROSSDESK_UPDATE /D=...`. Chế độ nâng cấp không buộc kết thúc
  chương trình theo tên tiến trình; trình nâng cấp chịu trách nhiệm khởi động lại. Dịch vụ chạy trước đó được thử khôi phục.
- macOS: Hỗ trợ `/Applications/CrossDesk.app`. Helper cập nhật chạy bằng root gọi
  `/usr/sbin/installer` để cài PKG. Khi không dùng được helper, trình nâng cấp không xin quyền (không còn đường
  `osascript`) mà thay bundle tại chỗ bằng quyền người dùng nếu vị trí cài ghi được, không thì dừng và báo cách
  sửa; xem [Khi helper không dùng được](#khi-helper-không-dùng-được). Vị trí cài khác tải thủ công.
  Trình nâng cấp và helper chỉ được phụ thuộc thư viện động hệ thống; điều này được kiểm tra khi đóng gói.
- Linux: Hỗ trợ `/usr/lib/crossdesk/crossdesk-bin`, chọn
  gói thường hoặc màn hình ảo theo `package-name`. Dùng `pkexec` cấp quyền và `apt-get install`
  cài DEB cục bộ; cấm trình quản lý gói tự xóa phụ thuộc. Cần tác nhân cấp quyền khả dụng.
  Khi khởi động lại, khôi phục tham số gốc `--headless`, `--no-headless`, `--headless-display`,
  `--headless-size` và `--headless-session`, kể cả lần khởi động lại được phép sau khi cài thất bại;
  không phát lại tham số chế độ chạy nội bộ.
  Quản trị viên phải phối hợp dừng systemd/headless supervisor tùy chỉnh trước;
  phát hiện chương trình vẫn chạy sẽ hủy nâng cấp, không đoán hay dừng dịch vụ khác.

Chờ thoát có giới hạn thời gian; nếu còn chương trình chạy thuộc người dùng khác sẽ báo thất bại. Hệ thống nhả khóa bảo trì khi tiến trình
thoát. Trên macOS/Linux, khóa nằm trong thư mục chạy của hệ thống và chỉ tiến trình cài đã nâng quyền mới giữ được. Từng người dùng truy vấn trạng thái bảo trì qua FIFO trạng thái; trạng thái tự xóa sau khi tiến trình cài thoát.

## Helper cập nhật trên macOS

Từ v1.7.7-7, gói PKG cài thêm một LaunchDaemon chạy bằng root để các lần cập nhật trong ứng dụng không
hỏi mật khẩu quản trị viên. Lần cập nhật nào cũng do trình nâng cấp và helper của **bản đang cài** thực hiện,
nên một bản mới chỉ sửa được các lần cập nhật xuất phát từ chính nó.

Sau v1.7.10-2, trình nâng cấp không còn cách nào hỏi mật khẩu: nó không gọi `osascript` hay Authorization
Services (gate `macos-no-admin-prompt` chặn). Helper không dùng được thì nó thay ứng dụng tại chỗ bằng quyền
người dùng hoặc báo cách sửa, xem [Khi helper không dùng được](#khi-helper-không-dùng-được). Mật khẩu chỉ còn
được hỏi khi:

- cài tay bằng PKG;
- cập nhật **từ** một bản v1.7.10-2 trở về trước, vì lần đó do trình nâng cấp cũ chạy: bản v1.7.7-6 trở về
  trước chưa biết helper và luôn đi đường `osascript`; bản v1.7.7-7 tới v1.7.10-2 đi đường `osascript` khi
  helper không còn đăng ký với launchd (bị tắt trong Login Items, hoặc plist trong `/Library/LaunchDaemons`
  bị trình dọn dẹp xóa, xem [Trình dọn dẹp như Mole](#trình-dọn-dẹp-như-mole)).

Lần hỏi đó chạy chính gói mới bằng `installer`, nên script cài helper của gói cài lại helper và các lần sau
lại im lặng.

| Thành phần | Vị trí và vai trò |
| --- | --- |
| Helper trong bundle | `Contents/Library/LaunchServices/cn.crossdesk.app.update-helper` (từ v1.7.8-2; v1.7.7-7 tới v1.7.8-1 để ở `Contents/MacOS/crossdesk_update_helper`), ký với identifier `cn.crossdesk.app.update-helper` |
| Helper đã cài | `/Library/PrivilegedHelperTools/cn.crossdesk.app.update-helper`, `root:wheel`, 755 |
| plist của launchd | `/Library/LaunchDaemons/cn.crossdesk.app.update-helper.plist`, 644; nguồn ở `apps/desktop/resources/macos/`, có trong bundle ở `Contents/Resources/` |
| Script cài helper | `update_helper_install` trong phần scripts của PKG (nguồn `apps/desktop/scripts/macos/update_helper_postinstall.sh`), được `postinstall` gọi |
| Manifest | `update_helper.sha256` trong phần scripts của PKG: SHA-256 của helper và plist, do `pkg_arm64.sh`/`pkg_x64.sh` ghi sau khi ký bundle |
| Client | `apps/desktop/src/platform/macos/updater/privileged_helper.cpp` trong `crossdesk_updater`, ký với identifier `cn.crossdesk.app.updater` |
| Trình gỡ cài | `/Library/PrivilegedHelperTools/cn.crossdesk.app.uninstall`, `root:wheel`, 755; nguồn `apps/desktop/scripts/macos/uninstall.sh`, nằm trong phần scripts của PKG dưới tên `uninstall` chứ không trong bundle, và được script cài helper chép ra kể cả khi helper không được cài |

### Vì sao dùng LaunchDaemon do PKG cài

- PKG đã chạy bằng root lúc cài, nên script cài helper đặt plist vào `/Library/LaunchDaemons` ngay trong lần
  cài đó, không cần thêm bước nào của người dùng.
- `SMAppService.daemon` phải được đăng ký từ phiên của người dùng, rồi người dùng còn phải tự bật nó trong
  System Settings > General > Login Items; trước khi bật, cập nhật vẫn hỏi mật khẩu. Daemon của
  `SMAppService` còn chạy binary nằm trong bundle ở `/Applications`, nơi mọi tài khoản admin ghi được mà
  không cần xác thực, còn `/Library/PrivilegedHelperTools` chỉ root ghi được.
- `SMJobBless` đã bị Apple đánh dấu deprecated từ macOS 13.

### Mô hình đe dọa và các lớp kiểm tra

Kẻ tấn công giả định là một tiến trình chạy bằng tài khoản người dùng, không có quyền admin, muốn mượn helper
để chạy mã bằng root hoặc cài một gói khác. Helper chỉ làm đúng một việc: cài một gói CrossDesk vào
`/Applications/CrossDesk.app`. Không có message nào nhận đường dẫn đích, tham số hay lệnh tùy ý.

- **Helper tự kiểm môi trường**: thoát ngay nếu không chạy bằng root hoặc không do launchd khởi động
  (`ppid` khác 1). Team đọc lúc chạy từ chữ ký mã của chính helper, không hardcode; helper không có chữ ký
  Developer ID thì không nghe kết nối nào.
- **Script cài helper**: không tin bundle trong `/Applications`, vì tài khoản admin có thể thay nó mà không cần
  mật khẩu trong lúc script chạy. Script chép helper và plist vào tệp tạm trong
  `/Library/PrivilegedHelperTools` và `/Library/LaunchDaemons` (thuộc root, không ai khác ghi được), rồi so
  SHA-256 của chính các bản chép với `update_helper.sha256` trong phần scripts của PKG đã ký. Team lấy từ bản
  helper đã khớp; helper và ứng dụng phải có chữ ký Developer ID hợp lệ của team đó, có hardened runtime. Chỉ
  khi mọi bước đều qua, các bản chép mới được đổi tên thành tên thật, nên launchd không bao giờ thấy tệp chưa
  kiểm. Thiếu manifest, lệch checksum, bản build ad-hoc hoặc của team khác thì gỡ helper cũ.
- **Kiểm client**: listener XPC đặt code signing requirement (identifier `cn.crossdesk.app.updater`, chứng chỉ
  Developer ID Application của đúng team), nên kết nối không thỏa bị XPC bỏ trước khi tới handler. Mỗi message
  còn được kiểm lại bằng `SecCodeCreateWithXPCMessage`: chữ ký hợp lệ, có hardened runtime, không bị debug,
  không có entitlement `get-task-allow`, `disable-library-validation` hay `allow-dyld-environment-variables`.
  Client cũng đặt requirement ngược lại cho helper (identifier `cn.crossdesk.app.update-helper`, cùng team) và
  chỉ nối tới Mach service trong system domain.
- **Điều kiện với gói**, phải thỏa cả ba:
  1. *Chữ ký*: `pkgutil --check-signature` phải báo gói ký bằng chứng chỉ Developer ID Installer có chuỗi tin cậy
     tới Apple, cùng team với helper. Mọi chữ ký trong xar phải cùng fingerprint, chứng chỉ lá có đúng một OU
     bằng team và mang OID `1.2.840.113635.100.6.1.14` (Developer ID Installer).
  2. *Feed*: envelope Ed25519 của kênh `desktop-updates` được kiểm bằng khóa công khai nhúng trong helper, đúng
     nền tảng, phiên bản mới hơn bản helper đang chạy; kích thước và SHA-256 của bản sao phải khớp envelope.
  3. *Vị trí*: client gửi file descriptor đã mở, không gửi đường dẫn. Helper kiểm đó là tệp thường đúng kích
     thước, chép bằng `pread` vào thư mục `mkdtemp` của root (0700) trong `/tmp`, rồi mọi bước kiểm và
     `installer` đều chạy trên bản sao này. Người dùng không ghi được thư mục đó nên không thể đổi gói giữa
     lúc kiểm và lúc cài (TOCTOU).
- **Phiên**: một kết nối gồm `prepare` rồi `commit`. `prepare` trả `ready`, `rejected` hoặc `unsupported`;
  `commit` chỉ được nhận sau `ready` trên cùng kết nối, helper chờ CrossDesk thoát rồi cài và trả `installed`
  hoặc `failed`, kèm trường số nguyên `result` mang mã kết quả cài (từ v1.7.12; helper cũ hơn không gửi trường
  này, khi đó trình nâng cấp coi trạng thái bản đang cài là không rõ và không tự mở lại ứng dụng). Client phải gửi `prepare` trong 60 giây sau khi nối và `commit` trong 180 giây sau `ready`;
  helper thoát sau 30 giây rảnh và được launchd khởi động lại theo yêu cầu. Helper giữ khóa bảo trì hệ thống như
  mọi tiến trình cài bằng root (xem [Ranh giới nền tảng](#ranh-giới-nền-tảng)).
- **Mốc phiên bản**: "mới hơn" là so với binary helper đang chạy. Tiến trình helper đã cài xong một gói, hoặc
  thấy tệp ở `/Library/PrivilegedHelperTools` không còn là binary nó đang chạy (so thiết bị và inode của vùng
  nhớ kernel đã nạp lúc exec), trả `unsupported` cho mọi `prepare` mới, từ chối `commit` và thoát ngay khi hết
  phiên (trừ khi ứng dụng đã bị xóa: khi đó nó chờ tự gỡ như mục bên dưới). Lần kết nối sau launchd chạy binary
  mới, nên một envelope cũ hơn bản vừa cài nhưng mới hơn helper cũ không thể dùng để hạ cấp ứng dụng, kể cả khi
  launchd đang chạy helper cũ theo `WatchPaths` lúc cài tay.

### Khi helper không dùng được

Trình nâng cấp chuyển sang đường thay ứng dụng bằng quyền người dùng
(`apps/desktop/src/platform/macos/updater/user_install.cpp`, `bundle_install.cpp`) khi: ứng dụng không có chữ ký
Developer ID (bản tự biên dịch hay ký ad-hoc), không nối được helper (chưa cài, bị tắt trong Login Items, plist bị
trình dọn dẹp xóa), helper hoặc client không thỏa requirement, helper không trả lời `prepare` mà cũng không giữ
khóa bảo trì trong 60 giây (ví dụ job còn nạp mà launchd không chạy được binary), hoặc helper trả `unsupported`
(khác phiên bản giao thức, hoặc tiến trình helper cũ vừa bị thay binary, xem mục Mốc phiên bản ở trên). Khi helper
trả `rejected` vì gói sai chữ ký, sai checksum hay envelope không hợp lệ, lần cập nhật thất bại và không thử đường
khác. Người dùng bấm Later trong lúc chờ helper (GUI ghi tệp `cancel` vào job) thì lần cập nhật dừng ngay, trước
khi thử đường này.

Các bước, theo thứ tự; bước nào không qua thì dừng trước khi đụng vào bản đang cài:

1. **Vị trí ghi được**: chỉ nhận `/Applications/CrossDesk.app`. `InstallBlocker` đòi `/Applications` ghi được (kể
   cả luật sticky bit), mọi thư mục trong bundle ghi được và không mục nào có cờ immutable hay append-only. Volume
   chứa nó phải đổi chỗ hai thư mục được trong một bước (`VOL_CAP_INT_RENAME_SWAP`, APFS có; HFS+, FAT và exFAT
   không), vì không có cách đổi nào khác mà đường cài không vắng ứng dụng trong chốc lát. Không thỏa thì trình nâng
   cấp dừng và ứng dụng hiện thông báo `update_install_location_locked`: bật CrossDesk trong **System Settings >
   General > Login Items & Extensions > Allow in the Background** rồi thử lại, hoặc tải gói cài và mở nó. Gói PKG
   cài bundle thuộc `root:wheel`, nên với bản cài bằng PKG đường này gần như luôn dừng ở đây; nó dành cho bundle mà
   người dùng tự kéo vào `/Applications`. Không bao giờ hỏi mật khẩu thay cho việc này.
2. **Feed**: envelope Ed25519 được kiểm lại; gói được chép vào thư mục tạm `.crossdesk-update-XXXXXX` cạnh bundle
   (`mkdtemp`, 0700, cùng volume) và kích thước cùng SHA-256 được so trên chính bản chép đó với envelope.
3. **Chữ ký**: `pkgutil --expand-full` bung gói, `ditto --noqtn` dựng bundle mới trong thư mục tạm, rồi
   `codesign --verify --strict --deep` (chỉ kiểm, không ký) chạy trên đúng bản sẽ được đổi vào chỗ.
4. **Team ID**: bản mới phải có chữ ký Developer ID với team trùng team đọc lúc chạy từ chữ ký của chính trình
   nâng cấp đang chạy (không hardcode, không ghi vào kho mã), và cùng signing identifier với bản đang cài. Trình
   nâng cấp không có chữ ký Developer ID thì không cập nhật được bằng đường này.
5. **Đổi chỗ**: sau khi chương trình chính xác nhận cài và thoát (`ready` rồi `commit` như helper) và không còn
   phiên người dùng nào chạy bản cũ (chờ tối đa 45 giây), trình nâng cấp giữ khóa ghi `fcntl` trên một tệp riêng
   `/Applications/.CrossDesk.app.update-lock.<pid>.<số>`, kiểm lại lần cuối rằng không ai vừa mở CrossDesk, rồi
   `renamex_np(RENAME_SWAP)` đổi bundle cũ và mới trong một bước; đổi không được thì không dời gì cả. Bản cũ nằm
   lại trong thư mục tạm làm bản dự phòng. Khóa này thay cho khóa bảo trì gốc root mà đường không quyền không tạo
   được: `MaintenanceActive` thấy nó, nên lần mở CrossDesk thường của mọi người dùng trên máy tự thoát cho tới khi
   chạy thử xong. Tệp khóa được tạo và khóa trong một thư mục tạm 0700 rồi mới đổi tên ra cạnh bundle, quyền 0644
   kể cả dưới umask 077, và bị xóa trước khi nhả. Chỉ khóa ghi `fcntl` của một tiến trình còn sống mới tính: khóa
   đó đòi quyền ghi tệp, nên người dùng không ghi được `/Applications` chỉ mở được tệp để đọc, và `flock` hay khóa
   đọc của họ (macOS báo `flock` qua `F_GETLK` với `l_pid = -1`) không chặn được lần mở CrossDesk nào; tệp mà nhóm
   hay người khác ghi được cũng bị bỏ qua. Hai lần cập nhật cùng lúc: mỗi bên để lộ khóa của mình trước khi tìm
   khóa của bên kia, nên ít nhất một bên lùi lại. Khóa nhả theo tiến trình, nên trình nâng cấp chết giữa chừng
   không chặn lần mở sau; tệp còn sót lại không chặn gì và lần cập nhật sau của cùng người dùng xóa nó.
6. **Chạy thử và quay lui**: bản mới được chạy với `--update-launch-check` (vẫn trong khóa) và phải in đúng phiên
   bản trong envelope trong 30 giây (hạn này tính cả lúc chờ tiến trình thoát sau khi nó đóng stdout), không thì bản
   cũ được đổi về ngay. Sau khi trình nâng cấp mở lại ứng dụng, nếu
   bản mới không xác nhận khởi động trong 90 giây và cũng không còn chạy thì `FinishWithoutPrivileges` lấy lại
   khóa, kiểm bản mới vẫn không chạy rồi mới đưa bản cũ về; xác nhận được thì bản dự phòng bị xóa. Thư mục
   `.crossdesk-update-*` của người dùng bị bỏ lại quá một giờ được dọn ở lần cập nhật sau.

Đường này chỉ thay bundle: helper, driver micrô ảo và LaunchAgent chỉ đổi khi cài PKG (bằng helper hoặc tay).

Lý do không dùng được helper (category `helper`, gồm cả mô tả lỗi XPC: plist bị xóa thì launchd không còn job,
kết nối báo `Connection invalid`) và lỗi của đường người dùng (category `user-install`) được ghi vào unified log.
Xem trên máy gặp sự cố:

```sh
/usr/bin/log show --last 1d --info --predicate 'subsystem == "cn.crossdesk.app.updater"'
```

Không có cách tự đăng ký lại helper mà không cần root: chỉ root ghi được `/Library/LaunchDaemons`, và đó là lý do
helper tồn tại. Bật lại helper trong Login Items, hoặc cài gói PKG tay; script cài helper của gói đăng ký lại nó.

Helper giữ khóa bảo trì suốt lúc sao chép và kiểm gói, nên khi khóa còn được giữ thì client chờ tiếp, tối đa 4
phút kể từ lúc gửi `prepare` (dưới hạn 5 phút GUI chờ sẵn sàng). Quá hạn đó lần cập nhật thất bại thay vì thử
đường người dùng, vì helper có thể vẫn đang làm việc với bundle.

### Login Items, tự dọn và gỡ cài

- Lần đầu cài, macOS hiện thông báo "Background Items Added". Helper nằm trong System Settings > General >
  Login Items & Extensions > Allow in the Background dưới tên CrossDesk (`AssociatedBundleIdentifiers` trong
  plist). Tắt ở đó thì helper không chạy: bản cài bằng PKG khi đó không tự cập nhật được và ứng dụng báo cách sửa
  thay vì hỏi mật khẩu (bản v1.7.10-2 trở về trước thì hỏi mật khẩu).
- plist có `WatchPaths` trỏ tới `/Applications/CrossDesk.app`. Khi ứng dụng bị xóa, launchd khởi động helper;
  helper cũng kiểm việc này mỗi lần khởi động và trước khi thoát lúc rảnh, phòng ứng dụng bị xóa trong lúc
  helper còn chạy. Sau 15 giây, nếu ứng dụng vẫn không còn, không có bảo trì đang chạy và không có phiên nào,
  helper xóa plist, xóa chính binary và `bootout` job của nó. Helper đang dừng thì việc gỡ diễn ra khoảng
  15 giây sau khi xóa ứng dụng. Helper đang chạy (vừa có client kết nối, hoặc launchd vừa khởi động nó theo
  `WatchPaths` sau một lần cài) chỉ kiểm lại khi hết 30 giây rảnh rồi mới đếm 15 giây, nên có thể mất tới khoảng
  45 giây. Helper giữ lại trình gỡ cài: mục tự khởi động của từng người dùng và receipt vẫn còn sau khi
  ứng dụng vào Thùng rác, và chỉ trình gỡ cài dọn được chúng (rồi tự xóa).
- Helper bị tắt trong Login Items thì không chạy được để tự dọn: kéo ứng dụng vào Thùng rác lúc đó để lại
  cả helper và plist. Trình gỡ cài vẫn chạy được khi ứng dụng đã mất, nên tài liệu người dùng và release
  notes hướng dẫn chạy nó sau khi kéo ứng dụng vào Thùng rác để gỡ hết.
- `sudo /Library/PrivilegedHelperTools/cn.crossdesk.app.uninstall` trước hết thoát mọi tiến trình chạy từ
  bundle (kể cả bản mở bằng Finder): gửi SIGTERM, chờ tối đa 10 giây, rồi buộc thoát bằng SIGKILL. CrossDesk
  trên macOS không thoát với SIGTERM (handler của SDL chờ `SDL_PumpEvents`, mà vòng lặp AppKit do Slint giữ
  không gọi), nên bước SIGKILL là bình thường. Nếu 5 giây sau SIGKILL vẫn còn tiến trình, script dừng mà không
  xóa gì. Sau đó nó gỡ ứng dụng, helper, plist, LaunchAgent khởi động cùng hệ thống của từng người dùng và receipt
  `cn.crossdesk.app`, rồi driver micrô ảo `/Library/Audio/Plug-Ins/HAL/CrossDeskMicrophone.driver` cùng receipt
  `cn.crossdesk.microphone.driver` (coreaudiod giữ driver đã nạp tới lần khởi động lại; script không tự khởi động
  lại coreaudiod), cuối cùng xóa chính nó; cài đặt trong thư mục người dùng được giữ. Quyền App Management
  của macOS có thể chặn Terminal xóa ứng dụng đã ký, kể cả khi chạy bằng `sudo`: khi đó script báo lỗi, giữ
  receipt cùng chính nó và hướng dẫn cấp quyền hoặc kéo ứng dụng vào Thùng rác rồi chạy lại. Uninstaller
  Windows không liên quan tới helper này và không đổi.
- Trình gỡ cài chạy bằng `sudo`, nên nó không nằm trong bundle: tài khoản admin sửa được bundle trong
  `/Applications` mà không cần xác thực, và một script bị sửa ở đó sẽ chạy bằng root ở lần gỡ sau. Bản trong
  `/Library/PrivilegedHelperTools` chỉ root ghi được; `verify_app.sh` và gate chặn gói nào còn
  `Contents/Resources/uninstall.sh`.

### Trình dọn dẹp như Mole

Trình dọn dẹp như Mole (`mo clean`) tìm LaunchDaemon "mồ côi": với plist có `Program` dưới
`/Library/PrivilegedHelperTools`, chúng lấy tên tệp của `Program` rồi tìm một ứng dụng đã cài khớp nó, qua
Spotlight, qua `Contents/Library/LaunchServices/<tên đó>` (vị trí của `SMJobBless`) hoặc qua
`CFBundleIdentifier`. Chúng không đọc `AssociatedBundleIdentifiers`. Không khớp thì chúng `bootout` job và
xóa plist, binary helper vẫn còn, và lần cập nhật sau không có helper (bản v1.7.10-2 trở về trước hỏi mật
khẩu, bản sau đó báo cách sửa). Mole 1.43.0 làm đúng như vậy với helper
của v1.7.7-7 tới v1.7.8-1, vì `cn.crossdesk.app.update-helper` không trùng bundle id nào và helper khi đó nằm
ở `Contents/MacOS`. Mole 1.75.0 bỏ qua helper có id không bắt đầu bằng `com.`, `org.`, `net.` hay `io.`, nên
không gỡ helper này nữa.

Từ v1.7.8-2, helper trong bundle nằm ở `Contents/Library/LaunchServices/cn.crossdesk.app.update-helper`, nên
trình dọn dẹp thấy CrossDesk.app là chủ của LaunchDaemon. Vị trí này cũng là vị trí code lồng chuẩn của bundle:
`codesign` ký và niêm phong nó như helper của `SMJobBless`, notarization chấp nhận nó. `verify_app.sh` và gate
(`check_helper_owner` trong `check_conformance.py`) chặn gói nào để helper ở chỗ khác, hoặc có plist mà
`Program` không khớp tên tệp đó. Không đổi label để né trình dọn dẹp: label mới làm mọi máy đã cài mất helper tới
lần cài PKG kế tiếp.

Bản cài v1.7.7-7 tới v1.7.8-1 chưa có bố cục này. Nếu trình dọn dẹp gỡ helper của chúng trước khi lên v1.7.8-2,
lần cập nhật đó hỏi mật khẩu một lần rồi cài lại helper ở bố cục mới.

### Ghi chú bảo trì

- Identifier `cn.crossdesk.app.updater`, `cn.crossdesk.app.update-helper` (cũng là label và tên Mach service)
  và trường `protocol` (`kHelperProtocol`, hiện là 1) là một phần của giao thức. Đổi một trong số đó thì hai
  đầu không nhận nhau và cập nhật rơi về đường người dùng, mà với bản cài bằng PKG thì gần như luôn dừng ở
  bước vị trí ghi được. Thay đổi message không tương thích phải tăng
  `kHelperProtocol` ở cả client lẫn helper. Trường `result` thêm vào câu trả lời `commit` là thay đổi tương
  thích (client cũ chỉ đọc `status`), nên không tăng `kHelperProtocol`. `sign_app.sh` ký hai binary bằng các identifier này và
  `verify_app.sh` kiểm lại.
- Khi helper đang chạy chính lượt cài (cập nhật im lặng), script cài không `bootout` nó, vì launchd sẽ giết
  luôn `installer`. Tiến trình cũ thoát ngay khi phiên cài kết thúc và binary mới có hiệu lực từ lần launchd
  khởi động helper tiếp theo, nhưng plist mới chỉ được đọc sau khi khởi động lại máy hoặc ở lần cài mà helper
  không chạy (cài tay). Vì vậy thay đổi plist phải vẫn chạy đúng khi launchd còn giữ định nghĩa job cũ.
- Cài tay một gói cũ hơn ứng dụng đang có: Installer giữ nguyên bundle mới hơn, nên script cài thấy ứng dụng
  không khớp manifest của gói và gỡ helper; lần cập nhật sau không có helper nên ứng dụng báo cách sửa, và cài
  PKG mới bằng tay sẽ cài lại helper. Nếu lúc
  đó helper đang chạy, script cài chỉ xóa được tệp mà không `bootout` được job; tiến trình helper thấy binary
  của nó đã mất thì tự `bootout` job khi thoát, để launchd không giữ kết nối mới chờ một binary không còn.
- Helper chạy từ `/Library/PrivilegedHelperTools`, không có `Contents/Frameworks` bên cạnh, nên chỉ được
  phụ thuộc thư viện động hệ thống; `verify_app.sh` chặn khi đóng gói.
- Helper phải ở `Contents/Library/LaunchServices/<label>` và tên tệp của `Program` trong plist phải là label đó;
  xem [Trình dọn dẹp như Mole](#trình-dọn-dẹp-như-mole). `pkg_*.sh` chép helper vào đó, `sign_app.sh` ký nó,
  script cài helper đọc nó, manifest ghi nó dưới tên label, và `make_release_feed.py` cùng
  `make_fork_update_manifest.py` kiểm kiến trúc của nó.
- Kiểm thử: unit test `macos_update_helper_test` và `macos_bundle_install_test` (mọi đường kiểm thất bại của
  bước đổi chỗ, cùng kiểm thử trạng thái có seed); gate `macos-no-admin-prompt` và `macos-bundle-install` trong
  `scripts/verify/run_checks.py`; smoke cập nhật từ bản phát hành trước khi build release
  (`scripts/release/macos_update_smoke.py`, xem [VERIFY.md](VERIFY.md)). Kiểm thử đầu cuối cần một máy macOS cách ly, ví dụ VM
  headless: gói ký Developer ID trên máy có chứng chỉ, feed ký bằng khóa test; cài bản cũ làm gốc, cài gói A,
  cập nhật A lên B không có lời nhắc; các ca từ chối (envelope ký bằng khóa khác, sai checksum, sai kích thước,
  phiên bản không mới hơn helper, gói không ký, gói ký bởi team khác, descriptor là thư mục hoặc thiếu,
  `commit` không có `prepare`, giao thức lạ, client ký ad-hoc, sai identifier, thiếu hardened runtime hay có
  `get-task-allow`); tắt helper để thấy thông báo hướng dẫn thay cho hộp thoại mật khẩu, rồi đổi chủ bundle
  sang người dùng để thấy đường thay tại chỗ; giả lập trình dọn dẹp (`bootout` job rồi xóa
plist) để thấy lý do trong unified log và lần cài kế tiếp đăng ký lại helper; xóa ứng dụng để thấy helper tự dọn; chạy
  trình gỡ cài, cả khi ứng dụng đã vào Thùng rác. Không cài thử gói sản xuất trên máy phát triển.

## Xử lý thất bại và kiểm chứng

Tải xuống, xác minh chữ ký hoặc chuẩn bị thất bại không đóng chương trình chính. macOS/Linux giữ chương trình và
kết nối cũ khi hủy cấp quyền trước lúc thoát.
`last-update` ở thư mục bộ nhớ đệm ứng dụng, trỏ đến thư mục tạm riêng; `request.json` và
`result.json` giữ phiên bản nâng cấp và kết quả, tác vụ chưa hoàn tất không tự phát lại. Sau khi bản mới xác nhận
khởi động, thông báo trình nâng cấp trước rồi xóa `last-update` để tránh báo nhầm nâng cấp gián đoạn khi thư mục tạm bị hệ thống
dọn; bản ghi đã được ứng dụng cũ xác nhận thành công cũng bị xóa ở lần khởi động sau.
Sau đó trình nâng cấp xóa gói cài lớn, giữ một ít tệp chẩn đoán. Tác vụ thất bại giữ bản ghi và gói đã tải
để thuận tiện điều tra.

Cập nhật trong ứng dụng và cài đè thủ công trên Windows dùng chung một quy trình thay tệp. Trình cài đặt bung gói
vào thư mục tạm, đặt tạm tệp cài lên ổ đích rồi kiểm tra các tệp cần thay còn bị chiếm dụng hay không. Trình cài
đặt sao lưu chương trình chính trước, sau đó sao lưu các tệp khác; chỉ khi sao lưu xong toàn bộ mới đặt tệp bản mới
vào, chương trình chính được đặt sau cùng. Khi thay tệp thất bại, trình cài đặt rút lại các tệp đã đặt và khôi phục
bản sao lưu. Nếu khôi phục không trọn vẹn thì giữ bản sao lưu, và trình nâng cấp hiểu mã trả về 44 sẽ bỏ qua việc tự
khởi động lại ứng dụng và dịch vụ. Trình nâng cấp cũ có thể chỉ hiện thông báo lỗi chung.

Cơ chế khôi phục này chỉ áp dụng cho việc thay tệp trong thư mục cài đặt Windows. Thành phần trong thư mục hệ thống,
cài driver, đăng ký dịch vụ và di chuyển cấu hình được xử lý riêng. Khi mất điện, tiến trình cài bị buộc dừng hoặc
bản mới khởi động thất bại, vẫn có thể cần sửa bằng gói cài đầy đủ.

Cập nhật trong ứng dụng trên macOS và Linux tiếp tục dùng trình cài của hệ thống. Sau khi chương trình chính thoát,
nếu việc cài chưa bắt đầu thì trình nâng cấp có thể mở lại chương trình cũ. Khi việc cài đã bắt đầu, chỉ tự khởi
động lại nếu qua các bước kiểm sau.

- macOS qua helper cập nhật: trước khi chạy `installer`, helper sao lưu toàn bộ `CrossDesk.app` vào thư mục riêng
  `.crossdesk-update-XXXXXX` trên cùng volume với ứng dụng, kiểm phiên bản bundle, chương trình chính, trình nâng
  cấp và chữ ký mã của cả bundle. Phiên bản bundle được so theo `CFBundleVersion`: bản cũ đọc từ chính bundle đang
  cài, bản mới tính từ phiên bản phát hành bằng `MacBundleVersion` (dạng `<MAJOR>.<MINOR>.<PATCH*1000+BUILD>` mà
  `pkg_arm64.sh` ghi). Khi PKG báo lỗi hoặc bản mới không qua kiểm tra, nếu bản cũ không còn qua kiểm tra hoặc đã
  bị thay, helper khôi phục cả bundle từ bản sao lưu rồi kiểm lại. Khôi phục thất bại thì giữ thư mục khôi phục.
  Việc này không quay lui driver micrô ảo, biên nhận cài đặt của hệ thống và cấu hình người dùng. Helper trả mã kết
  quả trong trường `result` của câu trả lời `commit`, trình nâng cấp dùng mã đó để quyết định có mở lại ứng dụng.
- macOS qua đường thay tại chỗ bằng quyền người dùng: bản cũ nằm lại trong thư mục tạm sau bước đổi chỗ và được
  đổi về khi bản mới không chạy thử được, xem [Khi helper không dùng được](#khi-helper-không-dùng-được).
- Linux kiểm tên gói, phiên bản và trạng thái cấu hình dpkg của gói thường hoặc màn hình ảo, đối chiếu checksum tệp
  của gói, script khởi động, chương trình chính, trình nâng cấp và thư viện động Slint. Việc sửa tệp do trình quản
  lý gói đảm nhận.

Khi trình cài báo lỗi nhưng bản cũ đã được khôi phục hoặc tệp cài qua kiểm tra, trình nâng cấp khởi động lại chương
trình và vẫn ghi kết quả cập nhật là thất bại. Khi không rõ trạng thái cài hoặc khôi phục không trọn vẹn, trình nâng
cấp bỏ qua tự khởi động lại, ghi gợi ý sửa vào `result.json` và cố nhắc người dùng bằng hộp thoại hệ thống hoặc
thông báo trên màn hình. Trên macOS, bản fork hiện hộp thông báo bằng `CFUserNotificationDisplayNotice`, không chạy
`osascript` (gate `macos-no-admin-prompt`). Trên Linux, thông báo cần Zenity hoặc `notify-send`. Khi chạy trực tiếp
PKG hoặc DEB, trình cài của hệ thống xử lý lỗi. Không thể chỉ khôi phục EXE để quay lui dịch vụ, thư viện phụ thuộc
hoặc di chuyển cấu hình.

```sh
xmake b update_checker_test version_checker_test
xmake r update_checker_test
xmake r version_checker_test
xmake b macos_update_helper_test && xmake r macos_update_helper_test  # chỉ có trên macOS
xmake b macos_bundle_install_test && xmake r macos_bundle_install_test  # chỉ có trên macOS
python3 scripts/verify/run_checks.py --only macos-no-admin-prompt --only macos-bundle-install
python3 -m unittest discover -s scripts/release -p test_macos_update_smoke.py
python3 -m unittest discover -s .github/scripts -p test_update_version_manifest.py
xmake lua apps/desktop/tests/build_define_scope_test.lua windows true
```

Trước phát hành vẫn cần kiểm chứng trong môi trường cài đặt cách ly trên từng nền tảng: hủy cấp quyền, phiên khác đang dùng, dịch vụ
thoát, cài thất bại, tự cập nhật trình nâng cấp và xác nhận chương trình mới khởi động. Không tự chạy gói cài sản xuất trên máy phát triển
để thay thế các kiểm thử cài đặt này.
