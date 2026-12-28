# CrossDesk HarmonyOS

[Hướng dẫn sử dụng](../../docs/USER_GUIDE.md#harmonyos) · [Biên dịch và cài đặt](#biên-dịch) · [Thích ứng nền tảng PC](desktop-port/README.md) · [Tính năng di động](MOBILE_PARITY.md)

HarmonyOS PC chỉ giữ ứng dụng máy tính Slint chung; điện thoại và máy tính bảng dùng ứng dụng điều khiển ArkUI riêng. Đã bỏ giao diện ArkUI PC cũ, máy trạng thái phiên PC riêng và chương trình kiểm chứng Slint ban đầu.

| Thiết bị | Triển khai | Yêu cầu và ghi chú |
| --- | --- | --- |
| PC (`2in1`) | UI máy tính chung, logic nghiệp vụ và thích ứng HarmonyOS | API 26, arm64; [biên dịch, quyền và nghiệm thu máy tính](desktop-port/README.md) |
| Điện thoại / máy tính bảng | Ứng dụng điều khiển di động ArkUI | Tương thích API 20, đích API 26, arm64; [đối chiếu tính năng và nghiệm thu](MOBILE_PARITY.md) |

Cả hai vẫn là bản phát triển. Xem kiểm chứng giả lập đã hoàn tất và nghiệm thu thiết bị thật chưa hoàn tất trong tài liệu từng bản.

Phiên toàn màn hình trên điện thoại mặc định bật “Tự động xoay màn hình”. Kể cả khi Trung tâm điều khiển đã khóa hướng màn hình, hình ảnh từ xa vẫn xoay theo điện thoại mà không cần đổi cài đặt hệ thống. Tắt tùy chọn này trên thanh điều khiển phiên để khóa hướng hiện tại; khi kết nối lại sẽ dùng hướng ngang hoặc dọc đã lưu. Bạn cũng có thể tắt tùy chọn này trong “Cài đặt → Cài đặt phiên → Hướng màn hình” trước khi kết nối để khóa hướng dọc. Khi bật cài đặt riêng cho thiết bị, lựa chọn được lưu theo máy được điều khiển; nếu không thì dùng giá trị mặc định chung. Máy tính bảng và chế độ đa cửa sổ luôn theo cài đặt xoay của hệ thống.

## Chuột và bàn phím trên điện thoại và máy tính bảng

Khi kết nối tới máy Mac hoặc Windows, bàn phím ngoài có thể dùng trực tiếp bộ gõ tiếng Trung của máy từ xa. Khi chạm vào bàn phím hệ thống HarmonyOS, việc chọn từ vẫn diễn ra trên máy này. Nếu máy này đang soạn từ, hãy chọn từ hoặc hủy soạn từ trước.

Khi kết nối tới máy Mac, chọn **Phím tắt quen thuộc** trong **menu nổi → Ánh xạ phím**, khi đó Ctrl+C, Ctrl+V trên bàn phím ngoài sẽ gửi Command+C, Command+V. Bạn cũng có thể chọn **Vị trí phím** hoặc chỉnh riêng từng phím bổ trợ. Mặc định dùng phím gốc; phím tắt trên màn hình và chế độ chơi game không bị ảnh hưởng.

Ở cả chế độ bàn di chuột lẫn chạm trực tiếp, chạm một ngón để nhấp trái, chạm hai lần liên tiếp để nhấp đúp, vuốt thẳng để di chuyển con trỏ. Để kéo tệp, nhấn giữ trên mục cần kéo, chờ nút trái được giữ rồi mới di chuyển, nhấc tay để thả. Chạm hai ngón một lần hoặc nhấn nút phải ảo để nhấp phải. Vuốt hai ngón để cuộn trên máy từ xa, kéo ba ngón để di chuyển ảnh đã phóng to. Mục “Bàn phím” trong menu ưu tiên mở bộ gõ hệ thống. Trên thanh công cụ có thể chuyển sang bàn phím máy tính ở cuối màn hình, rồi chọn trang chữ cái và chữ số hoặc trang ký hiệu và phím chức năng.

## Chế độ chơi game trên di động

Sau khi kết nối máy được điều khiển, mở “Chế độ chơi game” trong menu nổi của phiên. Lần đầu vào chế độ chơi game sẽ dùng “Bố cục trống”, trên màn hình không có cần điều hướng hay nút thao tác. Những lần sau sẽ khôi phục bố cục dùng gần nhất.

Trong menu nổi, nhấn “Chuột ảo” để mở bảng nút. Chế độ chơi game chỉ hỗ trợ kiểu đi theo con trỏ: kéo mép trên bảng nút để di chuyển con trỏ, vuốt vùng trống vẫn xoay được góc nhìn. Khi chỉnh sửa phím chơi game, bảng nút tạm ẩn. Chế độ chơi game mặc định thu gọn bảng nút và nhớ riêng lựa chọn ẩn hiện lần trước.

Trong menu nổi, nhấn “Chỉnh sửa phím chơi game”, rồi nhấn tên bố cục trên thanh chỉnh sửa để chuyển sang “WASD”. Bố cục này gồm cần điều hướng WASD hỗ trợ di chuyển chéo và bốn nút thao tác: chuột trái, chuột phải, Space và R.

Khi kết nối máy Windows, macOS hoặc Linux hỗ trợ nhập chuột tương đối, vuốt vùng trống để xoay hướng liên tục; giữ LMB hoặc RMB rồi kéo để vừa bắn hoặc ngắm vừa xoay. Với máy được điều khiển đời cũ hoặc máy tính HarmonyOS, cần điều hướng và nút thao tác vẫn dùng được; nút chuột nhấp tại vị trí con trỏ hiện tại của ứng dụng.

Khi máy được điều khiển hỗ trợ nhập cảm ứng, ở chế độ chơi game bạn có thể chạm vào vùng ảnh ngoài các điều khiển để chọn điểm dịch chuyển trên bản đồ, kể cả trong lúc đang giữ cần điều hướng. Vuốt vùng trống vẫn xoay hướng nhìn. Khi cần kéo bản đồ hoặc thu phóng bằng hai ngón, có thể bật đồng thời “Cảm ứng gốc” để trò chơi tự xử lý cử chỉ ngoài các điều khiển; lúc đó giữ LMB hoặc RMB rồi kéo để xoay hướng.

Trong “Chỉnh sửa phím chơi game”, bạn có thể chỉnh bố cục theo nhu cầu của trò chơi.

- Nhấn “+” để thêm cần điều hướng, phím bàn phím hoặc nút chuột. Mỗi bộ bố cục có tối đa một cần điều hướng, số nút thao tác không có giới hạn cố định.
- Chạm vào điều khiển để chọn, viền vàng và phần trăm đánh dấu điều khiển đang chọn. Kéo một ngón để đổi vị trí, có thể kéo lên mép trên màn hình. Chụm hoặc mở hai ngón để đổi cỡ từ 50% đến 300%, nhấc một ngón là lưu.
- Chạm lần nữa vào điều khiển đang chọn để đổi phím, đặt kích thước hoặc xóa. Sau khi xóa cần điều hướng, thêm lại trong cùng bố cục sẽ khôi phục vị trí, kích thước và phím đã gán trước đó.
- Nhấn tên bố cục để mở “Bộ bố cục”, có thể nhân bản, đổi tên và chuyển bộ bố cục. Máy này lưu được tối đa 12 bộ.
- Khi thanh chỉnh sửa che điều khiển, nhấn “⇅” để chuyển thanh chỉnh sửa sang phía bên kia. Nhấn “✓” để hoàn tất và quay lại trò chơi.

## Phím tắt di động

Khi đã kết nối, thao tác quay lại của hệ thống sẽ thu gọn bảng hoặc bàn phím nổi đang mở, phiên điều khiển vẫn giữ kết nối. Muốn kết thúc phiên, chọn “Ngắt kết nối” trong menu nổi rồi xác nhận. Khi hệ thống giữ phím Esc vật lý, có thể gửi Esc bằng bàn phím nổi.

Điện thoại và máy tính bảng cung cấp thanh phím tắt thường dùng và mục “Thêm” trên bàn phím nổi hiện có; bảng thêm thay vùng phím, gồm “Thường dùng / Phím / Hệ thống / Của tôi”. Cấu hình sẵn thích ứng Windows, macOS, Linux từ xa; cấu hình hệ thống Linux cần chọn GNOME hoặc KDE Plasma. Điểm nhập hiện vẫn là bàn phím nổi ArkUI, chưa đổi thành bộ gõ hệ thống.

Bàn phím máy tính nổi gửi trực tiếp được F1–F12. Khi kết nối Windows, nhấn Win để mở hoặc đóng menu Start trên máy từ xa, nhấn Win+ rồi nhấn một phím khác để gửi tổ hợp phím.

Trang quản lý xử lý riêng nhập liệu cục bộ, hỗ trợ 16 tổ hợp tùy chỉnh, 8 mục ghim cho mỗi nền tảng từ xa, cùng sắp xếp, sửa và xóa. Cấu hình lưu trên máy; tổ hợp gửi bằng cùng một tác vụ hàng đợi native, nhả phím bổ trợ ngược thứ tự và kiểm tra thế hệ kết nối.

## Xác thực thiết bị đáng tin cậy trên di động

“Cài đặt → Thông tin ghép đôi máy này” trên điện thoại và máy tính bảng cho xem fingerprint và sao chép thông tin ghép nối. Dán vào “Thiết bị đáng tin cậy → Quản lý → Thêm thiết bị đáng tin cậy” trên máy được điều khiển và đối chiếu fingerprint, rồi có thể kết nối máy bật “Chỉ cho phép thiết bị đáng tin cậy điều khiển”; vẫn cần xác minh mật khẩu kết nối.

Chế độ di động dùng giao thức thách thức–đáp ứng Ed25519 chung; khóa riêng lưu bền qua AssetStore, cấm đồng bộ, không đưa vào bộ nhớ đệm, nhật ký hay thông tin ghép nối. Khởi động lại, xóa bộ nhớ đệm, đổi máy chủ và ID đăng nhập máy này không đổi khóa công khai; khóa đã khởi tạo hỏng, không khả dụng hoặc mất sẽ báo lỗi, không tự đổi khóa. Sau khi xóa dữ liệu ứng dụng hoặc cài lại, cần ghép nối lại.

## Biên dịch

Kho phụ thuộc theo chính sách Xmake Windows/macOS/Linux: dùng kho mặc định hoặc `XMAKE_GLOBALDIR` / `XMAKE_MAIN_REPO` do môi trường gọi chỉ định, không cố định hay kiểm tra commit kho. HarmonyOS PC và di động dùng chung quy tắc này; SDK, sản phẩm biên dịch và bộ nhớ đệm cài phụ thuộc vẫn tách theo nền tảng.

Chạy ở gốc kho mã; script biên dịch hiện dành cho macOS:

```bash
# Mặc định biên dịch PC: MiniRTC, Slint runtime, ứng dụng máy tính chung và HAP
python3 apps/harmony/scripts/build.py

# Biên dịch tăng dần PC: tái dùng runtime đã tạo; thay đổi bản vá vẫn kích hoạt biên dịch lại
python3 apps/harmony/scripts/build.py --reuse-runtime

# Điện thoại / máy tính bảng: ứng dụng điều khiển riêng, không gồm mã ghi hình và chèn nhập liệu PC
python3 apps/harmony/scripts/build.py --mobile

# Chỉ chuẩn bị phụ thuộc MiniRTC cho PC; không biên dịch lõi ArkUI PC cũ nữa
python3 apps/harmony/scripts/build.py --native-only

# Đóng gói lại bằng phụ thuộc native hiện có
python3 apps/harmony/scripts/build.py --hap-only --reuse-runtime
python3 apps/harmony/scripts/build.py --mobile --hap-only
```

`--release` chọn HAP release; phụ thuộc native mặc định dùng release. Xem tùy chọn cài PC, chọn thiết bị, số phiên bản, quyền và ký trong `python3 apps/harmony/scripts/build_desktop.py --help`, hoặc truyền trực tiếp cho `build.py` mặc định. Chỉ biên dịch lõi điều khiển di động thì dùng `--mobile --native-only`.

Cần DevEco Studio (SDK, Native SDK, Node, ohpm, hvigor, Java), Xmake 3.1.1+ và submodule MiniRTC đầy đủ. PC còn cần Python 3.12+, Rust 1.95+ và Slint compiler 1.19.1 bản máy chủ; di động cần Python 3.10+. Nếu Python hệ thống quá cũ, có thể dùng `/opt/homebrew/bin/python3`.

| Biến môi trường | Công dụng / mặc định |
| --- | --- |
| `DEVECO_STUDIO_HOME` | `/Applications/DevEco-Studio.app/Contents` |
| `DEVECO_SDK_HOME` | `$DEVECO_STUDIO_HOME/sdk`, chứa `default/openharmony/native` |
| `XMAKE_BIN` | `xmake` trong PATH; máy này cũng có thể chỉ định `$HOME/.local/bin/xmake` |
| `SLINT_COMPILER` | Slint compiler bản máy chủ; mặc định tìm bộ nhớ đệm 1.19.1 của Xmake |

Script dùng cấu hình Xmake và bộ nhớ đệm gói riêng, không đổi cấu hình máy tính ở gốc kho. Phiên bản Slint, libcurl và công cụ biên dịch Python do cấu hình biên dịch chỉ định; kho gói Xmake theo chính sách chọn ở trên. Biên dịch PC và di động dùng chung khóa để tránh ghi đè đồng thời phụ thuộc native.

## Biên dịch bằng GitHub Actions

Workflow `Build HarmonyOS` biên dịch chéo bản PC và bản điện thoại / máy tính bảng ARM64 trên runner Ubuntu 24.04 x64 của GitHub, và cũng được workflow chính `Build and Release` gọi. Có thể chạy thủ công riêng trong Actions; PR chạm tới HarmonyOS hoặc mã dùng chung cũng kích hoạt workflow này. Cả hai bản đều gọi `build.py --release` hiện có, kiểm tra ArkTS, thư viện động ARM64, phụ thuộc, quyền và loại thiết bị trong HAP thực, rồi chạy kiểm thử hồi quy phía máy chủ tương ứng. Workflow không dùng chứng chỉ ký, không cần cài DevEco trên máy hay có máy Mac.

Fork CrossDesk Postcard tắt toàn bộ workflow GitHub Actions nên không build HAP trên CI. Hãy dùng artifact của upstream kunkundi/crossdesk hoặc tự biên dịch bằng DevEco theo các bước bên dưới.

CI dùng **Command Line Tools 26.0.0.821 / API 26**, tải từ bản sao GitHub Release cố định của `ErBWs/ohos-sdk`. Bản sao này chuyển gói công cụ Linux thành tar.gz rồi chia nhiều phần; workflow cố định SHA-256 của tệp tar.gz sau khi ghép và kiểm tra trước khi giải nén. Đây là bản sao của cộng đồng, không phải dịch vụ CI do Huawei chính thức lưu trữ. Khi nâng cấp chuỗi công cụ phải đối chiếu cùng lúc phiên bản, API và checksum cố định, không chỉ sửa số phiên bản. SDK, Node, ohpm, hvigor trong CLI được ánh xạ sang bố cục DevEco mà script gốc dùng bằng liên kết trong thư mục tạm; Java dùng Temurin 21. Trình biên dịch Slint phía máy chủ dùng gói dựng sẵn chính thức 1.19.1 cho Linux x64 và kiểm tra SHA-256; runtime HarmonyOS vẫn được biên dịch chéo từ mã nguồn theo script gốc. Kiểm thử hồi quy phía máy chủ dùng Linux Clang qua `CXX=clang++` để đọc header của SDK; lựa chọn `c++` mặc định của test gốc được giữ nguyên. Phần này chỉ thích ứng môi trường build CI; đường dẫn mặc định trên máy và hành vi ứng dụng vốn nhắm tới macOS không đổi. Tác vụ HarmonyOS chạy độc lập, không phải điều kiện tiên quyết của bản phát hành các nền tảng khác; build lỗi sẽ hiện rõ, không coi việc bỏ qua tác vụ là thành công.

Khi thành công, tải hai Actions artifact `crossdesk-harmony-desktop-arm64-unsigned` và `crossdesk-harmony-mobile-arm64-unsigned`. Đây là **HAP chưa ký**, không phải gói phát hành chính thức cài được ngay; muốn cài lên thiết bị vẫn phải dùng cấu hình ký DevEco của bạn theo hướng dẫn bên dưới. Biên dịch và đóng gói thành công trên GitHub cũng không có nghĩa ghi hình, nhập liệu hay phiên relay trên thiết bị thật đã được nghiệm thu.

## Dự án và sản phẩm

| Ứng dụng | Tên gói ứng dụng trên Huawei Developer | Dự án DevEco được tạo |
| --- | --- | --- |
| PC | `com.chunkdash.crossdesk` | `apps/harmony/.native/slint-poc/desktop-project` |
| Điện thoại / máy tính bảng | `com.chunkdash.crossdesk.mobile` | `apps/harmony/.native/mobile-project` |

HAP đều nằm trong `entry/build/default/outputs/default/entry-default-unsigned.hap` của dự án tương ứng. Tên bộ nhớ đệm PC `slint-poc` được giữ để tái dùng bộ nhớ đệm Rust hiện có; mã nguồn không còn chương trình kiểm chứng.

`AppScope/app.json5` dùng tên gói di động. Khi script build PC tạo dự án máy tính, nó ghi tên gói PC riêng; hai bên dùng chung số phiên bản, biểu tượng và tài nguyên tên **CrossDesk**. Khi ký, chọn Profile của đúng ứng dụng tương ứng. Dữ liệu cục bộ của bản di động dùng tên gói cũ và của gói kiểm chứng PC cũ `cn.crossdesk.slintdesktop` không tự chuyển sang tên gói mới.

Dùng DevEco mở dự án được tạo để gỡ lỗi và ký. Hãy sửa mã nguồn thư mục này rồi chạy lại script; dự án được tạo không phải điểm vào mã nguồn. Biên dịch di động tạo lại thư mục nguồn và thư viện; PC dọn sản phẩm đích cầu nối cũ khi chuyển từ bản biên dịch cũ lần đầu. Đóng gói cả hai đều kiểm tra loại thiết bị, quyền, ArkTS, thư viện ARM64, SONAME và phụ thuộc trong HAP thực, từ chối thư viện có điểm vào đã bỏ.

Đặt tài liệu ký và cấu hình cục bộ ngoài kho hoặc trong `.native` đã bỏ qua; PC dùng `--signing-config` tường minh, không kế thừa chữ ký dự án di động. MiniRTC là submodule Git riêng; khi bàn giao cần giữ các thay đổi thích ứng HarmonyOS trong đó.

### Quyền clipboard trên di động

Điện thoại và máy tính bảng mặc định đồng bộ văn bản hai chiều. Tự động gửi văn bản của máy này cần `ohos.permission.READ_PASTEBOARD`, thuộc nhóm [quyền mở có giới hạn](https://developer.huawei.com/consumer/cn/doc/harmonyOS-guides/restricted-permissions/). Trước khi ký, hãy [xin quyền ACL](https://developer.huawei.com/consumer/cn/doc/app/agc-help-apply-acl-0000002394212138/) cho ứng dụng di động, sau khi được duyệt thì dùng Profile có quyền này. Tạo được HAP chưa ký không có nghĩa là ứng dụng đã được cấp quyền.

Trong phiên điều khiển ở foreground, CrossDesk chỉ [yêu cầu hệ thống cho đọc clipboard](https://developer.huawei.com/consumer/cn/doc/HarmonyOS-Guides/get-pastedata-permission-guidelines/) khi phát hiện văn bản mới sao chép. Nếu người dùng từ chối, vẫn có thể gửi thủ công bằng nút dán của hệ thống. Tắt “Tự động đồng bộ hai chiều văn bản clipboard” sẽ dừng cả tự động gửi từ máy này lẫn tự động ghi từ máy từ xa.

## Mã nguồn và kiểm chứng

- `desktop-port/`: dịch vụ nền tảng PC, cửa sổ, bộ gõ, thích ứng Slint và bản vá runtime; nghiệp vụ và UI biên dịch trực tiếp từ `apps/desktop`.
- `entry/src/main/`: trang ArkUI di động và cầu nối N-API di động.
- `native/mobile_session.*`, `media.*`: phiên điều khiển di động, xuất thẳng ra Surface qua OHCodec và hiển thị dự phòng NV12 bằng GLES.
- `native/audio.*`: dịch vụ phát OHAudio dùng chung hai bản.
- `native/capture*`, `input.*`: ghi màn hình PC và nhập liệu được điều khiển; `key_mapping.h` cũng được di động dùng.
- `libs/wire`: giao thức chung của kho mã.
- `libs/controller/include/file_transfer_core.h`: lõi truyền tệp chung cho HarmonyOS PC, nền tảng máy tính khác và di động; `mobile_file_transfer_session.h` chỉ giữ thích ứng vòng đời tệp di động.

Truyền tệp dùng chung logic chia khối, cửa sổ xác nhận, ghép lại sai thứ tự, hết hạn và hủy, giữ định dạng wire hiện có. PC tiếp tục dùng hàng đợi nhiều tệp, danh sách tiến độ, cài đặt thư mục và quy tắc thêm dấu thời gian khi trùng tên của máy tính chung, không xóa tệp gốc gửi. Trạng thái nhận máy tính cách ly theo kết nối và máy từ xa, phản hồi chỉ nhận ACK đúng máy từ xa, ngắt kết nối dọn tệp nhận chưa xong.

Trên điện thoại và máy tính bảng, mở “Truyền tệp” trong menu điều khiển từ xa, chọn “Tệp trên máy từ xa” để duyệt thư mục chính và ổ đĩa của máy tính, đánh dấu các tệp trong cùng một thư mục rồi nhấn “Tải xuống”. Mỗi lần chọn được tối đa 256 tệp. Chọn “Gửi tệp” để chọn nhiều tệp trên máy này; trong lúc đang gửi vẫn thêm tiếp được. Danh sách truyền hiển thị tiến độ từng mục và số tệp lỗi; từng mục gửi lỗi có thể thử lại riêng. Hàng đợi đọc lần lượt từng tệp, dọn bản sao tạm sau mỗi lần gửi xong hoặc thất bại. Tệp nhận được lưu trong thư mục con riêng và có thể lưu từng mục vào thư mục hệ thống. Khi xuất các tệp trùng tên, ứng dụng gợi ý tên tệp khác nhau.

```bash
python3 apps/harmony/tests/run.py --desktop --mobile
python3 apps/harmony/tests/verify_hap.py
python3 apps/harmony/tests/verify_hap.py --mobile \
  apps/harmony/.native/mobile-project/entry/build/default/outputs/default/entry-default-unsigned.hap
```

Kiểm thử phía máy chủ bao phủ giao thức, nhập liệu, ghi hình, màn hình, keyboard hook, cửa sổ, bộ gõ, trạng thái tự khởi động và vòng đời di động. Chúng dùng khai báo SDK và giao diện hệ thống mô phỏng; ghi màn hình, cấp quyền nhập liệu, đa màn hình, âm thanh, nền và phiên dài hạn trên thiết bị thật vẫn cần nghiệm thu thiết bị.
