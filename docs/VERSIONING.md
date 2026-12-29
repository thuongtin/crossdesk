# Quản lý phiên bản và phát hành

[Về trang chủ](../README.md) · [Tự biên dịch](BUILD.md)

## Xem phiên bản đã cài

Trên máy tính, mở **Menu → Giới thiệu**; trên thiết bị di động, mở **Cài đặt → Giới thiệu**. Khi báo cáo sự cố, cung cấp phiên bản cả máy điều khiển và máy được điều khiển; nếu dùng CLI hoặc MCP, nên cung cấp cả phiên bản bộ công cụ.

Phiên bản trên trang tải, phiên bản ứng dụng hiển thị và mã nguồn hiện tại của kho mã không nhất thiết giống nhau. Khi cần tái hiện một gói cài, ưu tiên tag hoặc commit nguồn ghi ở trang giới thiệu hay thông tin nguồn mở, thay vì tải thẳng nhánh mới nhất.

Chỉ đổi ngày biên dịch không kích hoạt nhắc nâng cấp máy tính; cập nhật so sánh phiên bản số và số bản vá. Xem cách cập nhật trong [hướng dẫn cập nhật](UPDATER.md).

## Quản lý phiên bản mã nguồn

Dùng `python3 scripts/version.py` ở thư mục gốc kho mã để xem, sửa và kiểm tra phiên bản; cần Python 3.9 hoặc mới hơn, không cần phụ thuộc bên thứ ba. Máy tính, Android, iOS và HarmonyOS dùng chung phiên bản ứng dụng. Khi đặt hoặc tăng phiên bản phát hành ứng dụng, script đồng bộ luôn MCP, CLI, plugin DSH và phụ thuộc native của MCP. Phần mở rộng Pi có số riêng. Script chỉ sửa cấu hình nguồn, không tạo tag Git, commit, biên dịch hay phát hành gói cài.

Khi chuẩn bị phát hành ứng dụng, chỉ cần đặt phiên bản một lần, rồi kiểm tra theo tag sẽ đẩy. Ví dụ dưới đây dùng `v1.7.12`.

```sh
python3 scripts/version.py set client 1.7.12
python3 scripts/version.py check --release v1.7.12
```

| Ví dụ tag phát hành | Lệnh đặt | Phiên bản nguồn ứng dụng | Phiên bản MCP, CLI, DSH |
| --- | --- | --- | --- |
| `v1.7.12` hoặc `v1.7.12-20261215` | `set client 1.7.12` | `1.7.12` | `1.7.12` |
| `v1.7.12-1` hoặc `v1.7.12-1-20261215` | `set client 1.7.12-1` | `1.7.12` | `1.7.12-1` |

Sau khi đẩy tag phiên bản chính `v*`, ứng dụng phát hành thành công thì CLI và MCP cùng phiên bản được phát hành tự động. Ngày biên dịch không ghi vào phiên bản npm. Khi chỉ tăng số bản sửa nóng, phiên bản cơ sở của ứng dụng và số bản dựng di động giữ nguyên. Phiên bản có hậu tố như `-1` phát hành lên `next`, phiên bản không hậu tố lên `latest`.

## Xem và kiểm tra

```sh
python3 scripts/version.py show
python3 scripts/version.py show client
python3 scripts/version.py show mcp
python3 scripts/version.py show --json
python3 scripts/version.py show desktop --field version
python3 scripts/version.py check
```

`check` xác minh định dạng phiên bản, số bản dựng di động, trường trùng và thống nhất phiên bản nhóm. Nếu không khớp, trả mã thoát khác không và chỉ rõ thành phần; dùng `set client <phiên-bản>` để thống nhất ứng dụng và công cụ, `set cli <phiên-bản>` hoặc `set mcp <phiên-bản>` để thống nhất CLI, MCP, DSH và phụ thuộc native. Kiểm tra riêng bất kỳ ứng dụng nào cũng kiểm tra toàn bộ ứng dụng; `check cli` và `check mcp` đều kiểm tra cả nhóm công cụ.

GitHub Action `Check component versions` chạy mọi kiểm tra khi push, PR và chạy thủ công. Khi đẩy tag phát hành `v*`, `android-v*` hoặc `ios-v*`, bước `check` của từng quy trình biên dịch còn đối chiếu phiên bản ứng dụng và công cụ với tag, dừng nếu không khớp. Phát hành riêng Android hoặc iOS không kích hoạt phát hành npm.

## Thành phần có thể quản lý

| Tham số thành phần | Nguồn phiên bản và phạm vi đồng bộ |
| --- | --- |
| `client` | Quản lý thống nhất phiên bản phát hành ứng dụng và công cụ, giữ riêng số bản dựng Android, iOS, HarmonyOS. `mobile` là bí danh cùng nhóm |
| `desktop` | Sửa phiên bản đồng bộ mọi ứng dụng và phiên bản công cụ. Ghi vào giá trị mặc định `CROSSDESK_VERSION` trong `apps/desktop/xmake/options.lua`, dùng chung Windows, macOS, Linux |
| `android` | Sửa phiên bản đồng bộ mọi ứng dụng và phiên bản công cụ. `--build` và `bump android build` chỉ đặt `crossdeskVersionCode` của Gradle |
| `ios` | Sửa phiên bản đồng bộ mọi ứng dụng và phiên bản công cụ. `--build` và `bump ios build` chỉ đặt `CURRENT_PROJECT_VERSION`, đồng bộ Debug và Release |
| `harmony` | Sửa phiên bản đồng bộ mọi ứng dụng và phiên bản công cụ. `--build` và `bump harmony build` chỉ đặt `versionCode` của `AppScope/app.json5` |
| `cli` | Đồng bộ CLI, MCP, DSH và phụ thuộc CLI của MCP; CLI ghi vào `apps/cli/package.json` và `apps/cli/xmake.lua`, năm gói native theo nền tảng và gói đầu vào kế thừa phiên bản này khi đóng gói |
| `mcp` | Cùng phạm vi sửa với `cli`; MCP ghi vào `apps/mcp/package.json`, phiên bản gốc và gói gốc trong tệp khóa, phiên bản gói thư mục tích hợp DSH và `NATIVE_VERSION` trong `src/native.ts` |
| `pi` | Phiên bản phần mở rộng trong `apps/cli/plugins/pi/package.json` |

Nếu thành phần npm có `package-lock.json`, script đồng bộ phiên bản gốc và `packages[""].version`, không đổi phiên bản gói phụ thuộc. DSH phân phối cùng MCP, không cần đặt phiên bản phát hành DSH riêng. Mô tả mô-đun HarmonyOS, `modelVersion` SDK và phiên bản thư viện kiểu cục bộ không thuộc phiên bản phát hành ứng dụng, giữ mục đích riêng.

## Đặt phiên bản

Các lệnh sau đều là ví dụ; thay bằng phiên bản chuẩn bị phát hành:

```sh
python3 scripts/version.py set client 1.7.12 --android-build 11 --ios-build 12 --harmony-build 10007
python3 scripts/version.py set mcp 1.8.0-rc.1
python3 scripts/version.py set pi 0.1.1
```

Mọi lệnh sửa hỗ trợ `--dry-run`, hiện trước khác biệt tệp sắp sửa:

```sh
python3 scripts/version.py set client 1.7.12 --dry-run
```

Tham số phiên bản của `set` là `X.Y.Z`, bản sửa nóng của ứng dụng dùng `X.Y.Z-N`, bỏ tiền tố `v` và ngày biên dịch. CLI, MCP, Pi còn hỗ trợ bản tiền phát hành như `X.Y.Z-rc.N`. Mỗi phần phiên bản cơ sở của ứng dụng giới hạn `0–65535` để phù hợp tài nguyên phiên bản Windows.

`set client` có thể nhận riêng `--android-build`, `--ios-build`, `--harmony-build`, không nhận `--build` mơ hồ. `set android 1.7.7 --build 5` cũng đặt phiên bản phát hành mọi ứng dụng thành `1.7.7`, nhưng `--build 5` chỉ đặt số bản dựng Android, các nền tảng di động khác tăng theo số riêng. `set ios`, `set harmony` xử lý tương tự; `set desktop` cũng đồng bộ mọi ứng dụng nhưng không nhận `--build`.

Khi phiên bản cơ sở của một nền tảng di động thay đổi mà không chỉ định số bản dựng, số đó tự tăng một. Nếu phiên bản cơ sở không đổi, script giữ nguyên số bản dựng nhưng vẫn đồng bộ phiên bản công cụ. Ví dụ, từ mọi ứng dụng `1.7.6`, số bản dựng Android / iOS / HarmonyOS lần lượt `4` / `6` / `10001`, chạy `set client 1.7.7` cho kết quả mọi ứng dụng `1.7.7`, số bản dựng `5` / `7` / `10002`. Khi sửa lệch phiên bản, chỉ nền tảng thực sự đổi phiên bản tự tăng số bản dựng. Số chỉ định rõ không được giảm; khi đổi phiên bản ứng dụng, số bản dựng bắt buộc tăng. Script thống nhất dùng số nguyên dương: Android tối đa `2100000000`, iOS tối đa `9999`, HarmonyOS tối đa `2147483647`.

Trước khi sửa, xác minh mọi trường đích; nếu thất bại không ghi tệp. Ghi giữ định dạng và quyền tệp, thay thế nguyên tử từng tệp. Nếu ghi lỗi, thử khôi phục tệp đã ghi; sau sửa vẫn nên kiểm tra `git diff`.

## Tăng phiên bản

```sh
python3 scripts/version.py bump cli patch
python3 scripts/version.py bump mcp minor
python3 scripts/version.py bump client patch
python3 scripts/version.py bump client major --dry-run
python3 scripts/version.py bump android build
```

`major`, `minor`, `patch` tăng số tương ứng, đặt các phần thấp hơn về không. Ví dụ `1.2.3` tăng `minor` thành `1.3.0`. Tăng phiên bản trên `client`, `mobile` hoặc bất kỳ ứng dụng nào đều đồng bộ tăng phiên bản mọi ứng dụng và công cụ, tăng riêng số bản dựng di động. `bump cli` và `bump mcp` chỉ đồng bộ CLI, MCP, DSH và phụ thuộc native MCP. Nếu trong nhóm vốn không khớp, dùng `set` để chỉ rõ phiên bản thống nhất trước.

`bump android build`, `bump ios build`, `bump harmony build` chỉ tăng số bản dựng nền tảng chỉ định, giữ nguyên các nền tảng khác; không có `bump client build` hay `bump mobile build`. Khi đang là bản tiền phát hành, dùng `set` chỉ rõ phiên bản tiếp theo, ví dụ `set mcp 1.8.0-rc.2` hoặc `set mcp 1.8.0`.

## Phiên bản chung của CLI, MCP và DSH

Phiên bản CLI, MCP, siêu dữ liệu tích hợp DSH và phụ thuộc native MCP phải giống hoàn toàn, kể cả hậu tố tiền phát hành. Có thể xem phiên bản nguồn hiện tại bằng `python3 scripts/version.py show mcp`. Khi chuẩn bị riêng bản tiền phát hành công cụ, có thể dùng `set mcp` hoặc `set cli`; lần đặt phiên bản phát hành ứng dụng tiếp theo sẽ đồng bộ lại.

Gói npm MCP chung tạo phụ thuộc chính xác cho năm gói nền tảng từ `NATIVE_VERSION`. `--version` của MCP, bắt tay giao thức phía máy chủ và bảng MCP Apps đều dùng phiên bản gói. DSH phân phối cùng gói MCP, không phát hành phiên bản plugin riêng.

Sau khi phiên bản chính phát hành thành công, [`Build and Release`](../.github/workflows/build.yml) tạo cùng lúc hai tag `cli-v<phiên-bản>` và `mcp-v<phiên-bản>` trên cùng commit. Nếu một trong hai tag đã trỏ tới commit khác, quy trình dừng và giữ nguyên tag cũ. Quy trình phát hành và kiểm chứng năm gói native theo nền tảng cùng đầu vào CLI trước, rồi cài và tự kiểm tra MCP trên cả năm nền tảng; tất cả đạt mới phát hành gói MCP chung.

Tóm tắt của bước `Publish CLI and MCP to npm` trong quy trình chính có liên kết tới hai lần phát hành. Nếu phát hành npm thất bại, sửa nguyên nhân rồi chọn **Re-run failed jobs** ở quy trình chính. Quy trình dùng lại bản ghi phát hành chính thức của cùng tag và commit, bỏ qua phần đã thành công và chỉ chạy lại phần lỗi. Lần diễn tập không tính là phát hành chính thức.

Các job npm này chỉ chạy trong kho upstream `kunkundi/crossdesk`. Fork không phát hành gì lên npm và phát hành bằng script trên máy, xem [quy trình phát hành](RELEASE.md).

Quy trình biên dịch CLI tạo kèm gói cài `crossdesk-mcp-<nền-tảng>` cho từng nền tảng. Nếu phiên bản nguồn không khớp, biên dịch, đóng gói MCP và kiểm tra phát hành báo lỗi; gói cài nền tảng còn yêu cầu phiên bản gói gốc truyền vào khớp. Phiên bản công cụ không ảnh hưởng phiên bản ứng dụng và phần mở rộng Pi.

## Phối hợp biên dịch và phát hành

Bản fork CrossDesk Postcard không dùng `apps/desktop/resources/release-notes.json` cho hộp thoại: lần đầu mở ứng dụng sau khi cài mới hoặc nâng cấp, hộp thoại Release Notes hiện mục `## Changes` trong release notes tiếng Anh của bản fork, được nhúng vào bản build lúc build (xem bước 3 của `docs/RELEASE.md`), mỗi phiên bản một lần và không có thông tin tài trợ. Khi phát hành bản fork chỉ cần viết release notes, không sửa tệp JSON đó. Quy trình gốc của upstream: mỗi lần phát hành phiên bản máy tính hoặc bản vá, ghi các thay đổi dành cho người dùng vào `release-notes.json`, mỗi thay đổi một mục; hộp thoại “Nội dung cập nhật” hiển thị các thay đổi đó theo ngôn ngữ giao diện (thiếu bản dịch thì dùng tiếng Anh) kèm thông tin tài trợ, và quy trình phát hành upstream tạo phần tóm tắt tiếng Trung và tiếng Anh trong GitHub Release và manifest cập nhật từ chính tệp này.

Phiên bản ứng dụng đồng thời điều khiển mặc định Xmake cục bộ và phiên bản mặc định khi biên dịch nhánh GitHub Actions không nhập `desktop_version`. Cấu hình Xmake hiện có có thể giữ bộ nhớ đệm, nên cấu hình lại; `--CROSSDESK_VERSION` tường minh, `desktop_version` Actions và tag phát hành tiếp tục ghi đè mặc định theo quy trình cũ. Phát hành chính thức nên khớp phiên bản cơ sở tag với phiên bản nguồn ứng dụng. Ngày và hậu tố hotfix vẫn do quy trình phát hành xử lý, script này không sửa định dạng tag hiện có. Các nền tảng có thể biên dịch và phát hành riêng nhưng dùng cùng phiên bản phát hành nguồn.

Sau khi sửa và kiểm tra, rà soát, commit và push nguồn. Khi phát hành CrossDesk ở upstream, chỉ cần đẩy tag phiên bản chính, ví dụ `v1.7.12` hoặc `v1.7.12-1`. Nếu phát hành riêng phiên bản công cụ, vẫn có thể đẩy `cli-v<phiên-bản>` trước, đợi CLI phát hành thành công rồi đẩy `mcp-v<phiên-bản>` từ cùng commit. Di động tiếp tục dùng `android-v<phiên-bản>-YYYYMMDD`, `ios-v<phiên-bản>-YYYYMMDD`. Không ghi đè bản đã phát hành bằng nội dung khác.

Tài liệu liên quan: [biên dịch máy tính](BUILD.md) · [phát hành CLI](../apps/cli/docs/npm-distribution.md#ci-và-phát-hành) · [phát hành MCP](../apps/mcp/DEVELOPMENT.md#phát-hành-lên-npm-qua-github-actions).
