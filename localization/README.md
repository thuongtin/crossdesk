# Bản địa hóa giao diện CrossDesk

Ứng dụng máy tính và ứng dụng di động Android, iOS, HarmonyOS hỗ trợ 13 ngôn ngữ giao diện sau:

| Ngôn ngữ | Mã định danh |
| --- | --- |
| Tiếng Trung giản thể | `zh-Hans` |
| English | `en` |
| Русский | `ru` |
| Tiếng Trung phồn thể | `zh-Hant` |
| Tiếng Nhật | `ja` |
| 한국어 | `ko` |
| Deutsch | `de` |
| Français | `fr` |
| Español | `es` |
| Português (Brasil) | `pt-BR` |
| Türkçe | `tr` |
| עברית | `he` |
| Tiếng Việt | `vi` |

## Chọn ngôn ngữ

<<<<<<< db5712e7
- Bản cài đặt mới của ứng dụng máy tính mặc định dùng tiếng Anh, kể cả khi giá trị ngôn ngữ đã lưu bị hỏng; tiếng Việt được dịch đầy đủ, bạn có thể chọn tiếng Việt, ngôn ngữ khác hoặc “Theo hệ thống” trong cài đặt. Lựa chọn ngôn ngữ trong cấu hình hiện có được giữ: ý nghĩa 0–9 không đổi, 10 vẫn là “Theo hệ thống”, 11 là tiếng Việt, 12 là tiếng Thổ Nhĩ Kỳ, 13 là tiếng Hebrew. Trong bảng chuỗi, tiếng Việt là cột 12 (đếm từ 0).
- Thiết bị di động dùng ngôn ngữ hệ thống; Android và iOS cũng hỗ trợ cài đặt ngôn ngữ ứng dụng do hệ điều hành cung cấp.
- Biến thể vùng khớp với ngôn ngữ tương ứng; tiếng Trung ưu tiên nhận diện `Hans` / `Hant`, Đài Loan, Hồng Kông, Ma Cao dùng phồn thể. Các biến thể vùng tiếng Bồ Đào Nha dùng chung bản dịch tiếng Bồ Đào Nha Brazil.
- Nền tảng hỗ trợ danh sách ngôn ngữ ưu tiên của hệ thống dùng ngôn ngữ khả dụng trong danh sách; nếu không khớp thì dùng tiếng Việt. Tài nguyên mặc định Android là tiếng Việt, tiếng Anh dùng `values-en`; vùng phát triển iOS là `vi`; HarmonyOS cũng dùng tiếng Việt khi không cung cấp ngôn ngữ hoặc đọc thất bại. Mở lại ứng dụng sau khi đổi ngôn ngữ hệ thống để bảo đảm mọi trang và chuỗi trạng thái đều cập nhật.
- Chỉ dịch giao diện ứng dụng. Không dịch tên thiết bị từ xa, tên tệp, nội dung người dùng nhập, thông báo máy chủ và nội dung giao thức. Chính sách quyền riêng tư của phiên bản này có bản dịch tiếng Việt và giữ bản tiếng Anh; giấy phép bên thứ ba giữ nguyên văn.
=======
- 新安装的桌面端默认“跟随系统”，也可以在设置中手动指定语言。已有配置中的中文、英文、俄文选择继续保留。
- 移动端使用系统语言；Android 和 iOS 同时支持操作系统提供的应用语言设置。
- 地区变体匹配相应语言；中文优先识别 `Hans` / `Hant`，台湾、香港、澳门使用繁体。葡萄牙语地区变体共用巴西葡萄牙语文案。
- 支持系统首选语言列表的平台使用其中可用的语言，没有匹配项时回退到英文。修改系统语言后重新打开应用可确保所有页面与状态文案更新。
- Windows 安装程序、卸载程序及服务修复工具跟随当前用户的 Windows 显示语言，不读取客户端的语言设置。没有匹配项时使用英文。
- 只翻译应用界面。远端设备名称、文件名、用户输入、服务器公告和协议内容不作翻译。隐私政策正文使用项目已发布的中文或英文版本，第三方许可证保留原文。
>>>>>>> upstream-v1.7.11-2-20261215

## Khi ngôn ngữ hiển thị không đúng

Trước hết kiểm tra ngôn ngữ ưu tiên của hệ thống hoặc cài đặt ngôn ngữ ứng dụng, rồi mở lại CrossDesk. Trên máy tính, bạn cũng có thể chọn ngôn ngữ thủ công trong cài đặt và lưu. Tên thiết bị, nội dung tệp và thông báo không được dịch mà giữ nguyên là hành vi bình thường.

Nếu phát hiện bản dịch giao diện sai hoặc chữ bị cắt, hãy báo cho quản trị viên CrossDesk, cung cấp ngôn ngữ sử dụng, phiên bản ứng dụng, trang đang xem và bản dịch đề xuất. Hãy che mật khẩu kết nối và nội dung riêng tư trong ảnh chụp.

## Bảo trì tài nguyên


`catalog.json` là điểm chỉnh sửa duy nhất; kết quả sinh được đưa vào thư mục từng nền tảng và commit, ứng dụng không phụ thuộc dịch vụ dịch khi chạy.

```sh
python3 localization/generate.py
python3 localization/generate.py --check
```

<<<<<<< db5712e7
Trình sinh dùng thư viện chuẩn Python, xuất bảng chuỗi C++ máy tính, tài nguyên gốc và khai báo ngôn ngữ Android, tài nguyên `.lproj` iOS và bảng chuỗi HarmonyOS. `--check` kiểm tra độ bao phủ ngôn ngữ, chỗ giữ chỗ định dạng và các tệp sinh có đồng bộ hay không.
=======
生成器使用 Python 标准库，输出桌面 C++ 文案表、Windows 安装和服务修复文案、Android 原生资源及语言声明、iOS `.lproj` 资源，以及 HarmonyOS 文案表。`--check` 检查语言覆盖、格式占位符和生成文件是否同步。

Windows 安装和卸载文案在 `installer` 中登记，独立服务修复脚本的文案在 `repair` 中登记，两者都引用 `strings`。生成的 `installer_languages.nsh` 和 `repair_languages.cmd.in` 随源码提交，打包时无需运行 Python。新增语言时同步更新 `windows_resources` 中的 NSIS 语言映射，保持英文排在首位。
>>>>>>> upstream-v1.7.11-2-20261215

Khi thêm chuỗi, cung cấp bản dịch mọi ngôn ngữ trong `strings` và thêm vào danh sách nền tảng tương ứng trong `platforms`. Khóa đặt tên cho máy tính cũng thêm vào `desktop`; khóa dùng bởi Slint được nối vào cuối danh sách `slint`, không được sắp xếp lại chỉ số hiện có. Thứ tự cột trong `languages` chính là chỉ số ngôn ngữ của máy tính và HarmonyOS; tiếng Việt luôn đứng cuối, nên ngôn ngữ mới chèn ngay trước `vi`, sau đó cập nhật `kVietnameseLanguage`, `kSystemLanguage` và ánh xạ giá trị cấu hình trong `ConfigCenter`. Giá trị lưu trong cấu hình máy tính không đổi khi thêm ngôn ngữ: 0–9 là chỉ số gốc, 10 là “Theo hệ thống”, 11 là tiếng Việt, 12 là tiếng Thổ Nhĩ Kỳ, 13 là tiếng Hebrew; ngôn ngữ mới dùng giá trị tiếp theo. Tài nguyên tiếng Hebrew của Android nằm trong `values-iw`, `locales_config.xml` vẫn khai báo `he`; hệ thống trả về mã cũ `iw` cũng được nhận là tiếng Hebrew.

Cần giữ đầy đủ chỗ giữ chỗ: Android/HarmonyOS dùng dạng vị trí như `{0}`; iOS dùng định dạng vị trí như `%1$@`; chuỗi máy tính hiện có dùng định dạng vốn có. Các ngôn ngữ có thể đổi vị trí chỗ giữ chỗ nhưng không được đổi số lượng hoặc kiểu. Bản dịch ban đầu của ngôn ngữ mới có phần được máy hỗ trợ; trước khi phát hành, người dùng ngôn ngữ tương ứng nên rà soát thuật ngữ, giọng văn và văn bản dài.
