# Câu hỏi thường gặp / FAQ

[Về README](../README.md) · [English](#english)

## Chưa kết nối máy chủ hoặc báo lỗi chứng chỉ TLS

Trước hết xác nhận mạng hoạt động và hai bên dùng đúng cấu hình máy chủ dự kiến. Với môi trường self-host, kiểm tra cổng signaling, thời hạn chứng chỉ, tên máy có khớp hay không và tin cậy hệ thống; xem [hướng dẫn self-host](SELF_HOSTING.md). Sau khi giải quyết bước này, mới kiểm tra thiết bị từ xa và kết nối P2P.

## Đã kết nối máy chủ nhưng thiết bị từ xa ngoại tuyến

Xác nhận CrossDesk trên máy được điều khiển vẫn chạy, hai bên kết nối cùng dịch vụ signaling, rồi sao chép lại ID máy này hiện tại của máy được điều khiển. Sau khi chuyển máy chủ, ID và lịch sử kết nối cũ có thể không còn phù hợp.

## Kết nối P2P thất bại

Chiến lược kết nối mặc định đã cho phép chuyển sang TURN relay khi cần. Bạn có thể bật **Buộc kết nối qua relay** trong **☰ → Cài đặt**, lưu rồi kết nối lại để kiểm tra sự cố kết nối trực tiếp. Người dùng self-host còn cần kiểm tra Coturn chạy bình thường và đã mở cổng relay TCP/UDP cùng phạm vi cổng đa phương tiện UDP.

Thay đổi tương thích của dịch vụ công cộng cũng ảnh hưởng ứng dụng cũ; hãy đối chiếu [ghi chú Release](https://github.com/kunkundi/crossdesk/releases), cố gắng dùng các phiên bản gần đây tương thích trên cả hai bên.

## Kết nối dừng ở "P2P Connecting ..." rồi báo máy từ xa không trả lời

Khi kết nối bằng ID, máy được điều khiển phải trả lời yêu cầu kết nối trong 30 giây, và cả quá trình phải xong trong 60 giây, tính từ lúc yêu cầu thật sự được gửi đi. Trước đó phiên kết nối phải đăng nhập được vào máy chủ trong 30 giây; không kịp thì CrossDesk báo lỗi đăng nhập máy chủ chứ không báo máy từ xa không trả lời. Quá hạn thì CrossDesk dừng lần thử này, báo lý do và đóng phiên, nên bạn có thể bấm **Kết nối** lại ngay. Nếu máy từ xa vẫn hiện trực tuyến mà không trả lời, CrossDesk trên máy đó có thể đã dừng giữa chừng: khởi động lại hoặc cập nhật CrossDesk trên máy đó lên bản mới nhất. Nếu máy từ xa có trả lời nhưng kết nối không xong kịp, kiểm tra mạng hai bên như mục trên. Thao tác kết nối từ DeskHub vẫn giữ giới hạn riêng: chưa kết nối xong sau 30 giây thì DeskHub ngắt lần thử đó.

## Mac mini không cắm màn hình thì kết nối từ xa thế nào?

Trên máy Mac đã đăng nhập, cấp quyền ghi màn hình cho CrossDesk. Tùy chọn “Tự tạo màn hình ảo khi không cắm màn hình” trong **Cài đặt** được bật mặc định. Khi chỉ còn màn hình giữ chỗ của macOS hoặc không có màn hình nào, CrossDesk tạo **CrossDesk Virtual Display** với độ phân giải mặc định 1920×1080. Sau khi kết nối, bạn có thể chuyển sang 2560×1440 hoặc 3840×2160 (4K) trong **Cài đặt → Độ phân giải** trên thanh điều khiển. Khi đã có màn hình thật hoặc màn hình ảo của Snug, CrossDesk dùng màn hình hiện có. Ngắt kết nối lúc không có màn hình sẽ giữ lại màn hình ảo cho lần kết nối sau. Sau khi cắm lại màn hình hoặc tắt tùy chọn này, CrossDesk gỡ màn hình do chính nó tạo khi máy rảnh.

## macOS đã kết nối nhưng màn hình đen hoặc không thao tác được bàn phím và chuột

### Mac là bên điều khiển: thanh công cụ bình thường nhưng ảnh từ xa đen hoàn toàn

Khi Slint không cung cấp được lớp Metal có thể chồng video lên, CrossDesk tự chuyển sang xử lý khung hình video bằng CPU, vẽ trực tiếp trong cửa sổ và ghi lại việc chuyển này vào nhật ký. Nếu vẫn đen màn hình, thoát hẳn CrossDesk từ thanh menu rồi chạy lệnh dưới đây trong Terminal để cả giao diện lẫn video đều dùng render phần mềm.

```bash
SLINT_BACKEND=winit-software CROSSDESK_MACOS_VIDEO_RENDERER=software /Applications/CrossDesk.app/Contents/MacOS/CrossDesk
```

Muốn kiểm riêng texture native của VideoToolbox, thoát ứng dụng rồi chạy lệnh dưới đây. Khi có lớp Metal dùng được, CrossDesk chép khung NV12 qua CPU, tải lên rồi để Metal vẽ. Cả hai lệnh chỉ ảnh hưởng lần khởi động này; mở lại ứng dụng bình thường là quay về cài đặt cũ.

```bash
CROSSDESK_MACOS_VIDEO_RENDERER=cpu-upload /Applications/CrossDesk.app/Contents/MacOS/CrossDesk
```

### Mac là bên được điều khiển: không chia sẻ được màn hình hoặc không thao tác được bàn phím và chuột

Kiểm tra quyền ghi màn hình và trợ năng của CrossDesk trong “Cài đặt hệ thống → Quyền riêng tư & Bảo mật”. Sau khi thay vị trí ứng dụng hoặc chữ ký, hay cập nhật bản phát triển, có thể cần cấp quyền lại và khởi động lại ứng dụng.

Các phiên bản được cùng nhóm ký chính thức và tương thích về mã định danh ứng dụng cùng yêu cầu chữ ký thường có thể giữ quyền khi nâng cấp bình thường. Sau khi nâng cấp từ bản cũ chưa ký hoặc ký ad-hoc, thoát bản cũ và chạy bản mới; bản mới xử lý chuyển đổi quyền trợ năng và ghi màn hình cho người dùng hiện tại trong nền, rồi hướng dẫn cấp quyền lại. Trạng thái hoàn tất được lưu riêng cho từng quyền.

Khi chuyển đổi thất bại hoặc bị gián đoạn, mở “Cài đặt → Quyền hệ thống”, nhấn “Thử chuyển đổi quyền lại”. Bạn cũng có thể chọn “Để sau” để tiếp tục dùng ứng dụng; các tính năng máy được điều khiển bị ảnh hưởng được bật sau khi cấp quyền. Nếu cài đặt hệ thống vẫn hiển thị đã cấp quyền nhưng tính năng bất thường, thoát hẳn CrossDesk, xóa mục cũ trong danh sách quyền tương ứng rồi thêm lại `/Applications/CrossDesk.app`, sau đó chạy ứng dụng.

Nếu sự cố vẫn còn, thoát CrossDesk lần nữa, chỉ thực hiện một lệnh tương ứng với lỗi trong terminal của người dùng hiện đăng nhập để đặt lại quyền đó của CrossDesk.

```bash
# Lỗi quyền ghi màn hình
tccutil reset ScreenCapture cn.crossdesk.app
# Lỗi quyền trợ năng
tccutil reset Accessibility cn.crossdesk.app
```

Sau khi thực hiện, chạy lại CrossDesk và cấp quyền trong cài đặt hệ thống theo lời nhắc. Nếu còn mục đường dẫn hoặc phiên bản cũ, bạn có thể xóa mục cũ trong danh sách quyền tương ứng rồi thêm lại ứng dụng hiện tại.

## Thanh công cụ phiên không có micrô, hoặc máy được điều khiển không thu được tiếng

- **Không có biểu tượng micrô.** Mở thanh công cụ phiên trên máy điều khiển hoặc menu nổi trên di động, bảo đảm đã tắt chế độ chỉ xem, và CrossDesk ở cả máy được điều khiển lẫn máy điều khiển đều hỗ trợ chuyển tiếp micrô.
- **Có biểu tượng nhưng không thu được tiếng.** Bật chia sẻ micrô trên máy điều khiển, kiểm tra mức âm đầu vào của micrô mặc định và quyền ghi âm. Khi nhận được âm thanh, máy được điều khiển mặc định chuyển đầu vào của hệ thống. Nếu ứng dụng họp không chuyển theo, hãy tự chọn [micrô ảo tương ứng](USER_GUIDE.md#microphone-forwarding).
- **Chỉ muốn một ứng dụng dùng micrô từ xa.** Trên máy được điều khiển, tắt **Cài đặt → Chung → Bảo vệ quyền riêng tư → Dùng micrô từ xa làm đầu vào mặc định** rồi lưu, sau đó chọn micrô ảo trong ứng dụng đó.
- **Máy Mac được điều khiển báo micrô ảo không khả dụng.** Trước tiên tìm `CrossDesk Microphone` trong **System Settings → Sound → Input** (Cài đặt hệ thống → Âm thanh → Đầu vào) của macOS. Nếu không có thiết bị này, xử lý theo trạng thái cài đặt. [Kiểm tra micrô ảo trên máy Mac được điều khiển](USER_GUIDE.md#macos-virtual-microphone)

## Linux Wayland không ghi hình được màn hình

Ghi hình Wayland phụ thuộc vào bản biên dịch đã bật hỗ trợ Wayland, PipeWire 0.3 trên hệ thống chủ và quyền cổng thông tin màn hình; nếu không ghi hình được, bạn cũng có thể đối chiếu trong phiên X11. Xem tùy chọn biên dịch trong [hướng dẫn biên dịch Linux](BUILD.md#linux).

## Máy tính Linux không kết nối màn hình hoặc không có phiên đồ họa

Khởi động CrossDesk bình thường để tự phát hiện và chọn màn hình X11 hiện có của người dùng hiện tại, giữ Dock và ứng dụng cũ, không cần biết số màn hình; nếu có nhiều phiên, tự chọn theo trạng thái đăng nhập và hoạt động. Chỉ thấy CrossDesk trên nền đen thường do đã tạo Xvfb trần không chạy môi trường desktop; hãy chuyển sang tái sử dụng màn hình gốc. Nếu cần màn hình ảo độc lập, cài `xvfb xfce4 dbus`, dùng `--headless-size 1920x1080 --headless-session startxfce4`. Xem triển khai và giới hạn trong [chạy Linux headless](HEADLESS.md).

## Không thao tác được sau khi Windows khóa màn hình

Trên máy tính được điều khiển, kiểm tra CrossDesk Service đã cài và đang chạy hay chưa, đồng thời giữ ứng dụng CrossDesk chạy. Bản portable có thể cài qua “Cài đặt → Dịch vụ điều khiển khi khóa màn hình”. Xem lệnh kiểm tra trạng thái dịch vụ trong [tài liệu dịch vụ Windows](../README.md#windows-service).

Dùng được “Tự động khóa màn hình sau khi ngắt kết nối” không có nghĩa là dịch vụ điều khiển khi khóa màn hình khả dụng: ứng dụng gọi chức năng hệ thống để khóa màn hình, còn nhập mật khẩu đăng nhập cần dịch vụ. Nếu điện thoại Android thấy màn hình đăng nhập nhưng bộ gõ không nhập được, bạn có thể chuyển sang **Bàn phím máy tính** trong bàn phím từ xa, đối chiếu xem chữ số, chữ cái và Enter có hoạt động không; khi phản hồi, nêu phiên bản hai bên, bản cài đặt hay bản portable và biểu hiện của hai kiểu bàn phím.

Nếu bàn phím máy tính dùng được nhưng bộ gõ hệ thống điện thoại không dùng được, hãy dùng gói cài đặt Windows đầy đủ cập nhật máy tính được điều khiển để ứng dụng, dịch vụ và trình trợ giúp phiên cùng một phiên bản. Chỉ cập nhật điện thoại hoặc thay `CrossDesk.exe` có thể vẫn dùng dịch vụ cũ.

Nếu nhật ký có `Secure desktop text injection failed: error=unknown_command`, thường là phiên bản dịch vụ và chương trình chính không khớp. Với bản cài đặt, dùng gói đầy đủ để sửa chữa; nếu tự triển khai bản biên dịch, cập nhật dịch vụ theo [các bước cập nhật dịch vụ Windows](USER_GUIDE.md#windows-service-development-update) rồi kết nối lại.

## Bật màn hình riêng tư thì bàn phím cảm ứng trên thanh tác vụ Windows không gõ được

Hãy cập nhật máy Windows được điều khiển trước. Màn hình riêng tư của bản cũ có thể chặn các phím mô phỏng do bàn phím cảm ứng của hệ thống gửi. Sau khi cập nhật, nhấn vào ô nhập từ xa rồi mở bàn phím cảm ứng từ thanh tác vụ Windows là gõ được, không cần thiết lập gì thêm.

## Máy Windows được điều khiển dùng bộ gõ Baidu, không gõ được dấu ngoặc kép tiếng Trung

Trước tiên xem màn hình riêng tư trên thanh công cụ phiên có đang bật không. Bộ gõ Baidu 6.1.13.13 ở chế độ dấu câu tiếng Trung sẽ tự thêm một cặp `“”` rồi đưa con trỏ vào giữa. Màn hình riêng tư của bản cũ có thể chặn các phím do bộ gõ tự sinh này, nên có thể xảy ra trường hợp dấu phẩy tiếng Trung vẫn gõ được nhưng dấu ngoặc kép không xuất hiện.

Hãy cập nhật máy Windows được điều khiển trước. Nếu vẫn còn lỗi, có thể chuyển sang Microsoft Pinyin. Nếu phiên máy tính đã bật đồng bộ bảng nhớ tạm, cũng có thể sao chép `“”` trên máy điều khiển rồi dán sang máy từ xa. Nếu màn hình riêng tư vốn không bật, khi phản hồi hãy ghi rõ bộ gõ được chuyển ở máy nào, ứng dụng đang gõ chữ và phiên bản CrossDesk ở cả hai máy.

## Kết nối từ thiết bị di động nhưng chế độ riêng tư không bật

Ứng dụng di động native Android, iOS và HarmonyOS có thể bật/tắt “Chế độ riêng tư” ngay trong menu nổi; nút hiển thị trạng thái được máy tính xác nhận. Khi bật, hình ảnh máy tính bị che và bàn phím, chuột cục bộ bị chặn. Để tự bật, máy tính còn cần chọn “Bật chế độ riêng tư khi có kết nối đến” và ở màn hình hỗ trợ lớp che; màn hình khóa, giao diện đăng nhập và chế độ không giám sát chưa gắn giao diện người dùng không cung cấp lớp che.

Ứng dụng cũ có thể không cung cấp điều khiển chế độ riêng tư; hãy xác nhận cả hai bên đã cập nhật và ứng dụng di động có mục này. Nếu báo thất bại, xem nguyên nhân máy tính trả về; ứng dụng điều khiển cũ hoặc Web cùng trực tuyến có thể ngăn bật. “Tự động khóa màn hình sau khi ngắt kết nối” là tính năng riêng. Khi cho phép mở khóa tại máy, bạn có thể nhấn phím tắt “Tắt chế độ riêng tư” trên máy được điều khiển để khôi phục hiển thị và nhập liệu. Windows mặc định dùng `Ctrl+Alt+Shift+F12`, có thể đổi trong **Cài đặt → Phím tắt → Máy được điều khiển**.

## Máy Windows được điều khiển không gắn màn hình

CrossDesk tự chọn phương thức ghi hình khả dụng và thử dùng màn hình ảo đi kèm gói cài đặt Windows hoặc gói di động không cần cài đặt. Khi chạy với quyền thông thường, CrossDesk ưu tiên dùng CrossDesk Service trong cùng thư mục cài đặt để tạo màn hình ảo. Nếu dịch vụ không dùng được hoặc driver chưa được cài sẵn, bản portable sẽ hỏi quyền quản trị viên Windows. Trước khi dùng không giám sát, nên hoàn tất cài đặt và lần cấp quyền đầu tiên ngay tại máy.

Chế độ không giám sát ưu tiên khôi phục độ phân giải đã ghi nhận, nếu chưa có thì dùng 1920×1080. Khi trình điều khiển không khả dụng, vẫn có thể vào hình ảnh tương thích do hệ thống cung cấp, độ phân giải và tốc độ khung hình sẽ giảm. Kết nối lại sau khi gắn màn hình thật cũng giúp kiểm tra hình ảnh bình thường đã khôi phục hay chưa.

Thư mục `vdd` của bản cài đặt và bản portable chứa [Virtual Display Driver (VDD)](https://github.com/VirtualDrivers/Virtual-Display-Driver/releases/tag/26.12.3) và giấy phép của nó. Driver được chọn theo kiến trúc của Windows, hỗ trợ hệ thống x64 và ARM64. Windows 32 bit gốc không tạo được màn hình ảo VDD. Khi cài driver, Windows có thể yêu cầu xác nhận nhà phát hành.

Khi kết nối tới máy không có màn hình, CrossDesk chọn độ phân giải mà màn hình ảo hỗ trợ theo kích thước điểm ảnh của vùng video trên máy điều khiển. Nếu không có kích thước khớp hoàn toàn, ứng dụng chọn mức gần nhất. Bảng chế độ mặc định có cả độ phân giải màn hình siêu rộng như 3440×1440.

Nếu đã đặt `VDDPATH`, CrossDesk dùng cấu hình driver trong thư mục đó. Nếu chưa đặt, CrossDesk cung cấp bảng chế độ tạm thời trong lúc tạo màn hình ảo. Nếu `C:\VirtualDisplayDriver` đã tồn tại, CrossDesk tạm trỏ `VDDPATH` của hệ thống tới một thư mục riêng và hoàn tác khi tạo xong. `option.txt` và `vdd_settings.xml` trong thư mục cũ được giữ nguyên. Muốn CrossDesk dùng các chế độ tùy chỉnh trong đó, hãy đặt `VDDPATH` thành thư mục này.

Sau khi nâng cấp từ bản cũ, nếu Trình quản lý thiết bị vẫn còn USB Mobile Monitor Virtual Display thì thường không cần xóa thủ công. Khi VDD sẵn sàng, CrossDesk chỉ thử gỡ thiết bị usbmmidd duy nhất có bản ghi cài đặt, khớp gói driver cũ và không có màn hình nào đang nối. Thiết bị không rõ nguồn gốc, có nhiều thiết bị khớp hoặc không xác nhận được là đang rảnh thì được giữ lại. Gói driver mà thiết bị khác còn dùng cũng được giữ lại.

Khi gỡ bản cài đặt, CrossDesk dọn các thiết bị phần mềm của mình và thử gỡ gói driver do mình cài. Gói driver do phần mềm khác cài hoặc còn thiết bị khác dùng thì được giữ lại. Với bản portable, trước tiên kết thúc kết nối từ xa, rồi chạy `.\CrossDesk.exe --uninstall-display-driver` với quyền quản trị viên trong thư mục chương trình.

## Kết nối thất bại sau khi đổi mật khẩu

Mật khẩu gồm 6 chữ số hoặc chữ cái tiếng Anh, phân biệt hoa thường. Khi đổi ở chế độ ID, cần kết nối máy chủ, chờ thành công và kết nối lại rồi dùng mật khẩu mới; IP trực tiếp dùng mật khẩu riêng, có hiệu lực ngay sau khi đổi thành công. Máy điều khiển đã lưu mật khẩu cũ cần nhập lại.

## Mật khẩu đúng nhưng vẫn báo không phải thiết bị đáng tin cậy

Máy tính được điều khiển có thể đã bật “Chỉ cho phép thiết bị đáng tin cậy điều khiển”. Sao chép thông tin ghép đôi trên máy điều khiển trước, rồi thêm vào danh sách tin cậy của máy được điều khiển và đối chiếu fingerprint; trên điện thoại, mở **Cài đặt → Thông tin ghép đôi máy này**. Ứng dụng cũ, CLI terminal hiện tại và MCP đều không thể ghép đôi theo cách này. Sau khi đổi thiết bị hoặc xóa dữ liệu ứng dụng, có thể cần ghép đôi lại; xem [tài liệu thiết bị đáng tin cậy](CONNECTIONS.md#trusted-devices).

## Tệp nhận được nằm ở đâu

Trên máy tính, xem **☰ → Cài đặt → Đường dẫn lưu tệp**. Tệp nhận trên iOS nằm trong `Documents/Received` của ứng dụng, có thể xuất qua mục chia sẻ. Android và HarmonyOS giữ tệp qua mục lưu / xuất trong phiên; Android xóa tệp nhận tạm sau khi kết thúc phiên, hãy xuất trước khi ngắt kết nối.

## Vì sao vẫn kết nối được sau khi đóng cửa sổ chính

Đóng cửa sổ chính sẽ ẩn cửa sổ, ứng dụng vẫn chạy nền. Khi cần kết thúc chương trình, chọn thoát từ khay hệ thống hoặc thanh menu macOS.

## Biên dịch Windows khi chưa cài CUDA như thế nào

Bạn có thể biên dịch bằng `--USE_CUDA=false` trước. Khi cần hỗ trợ mã hóa và giải mã CUDA, cài phụ thuộc tương ứng theo [hướng dẫn biên dịch](BUILD.md); trong PowerShell, nên dùng `$env:CUDA_PATH = "<thư mục cài đặt thực tế>"` để đặt biến môi trường.

## Vì sao sản phẩm biên dịch iOS không thể cài trực tiếp

Bạn có thể cài trực tiếp từ [App Store](https://apps.apple.com/app/id6828859211). Nếu sản phẩm biên dịch GitHub được đánh dấu chưa ký, cần chữ ký của bạn mới cài được lên thiết bị; bạn cũng có thể ký và chạy bằng Xcode. Xem [yêu cầu biên dịch iOS](../apps/ios/README.md).

---

## Cửa sổ CrossDesk trên macOS trắng hoặc đứng hình sau khi mở khoá màn hình

Bản cũ hơn v1.7.7-11 có thể để cửa sổ chính, DeskHub hay cửa sổ xem đứng ở khung hình cũ (có khi trắng hẳn) sau khi khoá rồi mở khoá màn hình, cho tới khi có thay đổi khác buộc cửa sổ vẽ lại. Cập nhật CrossDesk lên bản mới nhất: từ v1.7.7-11, cửa sổ bị che không còn làm dừng việc vẽ, và CrossDesk vẽ lại mọi cửa sổ khi màn hình thức dậy hoặc được mở khoá.

<a id="english"></a>

## English

[Back to README](../README_EN.md)

| Symptom | What to check |
| --- | --- |
| Server disconnected / TLS error | Network access, signaling endpoint, certificate dates, hostname, and system trust. See [self-hosting](SELF_HOSTING_EN.md). |
| Remote device offline | Keep the host running, connect both sides to the same signaling server, and copy its current ID again. |
| P2P connection failed | The default connection policy already allows TURN relay fallback. Enable Force Relay in Settings, save, and reconnect to troubleshoot direct connections. For self-hosting, check Coturn and relay/media firewall ports. Review [release compatibility notes](https://github.com/kunkundi/crossdesk/releases). |
| Stuck at "P2P Connecting ..." then "did not answer" | With an ID connection the remote device must answer within 30 seconds and the whole attempt must finish within 60 seconds, counted from when the request is actually sent. Before that the session must sign in to the server within 30 seconds; if it cannot, CrossDesk reports a server sign-in problem instead of a silent remote device. After that CrossDesk stops the attempt, shows the reason and closes the session, so Connect works again right away. If the remote device shows Online but does not answer, CrossDesk on it may have stopped: restart it or update it to the latest release. If it answers but the connection does not finish, check the network on both sides as for P2P failures. Connect actions from DeskHub keep their own limit and stop an attempt that has not connected after 30 seconds. |
| Mac client shows the toolbar but the remote video is black | [Try software video rendering](#mac-client-video-rendering). |
| Black screen / no input on a Mac host | Grant Screen Recording and Accessibility, then reopen the app. Release updates with compatible signing identities normally retain permissions. For migration or stale grants, see [macOS permission repair](#repair-macos-permissions). |
| Microphone icon missing | Open the session toolbar or the mobile floating menu and turn off view-only mode. Both the controller and the desktop host need a version that supports microphone forwarding. |
| Host app receives no microphone audio | Check sharing, input level and microphone permission on the controller. The host normally switches the default input when audio arrives. If the app does not follow the change, [select the virtual microphone](USER_GUIDE_EN.md#microphone-forwarding) in the app. |
| Use the remote microphone in one app only | On the host, turn off **Settings → General → Privacy → Use the remote microphone as default input** and save. Select the virtual microphone in that app. |
| Virtual microphone unavailable on a Mac host | Look for `CrossDesk Microphone` in **System Settings → Sound → Input** on that Mac. [Check the Mac host’s virtual microphone](USER_GUIDE_EN.md#macos-virtual-microphone) |
| No capture on Linux Wayland | Check the Wayland build option, host PipeWire 0.3, and desktop portal permission. Compare with an X11 session. See [Linux build instructions](BUILD_EN.md#linux). |
| Linux host has no monitor or graphical session | Start CrossDesk normally to automatically discover and select your existing desktop, preserving its Dock and apps; no display number is needed. A bare Xvfb shows only CrossDesk on a black background; use an existing session or install Xfce and specify `--headless-session startxfce4`. See [Linux headless operation](HEADLESS_EN.md). |
| Cannot control a Windows lock screen | Install/start CrossDesk Service and keep the host client running. See [service commands](../README_EN.md#windows-service). |
| Android can connect but cannot type a Windows login password | Locking on disconnect does not verify service availability. Check CrossDesk Service, then compare the phone IME with **Computer keyboard** in the remote keyboard panel. Include both client versions, installer/portable edition, and both keyboard results in the report. |
| Windows touch keyboard opens but cannot type in privacy mode | Update CrossDesk on the Windows host. Older versions may block simulated keystrokes from the touch keyboard. Select the remote text field, then open the touch keyboard from the Windows taskbar. |
| Chinese double quotes disappear with Baidu Pinyin on a Windows host | Update CrossDesk on the Windows host. In privacy mode, older versions may block the keystrokes Baidu Pinyin 6.1.13.13 generates to complete paired quotes. To keep the screen private, switch to Microsoft Pinyin on the host or paste the quotes if clipboard sync is already enabled. If the privacy screen was off, report which computer switched input methods, the affected app, and both CrossDesk versions. |
| Privacy screen does not activate for a mobile connection | Use **Privacy screen** in the native mobile floating menu. Update both clients if the entry is missing. Automatic activation also requires the host setting and a supported user desktop; older or Web controllers connected at the same time may prevent it. Locking on disconnect is separate. |
| Mac host has no monitor attached | In a signed-in session with Screen Recording permission, **Create a virtual display when no monitor is connected** is on by default. When only the macOS placeholder or no output is available, CrossDesk creates a virtual display at 1920×1080. During a connection, select **Settings → Resolution** in the control bar to switch to 2560×1440 or 3840×2160 (4K). CrossDesk reuses existing displays, including Snug. The managed display remains available between connections and is released when idle after a monitor is attached or the setting is disabled. |
| Windows host has no monitor attached | CrossDesk automatically selects a capture method and tries the bundled Virtual Display Driver (VDD) on x64 or ARM64 Windows. A non-elevated client uses the service from the same installation. Without the service or a staged driver, the portable edition requests local administrator approval. Complete setup locally before unattended use. Unattended mode prefers a saved resolution, otherwise 1920×1080. If the driver is unavailable, resolution and frame rate may be limited. Reconnect after attaching a physical monitor to check recovery. |
| Blank or frozen macOS window after unlocking the screen | Releases before v1.7.7-11 could leave the main window, DeskHub or a viewer window showing an old (sometimes white) frame after the screen was locked and unlocked, until something else made it redraw. Update CrossDesk: from v1.7.7-11 an occluded window no longer stops drawing, and CrossDesk redraws every window when the display wakes or the screen is unlocked. |
| Matching an ultrawide screen on a headless Windows host | CrossDesk matches the video area in pixels to the closest supported mode. Its default list includes 3440×1440. An explicit `VDDPATH` selects the driver's own configuration. If `C:\VirtualDisplayDriver` already exists and `VDDPATH` is unset, CrossDesk temporarily sets the system-wide `VDDPATH` to a separate folder during display creation. It leaves the original files intact. To use custom modes from that folder, set `VDDPATH` to `C:\VirtualDisplayDriver`. |
| USB Mobile Monitor Virtual Display still appears after an upgrade | You can leave it installed. Once VDD is ready, CrossDesk checks its previous installation record and the original driver package. It removes the old adapter only if exactly one matches and no monitor is connected to it. Other devices can keep using a shared driver package. |
| Removing the bundled virtual display driver | Uninstalling CrossDesk removes its software devices and attempts to remove its own driver package. Pre-existing or in-use packages are kept. For the portable build, end remote sessions and run `.\CrossDesk.exe --uninstall-display-driver` as administrator in the application folder. |
| Saved password no longer works | Use six case-sensitive ASCII letters or digits. ID password changes require a server connection; wait for confirmation. Direct IP has a separate password that applies immediately after a successful change. Enter the new password on the controller. |
| Correct password but device is not trusted | Copy the controller’s pairing information, add it to the host’s trusted list, and compare fingerprints. Mobile: Settings → This device’s pairing info. Older clients, the current terminal CLI and MCP cannot complete this pairing. |
| Cannot find received files | Desktop: Settings → File Save Path. iOS: share from `Documents/Received`. Android / HarmonyOS: use the save/export action. Export Android files before disconnecting, as its temporary received files are cleared when the session ends. |
| Main window closed but app still running | Closing hides the window. Use the tray/menu-bar exit command to quit. |
| Windows build without CUDA | Build with `--USE_CUDA=false`, or follow the [CUDA build instructions](BUILD_EN.md). Use `$env:CUDA_PATH` in PowerShell. |
| iOS artifact cannot be installed directly | Install from the [App Store](https://apps.apple.com/app/id6828859211), or sign the unsigned build yourself. See [iOS installation](../apps/ios/README.md). |

### Mac client video rendering

If Slint has no compatible Metal layer, CrossDesk draws video in the window using CPU pixel buffers and logs the fallback. If the video stays black, quit CrossDesk from the menu bar and run this command in Terminal to use software rendering for both the interface and the video.

```bash
SLINT_BACKEND=winit-software CROSSDESK_MACOS_VIDEO_RENDERER=software /Applications/CrossDesk.app/Contents/MacOS/CrossDesk
```

To isolate native VideoToolbox texture handling, quit the app and try the command below. When a compatible Metal layer is available, CrossDesk copies NV12 frames through the CPU and uploads them to Metal for drawing. Both commands apply to one launch. Reopen the app normally to restore your usual settings.

```bash
CROSSDESK_MACOS_VIDEO_RENDERER=cpu-upload /Applications/CrossDesk.app/Contents/MacOS/CrossDesk
```

### Repair macOS permissions

Release upgrades with compatible signing identities normally retain permissions. After upgrading an unsigned or ad-hoc build, quit the old app and launch the new version. It migrates Accessibility and Screen Recording in the background for the current user, then guides you through authorization. Completion is saved separately for each permission.

For failed or interrupted migrations, open **Settings → System permissions** and choose **Retry migration**. Choose **Later** to continue using the client. Affected host features become available after authorization. If access appears enabled while capture or input still fails, quit CrossDesk, remove the old entry from the affected privacy list, add `/Applications/CrossDesk.app` again, and reopen the app.

If the issue persists, quit CrossDesk and run only the command for the affected permission in the logged-in user's terminal.

```bash
# Screen Recording permission issue
tccutil reset ScreenCapture cn.crossdesk.app
# Accessibility permission issue
tccutil reset Accessibility cn.crossdesk.app
```

Reopen CrossDesk and grant the requested permission in System Settings. If entries for older paths or builds remain, remove the old entry from the affected permission list and add the current app again.

If the issue persists, export diagnostic logs from **Feedback & suggestions** and send the ZIP to your CrossDesk administrator with both OS versions, client versions, connection mode, and reproduction steps. Remove passwords and private device information from logs or screenshots before sharing them.
