-- Bản sao recipe libintl của xmake-repo (Apache-2.0, commit ed0a4fc50; giấy phép ở
-- ../XMAKE_REPO_LICENSE.md), rút gọn về gettext 1.0 trên macOS và Windows.
-- port/1.0/xmake.lua được chép nguyên văn. Chỉ được include khi bật
-- CROSSDESK_REMAP_BUILD_PATHS (xem xmake/build_paths.lua).
--
-- Port ghi installprefix vào LOCALEDIR và INSTALLPREFIX của thư viện. Khi
-- neutral_paths = true, giá trị đó là thư mục chuẩn chỉ root/admin mới ghi được thay vì
-- installdir của xmake trên máy build. Tệp vẫn được cài vào installdir như cũ.
package("libintl")
    set_homepage("https://www.gnu.org/software/gettext/")
    set_description("GNU gettext runtime")

    add_urls("https://mirrors.dotsrc.org/gnu/gettext/gettext-$(version).tar.xz",
             "https://ftpmirror.gnu.org/gnu/gettext/gettext-$(version).tar.xz",
             "https://ftp.gnu.org/gnu/gettext/gettext-$(version).tar.xz")
    add_versions("1.0", "71132a3fb71e68245b8f2ac4e9e97137d3e5c02f415636eb508ae607bc01add7")

    -- Không có giá trị mặc định để hash của bản build thường không đổi.
    add_configs("neutral_paths", {description = "Compile build-machine independent default directories into the library.", type = "boolean"})

    if is_plat("windows") then
        add_syslinks("advapi32")
    end

    on_fetch(function (package, opt)
        if opt.system then
            return package:find_package("system::intl", {includes = "libintl.h"})
        end
    end)

    on_install("windows", "macosx", function (package)
        os.cp(path.join(os.scriptdir(), "port", package:version_str(), "xmake.lua"), "xmake.lua")
        for _, conffile in ipairs({"gettext-runtime/config.h.in", "gettext-runtime/intl/config.h.in"}) do
            io.replace(conffile, "$", "", {plain = true})
            io.replace(conffile, "# ?undef (.-)\n", "${define %1}\n")
        end
        local installprefix = package:installdir():gsub("\\", "/")
        if package:config("neutral_paths") then
            -- Port nối thêm "/locale" để ra LOCALEDIR.
            installprefix = package:is_plat("windows") and "C:/Program Files/gettext/share" or "/usr/share"
        end
        local opt = {
            vers = package:version_str(),
            relocatable = true,
            installprefix = installprefix
        }
        import("package.tools.xmake").install(package, opt)
    end)

    on_test(function (package)
        assert(package:has_cfuncs("ngettext", {includes = "libintl.h"}))
    end)
