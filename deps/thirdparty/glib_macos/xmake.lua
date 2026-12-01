-- Mở lại recipe glib của MiniRTC để bản macOS không gọi pipe2. Được include sau khi MiniRTC
-- đã định nghĩa package này; gọi lại package() với cùng tên chỉ nối thêm cấu hình và patch,
-- không thay on_load hay on_install của recipe gốc.
--
-- pipe2 chỉ có từ macOS 27. Khi build bằng SDK macOS 27 với deployment target thấp hơn, phép
-- thử chỉ link của Meson vẫn thấy hàm, glib bật HAVE_PIPE2 và binary weak-import _pipe2. Trên
-- macOS 14 đến 26 ký hiệu đó là NULL, nên mỗi lần ICE tạo main context (mỗi kết nối) tiến trình
-- crash ở địa chỉ 0. Patch bỏ pipe2 khỏi danh sách hàm cần dò trên Darwin để glib dùng nhánh
-- pipe + fcntl sẵn có. MiniRTC đã làm việc này cho iOS; recipe ở đây phủ macOS.
--
-- Hash của package chỉ tính config chứ không tính patch, nên config chỉ đọc
-- macos_pipe_revision bảo đảm bản đã vá không dùng lại glib cũ trong cache.

package("glib")
    if is_plat("macosx") then
        add_configs("macos_pipe_revision", {default = "1", type = "string", readonly = true,
            description = "Use pipe and fcntl on macOS deployment targets without pipe2"})
        add_patches("2.84.1", path.join(os.scriptdir(), "patches", "2.84.1", "macos-pipe2.patch"),
            "540e03f5aa6af119ad5aa042d83dab46c8dcde89a024c06aae4a55a35ae050cb")
    end
package_end()
