includes("cpp-httplib", "openssl", "rust", "slint", "libsdl3", "miniaudio")

-- Fork-owned: recipes that compile build-machine independent default directories
-- into release binaries. MiniRTC is included first, so the glib and upnp-libxml2
-- definitions here extend its recipes. See apps/desktop/xmake/build_paths.lua.
if has_config("CROSSDESK_REMAP_BUILD_PATHS") then
    includes("openssl3", "libintl", "minirtc_paths")
    add_requireconfs("**openssl3", "**libintl", "**glib", "**upnp-libxml2",
        {configs = {neutral_paths = true}})
end
