-- Bản phát hành macOS và Windows từng mang đường dẫn tuyệt đối của máy build: thư mục home
-- của tài khoản build, nơi chứa thư mục toàn cục của xmake và cargo. Option
-- CROSSDESK_REMAP_BUILD_PATHS đổi tiền tố đó thành "~" lúc biên dịch, cho cả target của
-- CrossDesk lẫn package của xmake. Script release bật option này; build thường không đổi gì,
-- còn Linux build trong bwrap với HOME=/root nên không cần. Xem docs/RELEASE.md.
--
-- Phần việc gồm:
-- - Cờ biên dịch của target CrossDesk và cờ cxflags cho package xmake qua add_requireconfs.
-- - Slint (Rust) dùng --remap-path-prefix qua config remap_build_paths của recipe.
-- - Đường dẫn mặc định mà OpenSSL, gettext, glib và libxml2 ghi vào thư viện (không phải
--   tên tệp nguồn) được thay trong deps/thirdparty/xmake.lua bằng config neutral_paths.

option("CROSSDESK_REMAP_BUILD_PATHS")
    set_default(false)
    set_showmenu(true)
    set_description("Map the build machine's home directory to ~ in macOS and Windows release binaries")
option_end()

-- Công cụ chạy lúc build không lọt vào bản phát hành. Không gắn cờ cho chúng để giữ nguyên
-- hash và bản dựng sẵn. OpenSSL ghi nguyên chuỗi CFLAGS vào thư viện (lệnh "openssl
-- version -f"), nên không được nhận cờ chứa đường dẫn home; recipe riêng của nó dùng
-- no-filenames thay thế.
--
-- Mẫu loại trừ so với tên cuối của đường dẫn phụ thuộc. Phụ thuộc host mang nhãn, ví dụ
-- "cmake~host" hay "cmake~slint", nên mỗi tên có thêm "*" ở cuối ("*" không vượt qua dấu ".").
local unmapped_packages = {
    "openssl*", "python*", "ca-certificates*", "rust*", "cmake*", "ninja*", "meson*", "nasm*",
    "pkgconf*", "pkg-config*", "strawberry-perl*", "jom*"
}

-- Thư mục home của tài khoản build, dùng dấu "/" và không có "/" ở cuối. Dừng với thông báo
-- rõ ràng thay vì sinh cờ hỏng khi không đọc được hoặc khi đường dẫn có ký tự phải quote.
local function _build_home()
    local name = is_host("windows") and "USERPROFILE" or "HOME"
    local home = (os.getenv(name) or ""):gsub("\\", "/")
    home = home:gsub("/+$", "")
    local absolute = is_host("windows") and home:find("^%a:/[^/]") or home:find("^/[^/]")
    if not absolute or home:find("[%s\"'%%]") then
        raise("CROSSDESK_REMAP_BUILD_PATHS needs %s to be an absolute path without spaces, quotes or %%", name)
    end
    return home
end

function setup_build_path_remap()
    if not has_config("CROSSDESK_REMAP_BUILD_PATHS") then
        return
    end
    if not is_plat("macosx", "windows") then
        raise("CROSSDESK_REMAP_BUILD_PATHS supports macOS and Windows only")
    end
    local home = _build_home()
    local unmapped = table.join(unmapped_packages)
    local flag
    if is_plat("windows") then
        -- MSVC cắt tiền tố khỏi __FILE__ và thông tin debug, nhận cả hai kiểu dấu gạch. Dạng
        -- "\" có quote làm hỏng dòng lệnh của cmd, nên chỉ dùng dạng "/" không quote.
        flag = "/d1trimfile:" .. home .. "/"
        -- libyuv build bằng clang-cl (minirtc), không hiểu cờ riêng của MSVC.
        table.insert(unmapped, "libyuv")
        add_requireconfs("**libyuv", {configs = {cxflags = "/clang:-ffile-prefix-map=" .. home .. "/=~/"}})
    else
        -- Gồm -fdebug-prefix-map, -fmacro-prefix-map và -fcoverage-prefix-map.
        flag = "-ffile-prefix-map=" .. home .. "/=~/"
        add_mxflags(flag)
    end
    add_cxflags(flag)
    add_requireconfs("**|" .. table.concat(unmapped, "|"), {configs = {cxflags = flag}})
    add_requireconfs("slint", {configs = {remap_build_paths = true}})
end
