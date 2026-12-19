package cn.crossdesk.mobile;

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

    private ForkDefaults() {}

    static boolean isDefaultServer(String host, int port) {
        return SIGNAL_HOST.equals(host) && port == SIGNAL_PORT;
    }
}
