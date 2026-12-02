package("slint")
    set_homepage("https://slint.dev")
    set_description("Declarative GUI toolkit for C++")
    set_license("GPL-3.0-only OR LicenseRef-Slint-Royalty-free-2.0 OR LicenseRef-Slint-Software-3.0")

    add_urls("https://github.com/slint-ui/slint/archive/refs/tags/v$(version).tar.gz",
             "https://github.com/slint-ui/slint.git")
    add_versions("1.17.1", "68222567f8c70ff677cd4a98cd94fb4765ac0f797eb8f8608a646911c908dc2a")

    if is_plat("windows", "linux") then
        add_configs("video_redraw", {description = "Queue externally paced stream frames directly", default = true, type = "boolean", readonly = true})
        add_patches("1.17.1", path.join(os.scriptdir(), "patches/1.17.1-video-redraw.patch"),
            "75be3d027473a005abb6a4a536e8630d768043c09657bce26927ff5955efb1f6")
    end

    if is_plat("linux") then
        -- Slint 1.17.1 only exposes a context-wide xdg app id. Keep a window
        -- override through deferred native creation and hide/show on both
        -- X11 and Wayland. Include the extension in the package cache key.
        add_configs("per_window_xdg_app_id", {description = "Support per-window XDG application IDs", default = true, type = "boolean", readonly = true})
        add_patches("1.17.1", path.join(os.scriptdir(), "patches/1.17.1-per-window-xdg-app-id.patch"),
            "86aedd42960c6e1b0f9d2a37ee5681bff177f166ee7aa77fee4b18c72fbff3d3")
        -- The private fontconfig below reads fonts.conf from its build prefix,
        -- which user machines lack, so sans-serif fell back to a serif font.
        -- The runtime dlopens the system libfontconfig.so.1 instead; the
        -- private copy still serves slint-compiler at build time.
        add_configs("system_fontconfig", {description = "Load the system fontconfig at runtime", default = true, type = "boolean", readonly = true})
        add_patches("1.17.1", path.join(os.scriptdir(), "patches/1.17.1-fontconfig-dlopen.patch"),
            "c4b8302c1ade6e6ded002e3c0bdc2a10fadf87c22d47331821f883211f77b480")
    elseif is_plat("macosx") then
        -- AccessKit/accesskit#835 preserves AppKit's KVO subclass when an
        -- observed Slint window closes. Keep the fixed runtime in its own cache.
        add_configs("accesskit_macos_kvo", {description = "Preserve AppKit observers on window teardown", default = true, type = "boolean", readonly = true})
        add_patches("1.17.1", path.join(os.scriptdir(), "patches/1.17.1-macos-accesskit-kvo.patch"),
            "ed51c3125bad6a69fe5dcf212c5c8a0c360ab97c6e1095afe7e10bd5ec3b1b96")
        -- While the screen is locked a window that was visible gets no Metal
        -- drawable. Skip frames of an occluded window and retry a missing
        -- drawable instead of pausing the display link, which left the window
        -- stale after unlock. Keep the fixed runtime in its own cache.
        add_configs("macos_metal_occluded", {description = "Retry Metal frames of occluded windows", default = true, type = "boolean", readonly = true})
        add_patches("1.17.1", path.join(os.scriptdir(), "patches/1.17.1-macos-metal-occluded-drawable.patch"),
            "91a0249d60fb00ab6c51ae5db174f305cb7ae2d8fb8fccdc755cafb239b72b46")
    end

    add_configs("shared", {description = "Build the Slint runtime as a shared library", default = true, type = "boolean", readonly = true})
    -- Set by apps/desktop/xmake/build_paths.lua for releases. No default, so the
    -- package hash of ordinary builds stays unchanged.
    add_configs("remap_build_paths", {description = "Map the build machine's home directory to ~ in the Rust runtime", type = "boolean"})
    if is_plat("windows") then
        add_configs("extra_font_fallback", {description = "Support language-specific UI font fallback", default = true, type = "boolean", readonly = true})
        add_patches("1.17.1", path.join(os.scriptdir(), "patches/1.17.1-windows-font-fallback.patch"),
            "73f8a640434652fd4792d7e2da8393417edb9a73ab7b2a88b854f4f6b1412950")
        -- Include CRT linkage in the package hash so cached /MD builds are not reused.
        add_configs("static_crt", {description = "Statically link the Windows C runtime", default = true, type = "boolean", readonly = true})
    end

    add_deps("cmake~slint >=3.21 <4.0", {host = true, private = true, system = false})
    add_deps("rust 1.92.0", {host = true, private = true, system = false})

    on_load(function(package)
        if package:is_plat("linux") then
            package:add("deps", "fontconfig", {private = true, system = false})
        end
        package:add("includedirs", "include/slint")
        if package:is_plat("windows") then
            package:add("links", "slint_cpp.dll")
        else
            package:add("links", "slint_cpp")
        end
    end)

    on_install("windows", "linux", "macosx", function(package)
        for _, dep in ipairs(package:orderdeps()) do
            if dep:name() == "cmake" and dep:label() == "slint" then
                os.addenv("PATH", dep:installdir("bin"))
                import("core.cache.detectcache"):set2("find_program", "cmake", nil)
                break
            end
        end
        local use_macos_metal = package:is_plat("macosx")
        local configs = {
            "-DSLINT_BUILD_TESTING=OFF",
            "-DSLINT_BUILD_EXAMPLES=OFF",
            "-DSLINT_FEATURE_INTERPRETER=OFF",
            "-DSLINT_FEATURE_LIVE_PREVIEW=OFF",
            "-DSLINT_FEATURE_TESTING=OFF",
            "-DSLINT_FEATURE_SYSTEM_TESTING=OFF",
            "-DSLINT_FEATURE_MCP=OFF",
            "-DSLINT_FEATURE_BACKEND_QT=OFF",
            "-DSLINT_FEATURE_RENDERER_SKIA=" .. (use_macos_metal and "ON" or "OFF"),
            "-DSLINT_FEATURE_RENDERER_SKIA_OPENGL=OFF",
            "-DSLINT_FEATURE_RENDERER_SKIA_VULKAN=OFF",
            "-DSLINT_FEATURE_RENDERER_FEMTOVG=" .. (use_macos_metal and "OFF" or "ON"),
            "-DSLINT_FEATURE_RENDERER_FEMTOVG_WGPU=OFF",
            "-DSLINT_FEATURE_RENDERER_SOFTWARE=ON",
            "-DSLINT_STYLE=fluent",
            "-DBUILD_SHARED_LIBS=ON"
        }
        local cmake = import("package.tools.cmake")
        local envs
        local rustflags_extra = {}
        if package:is_plat("windows") then
            local rc = assert(package:build_getenv("mrc"),
                "failed to find the Windows resource compiler")
            rc = rc:gsub("\\", "/")
            table.insert(configs, "-DCMAKE_RC_COMPILER=" .. rc)
            table.insert(configs, "-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded")

            -- Slint is a Rust cdylib: CMake's /MT setting alone does not affect it.
            envs = cmake.buildenvs(package)
            table.insert(rustflags_extra, "-Ctarget-feature=+crt-static")
        elseif package:is_plat("macosx") then
            -- Rust 1.92's implicit debuginfo stripping can misalign Mach-O
            -- LINKEDIT string pools, which macOS 27 rejects (rust-lang/rust#157750).
            -- Set both profiles explicitly, including their build dependencies.
            envs = cmake.buildenvs(package)
            envs.CARGO_PROFILE_RELEASE_STRIP = "none"
            envs.CARGO_PROFILE_DEV_STRIP = "none"
        end
        if package:config("remap_build_paths") then
            -- The cargo registry and the xmake source cache both live in the home
            -- directory. rustc compares path components, so either slash style matches.
            local home = os.getenv(is_host("windows") and "USERPROFILE" or "HOME")
            assert(home and home ~= "", "remap_build_paths needs the home directory")
            table.insert(rustflags_extra, "--remap-path-prefix=" .. home .. "=~")
            if package:is_plat("macosx") then
                -- The symbol table keeps debug-map (OSO) paths to the Rust standard
                -- library rlibs in the xmake package directory. Cargo cannot strip
                -- them (see STRIP above), and bundle_app.sh strips only the copy it
                -- ships, so ld64 makes them relative in the package copy too.
                table.insert(rustflags_extra, "-Clink-arg=-Wl,-oso_prefix," .. home:gsub("/+$", "") .. "/")
            end
        end
        if #rustflags_extra > 0 then
            -- Encoded flags take precedence over RUSTFLAGS set by Corrosion.
            envs = envs or cmake.buildenvs(package)
            local rustflags = os.getenv("CARGO_ENCODED_RUSTFLAGS")
            if rustflags == nil then
                rustflags = table.concat((os.getenv("RUSTFLAGS") or ""):split("%s+"), "\31")
            end
            envs.CARGO_ENCODED_RUSTFLAGS = (rustflags ~= "" and rustflags .. "\31" or "") ..
                table.concat(rustflags_extra, "\31")
        end
        cmake.install(package, configs, {envs = envs})
    end)

    on_test(function(package)
        assert(package:has_cxxincludes("slint.h", {configs = {languages = "c++20"}}), "Slint C++ compile/link check failed")
        assert(os.isfile(path.join(package:installdir(), "bin", is_host("windows") and "slint-compiler.exe" or "slint-compiler")), "slint-compiler was not installed")
    end)
package_end()
