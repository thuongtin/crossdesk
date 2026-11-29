-- Bản sao recipe openssl3 của xmake-repo (Apache-2.0, commit 788dd0c1c; giấy phép ở
-- ../XMAKE_REPO_LICENSE.md), rút gọn về OpenSSL 3.3.2 trên macOS và Windows. Chỉ được
-- include khi bật CROSSDESK_REMAP_BUILD_PATHS (xem xmake/build_paths.lua).
--
-- Khi config neutral_paths không được đặt, recipe build y hệt bản gốc: gói "openssl" của
-- python dùng set_base("openssl3") nên cũng đi qua recipe này.
--
-- Khi neutral_paths = true, thư viện không còn mang đường dẫn tuyệt đối của máy build:
-- - no-filenames bỏ tên tệp nguồn khỏi thông báo lỗi (OPENSSL_FILE thành "").
-- - OPENSSLDIR, ENGINESDIR và MODULESDIR biên dịch vào thư viện trỏ tới thư mục chỉ
--   root/admin mới tạo được, còn tệp vẫn được cài vào installdir của xmake.
-- - no-autoload-config giữ nguyên hành vi cũ là không tự nạp openssl.cnf, vì trước đây
--   OPENSSLDIR trỏ vào thư mục không tồn tại trên máy người dùng.
package("openssl3")
    set_homepage("https://www.openssl.org/")
    set_description("A robust, commercial-grade, and full-featured toolkit for TLS and SSL.")
    set_license("Apache-2.0")

    add_urls("https://github.com/openssl/openssl/archive/refs/tags/openssl-$(version).zip")
    add_versions("3.3.2", "4cda357946f9dd5541b565dba35348d614288e88aeb499045018970c789c9d61")

    -- https://github.com/microsoft/vcpkg/blob/11faa3f168ec2a2f77510b92a42fb5c8a7e28bd8/ports/openssl/command-line-length.patch
    add_patches("3.3.2", path.join(os.scriptdir(), "patches", "3.3.2", "command-line-length.patch"), "e969153046f22d6abbdedce19191361f20edf3814b3ee47fb79a306967e03d81")

    on_fetch("fetch")

    -- https://security.stackexchange.com/questions/173425/how-do-i-calculate-md2-hash-with-openssl
    add_configs("md2", {description = "Enable MD2 on OpenSSl3 or not", default = false, type = "boolean"})
    add_configs("multi-threading", {description = "Enable multi-threading support.", default = true, type = "boolean"})
    -- Không có giá trị mặc định để hash của bản build thường (python) không đổi.
    add_configs("neutral_paths", {description = "Compile build-machine independent default directories into the library.", type = "boolean"})

    -- @see https://github.com/xmake-io/xmake-repo/pull/7797#issuecomment-3153471643
    if is_plat("windows") then
        add_configs("jom", {description = "Try using jom to compile in parallel.", default = true, type = "boolean"})
    end

    on_load(function (package)
        if not package:is_precompiled() then
            if package:is_plat("windows") then
                package:add("deps", "nasm")
                -- the perl executable found in GitForWindows will fail to build OpenSSL
                -- see https://github.com/openssl/openssl/blob/master/NOTES-PERL.md#perl-on-windows
                package:add("deps", "strawberry-perl", {system = false})
                if package:config("jom") then
                    -- check xmake tool jom
                    import("package.tools.jom", {try = true})
                    if jom then
                        package:add("deps", "jom", {private = true})
                    end
                end
            end
        end

        -- @note we must use package:is_plat() instead of is_plat in description for supporting add_deps("openssl", {host = true}) in python
        if package:is_plat("windows") then
            package:add("links", "libssl", "libcrypto")
            package:add("syslinks", "ws2_32", "user32", "crypt32", "advapi32")
        else
            package:add("links", "ssl", "crypto")
        end
    end)

    on_install("windows", function (package)
        import("package.tools.jom", {try = true})
        import("package.tools.nmake")
        local neutral = package:config("neutral_paths")
        local installdir = package:installdir()
        local configs = {"Configure", "no-tests"}
        local target
        if package:is_arch("x86", "i386") then
            target = "VC-WIN32"
        elseif package:is_arch("arm64") then
            target = "VC-WIN64-ARM"
        elseif package:is_arch("arm.*") then
            target = "VC-WIN32-ARM"
        else
            target = "VC-WIN64A"
        end
        table.insert(configs, target)
        table.insert(configs, package:config("shared") and "shared" or "no-shared")
        if neutral then
            -- Mặc định của chính OpenSSL cho bản build Windows, chỉ admin ghi được.
            table.insert(configs, "--prefix=C:\\Program Files\\OpenSSL")
            table.insert(configs, "--openssldir=C:\\Program Files\\Common Files\\SSL")
            table.insert(configs, "no-filenames")
            table.insert(configs, "no-autoload-config")
        else
            table.insert(configs, "--prefix=" .. installdir)
            table.insert(configs, "--openssldir=" .. installdir)
        end

        if package:config("md2") then
            table.insert(configs, "enable-md2")
        end
        table.insert(configs, package:config("multi-threading") and "threads" or "no-threads")

        if package:config("jom") and jom then
            table.insert(configs, "no-makedepend")
        end

        if package:is_debug() then
            table.insert(configs, "/FS")
        else
            io.replace("Configurations/10-main.conf", "/debug", "", {plain = true})
            io.replace("Configurations/10-main.conf", "/Zi", "", {plain = true})
            io.replace("Configurations/50-masm.conf", "/Zi", "", {plain = true})
            if package:version():ge("3.1") then
                io.replace("Configurations/50-win-clang-cl.conf", "/Zi", "", {plain = true})
            end
            io.replace("util/copy.pl", "if (-d $dest)", "if (! -e $_) { next; }\n\tif (-d $dest)", {plain = true})
        end

        os.vrunv("perl", configs)

        -- Các thư mục mặc định đã được Configure ghi vào cờ biên dịch. Ghi đè biến make
        -- cài đặt để tệp vẫn nằm trong installdir thay vì Program Files.
        local makeconfigs = {}
        if neutral then
            makeconfigs = {"INSTALLTOP=" .. installdir,
                           "ENGINESDIR=" .. path.join(installdir, "lib", "engines-3"),
                           "MODULESDIR=" .. path.join(installdir, "lib", "ossl-modules")}
        end
        if package:config("jom") and jom then
            jom.build(package, makeconfigs)
            jom.make(package, table.join(makeconfigs, "install_sw"))
        else
            nmake.build(package, makeconfigs)
            nmake.make(package, table.join(makeconfigs, "install_sw"))
        end
    end)

    on_install("macosx", function (package)
        local neutral = package:config("neutral_paths")
        local installdir = package:installdir():gsub("\\", "/")
        local target = "darwin64-" .. (package:is_arch("arm64") and "arm64-cc" or "x86_64-cc")
        local configs = {target,
                         package:config("shared") and "shared" or "no-shared",
                         "no-tests",
                         "--libdir=lib",
                         -- /usr/lib được SIP bảo vệ và không có thư mục ssl trên macOS.
                         "--openssldir=" .. (neutral and "/usr/lib/ssl" or installdir),
                         "--prefix=" .. installdir}
        if neutral then
            table.insert(configs, "no-filenames")
            table.insert(configs, "no-autoload-config")
        end

        if package:config("md2") then
            table.insert(configs, "enable-md2")
        end
        table.insert(configs, package:config("multi-threading") and "threads" or "no-threads")

        local buildenvs = import("package.tools.autoconf").buildenvs(package)
        os.vrunv("./Configure", configs, {envs = buildenvs})

        local makeconfigs = {CFLAGS = buildenvs.CFLAGS, ASFLAGS = buildenvs.ASFLAGS}
        if neutral then
            -- Chỉ đổi giá trị biên dịch vào thư viện; install_sw bên dưới vẫn dùng
            -- $(libdir) trong installdir.
            makeconfigs.ENGINESDIR = "/usr/lib/engines-3"
            makeconfigs.MODULESDIR = "/usr/lib/ossl-modules"
        end
        import("package.tools.make").build(package, makeconfigs)
        import("package.tools.make").make(package, {"install_sw"})
        if package:config("shared") then
            os.tryrm(path.join(package:installdir("lib"), "*.a"))
        end
    end)

    on_test(function (package)
        assert(package:has_cfuncs("SSL_new", {includes = "openssl/ssl.h"}))
    end)
