includes("cpp-httplib", "openssl", "rust", "slint", "libsdl3")

-- Fork-owned: glib on macOS must not call pipe2, which older macOS releases lack.
-- MiniRTC is included first, so this extends its glib recipe. See glib_macos/xmake.lua.
includes("glib_macos")

-- Fork-owned: recipes that compile build-machine independent default directories
-- into release binaries. MiniRTC is included first, so the glib and upnp-libxml2
-- definitions here extend its recipes. See apps/desktop/xmake/build_paths.lua.
if has_config("CROSSDESK_REMAP_BUILD_PATHS") then
    includes("openssl3", "libintl", "minirtc_paths")
    add_requireconfs("**openssl3", "**libintl", "**glib", "**upnp-libxml2",
        {configs = {neutral_paths = true}})
end
