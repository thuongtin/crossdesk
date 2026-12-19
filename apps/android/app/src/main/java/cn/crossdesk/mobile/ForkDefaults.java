package cn.crossdesk.mobile;

import java.nio.charset.StandardCharsets;
import java.util.Map;
import org.json.JSONException;
import org.json.JSONObject;

/**
 * Các địa chỉ mặc định của bản CrossDesk fork, gom vào một chỗ để đồng bộ upstream không làm lẫn.
 * Máy chủ signaling phải khớp kDefaultSignalServerHost trong config_center.cpp của bản desktop; cổng
 * signal-namespace (scripts/verify/regression_gates.py) và check_conformance.py kiểm các hằng này.
 */
final class ForkDefaults {
    static final String SIGNAL_HOST = "crossdesk.ecom.io.vn";
    static final int SIGNAL_PORT = 9099;
    /** Feed cập nhật của fork, cùng tệp mà bản desktop đọc. */
    static final String UPDATE_FEED =
            "https://raw.githubusercontent.com/thuongtin/crossdesk/desktop-updates/crossdesk-desktop-update.json";
    /** Trang release của fork: APK của upstream ký bằng khoá khác nên không cài đè được. */
    static final String RELEASE_PAGE = "https://github.com/thuongtin/crossdesk/releases";
    static final String DOWNLOAD_BASE = RELEASE_PAGE + "/download/v";
    /** host_info.platform của máy được điều khiển và khoá của nó trong downloads của feed. */
    private static final Map<String, String> DESKTOP_DOWNLOADS =
            Map.of("macos", "macos-arm64", "windows", "windows-x64", "linux", "linux-amd64");

    private ForkDefaults() {}

    static boolean isDefaultServer(String host, int port) {
        return SIGNAL_HOST.equals(host) && port == SIGNAL_PORT;
    }

    /**
     * Mục của nền tảng máy từ xa trong feed, hoặc null khi fork không có gói cho nền tảng đó. Không dùng
     * phiên bản cấp cao nhất: nó có thể thuộc một bản phát hành chỉ có gói của nền tảng khác, ví dụ chỉ APK.
     */
    static byte[] desktopRelease(byte[] feed, String platform) {
        try {
            return new JSONObject(new String(feed, StandardCharsets.UTF_8)).getJSONObject("downloads")
                    .getJSONObject(DESKTOP_DOWNLOADS.getOrDefault(platform, "")).toString()
                    .getBytes(StandardCharsets.UTF_8);
        } catch (JSONException error) {
            return null;
        }
    }
}
