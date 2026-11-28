-- Mở lại hai recipe glib và upnp-libxml2 của MiniRTC để bản phát hành không còn mang thư
-- mục cài đặt của xmake trên máy build. Chỉ được include khi bật
-- CROSSDESK_REMAP_BUILD_PATHS (xem xmake/build_paths.lua), sau khi MiniRTC đã định nghĩa
-- hai package này. Gọi lại package() với cùng tên chỉ nối thêm cấu hình và patch, không thay
-- on_load hay on_install của recipe gốc.
--
-- Patch ghi vào thư viện các thư mục chuẩn chỉ root/admin mới ghi được, thay cho installdir
-- của xmake. Hash của package chỉ tính config chứ không tính patch, nên config
-- neutral_paths (do build_paths.lua bật) bảo đảm bản đã vá không dùng lại bản cũ trong cache.

package("glib")
    add_configs("neutral_paths", {description = "Compile build-machine independent default directories into the library.", type = "boolean"})
    -- GIO_MODULE_DIR, GLIB_LOCALE_DIR, GLIB_CHARSETALIAS_DIR và LOCALSTATEDIR. Trên Windows
    -- glib tự tính thư mục locale và module theo vị trí DLL lúc chạy.
    add_patches("2.84.1", path.join(os.scriptdir(), "patches", "glib", "2.84.1", "neutral-paths.patch"),
        "be9ba8bf690c1c863714a5d3ce14dcf7b27588721cc9b2513c25f2b8f1ffd07d")
package_end()

package("upnp-libxml2")
    add_configs("neutral_paths", {description = "Compile build-machine independent default directories into the library.", type = "boolean"})
    -- Thư mục catalog XML mặc định. libxml2 tách danh sách catalog theo khoảng trắng nên
    -- đường dẫn Windows không được chứa dấu cách.
    add_patches("2.14.6", path.join(os.scriptdir(), "patches", "upnp-libxml2", "2.14.6", "neutral-paths.patch"),
        "e608a2949dac49bf9a07f85e275c89ae491a84e74a69a978ae86288078760297")
package_end()
