"""Kiểm thử phần Android của quy trình phát hành: versionCode, gate của APK, mục feed và script cài lên tablet.

Không test nào cần Android SDK hay thiết bị: APK là tệp zip giả, còn adb, aapt2 và apksigner là script giả.

Chạy: python3 -B -m unittest discover -s scripts/release -p test_android_release.py
"""

import hashlib
import importlib.util
import json
import os
from pathlib import Path
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import unittest
import zipfile

RELEASE_DIR = Path(__file__).resolve().parent


def load(name):
    spec = importlib.util.spec_from_file_location(name, RELEASE_DIR / f"{name}.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


versions = load("android_version")
gate = load("check_conformance")
feed = load("make_release_feed")

LIB_SH = (RELEASE_DIR / "lib.sh").read_text(encoding="utf-8")
FORK_CERT = re.search(r'^FORK_ANDROID_CERT_SHA256="([0-9a-f]{64})"$', LIB_SH, re.MULTILINE).group(1)
UPSTREAM_CERT = "adf2be2e4310735e7fed9084b7b0fbdb784bfb9aae4c98bf8f2c2c850f00cf57"
VERSION = "v1.7.13-2-20261219"
VERSION_NAME = "1.7.13-2"
VERSION_CODE = 107013002
BADGING = (f"package: name='cn.crossdesk.mobile' versionCode='{VERSION_CODE}' versionName='{VERSION_NAME}' "
           "platformBuildVersionName='16' compileSdkVersion='36'\nnative-code: 'arm64-v8a'\n")


class AndroidVersionTest(unittest.TestCase):
    def test_current_release(self):
        self.assertEqual(versions.android_version(VERSION), (VERSION_NAME, VERSION_CODE))

    def test_build_zero_has_no_suffix(self):
        # ComposeAppVersionLabel bỏ hậu tố khi BUILD là 0, và trình cập nhật so đúng chuỗi đó.
        self.assertEqual(versions.android_version("v1.8.0-0-20270101"), ("1.8.0", 108000000))

    def test_codes_grow_with_the_version_and_stay_above_upstream(self):
        tags = ["v0.0.1-0-20260101", "v1.7.9-1-20261201", "v1.7.13-2-20261219", "v1.7.13-10-20261219",
                "v1.7.14-0-20261220", "v1.8.0-1-20270101", "v2.0.0-0-20270101", "v20.99.999-999-20990101"]
        codes = [versions.android_version(tag)[1] for tag in tags]
        self.assertEqual(codes, sorted(set(codes)))
        self.assertGreater(codes[0], 14)
        self.assertLessEqual(codes[-1], 2100000000)

    def test_date_does_not_change_the_code(self):
        self.assertEqual(versions.android_version("v1.7.13-2-20261220"), versions.android_version(VERSION))

    def test_rejects_unusable_tags(self):
        for tag in ("1.7.13-2-20261219", "v1.7.13-20261219", "v1.7-2-20261219", "v1.7.13-2", f"{VERSION}\n",
                    "v21.0.0-0-20261219", "v1.100.0-0-20261219", "v1.0.1000-0-20261219",
                    "v1.0.0-1000-20261219", "v0.0.0-0-20261219"):
            with self.subTest(tag=tag), self.assertRaises(ValueError):
                versions.android_version(tag)


class AndroidGateTest(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.addCleanup(self.directory.cleanup)
        self.apk = Path(self.directory.name) / f"crossdesk-android-arm64-{VERSION}.apk"
        self.dex = f"{gate.FORK_SIGNALING_HOST}\0https://x{gate.FEED_PATH}\0https://y{gate.RELEASE_PATH}\0"
        # Thư viện thật chứa cả hai host vì mobile_unlock_routes.h nhận cả hai.
        self.library = f"{gate.FORK_SIGNALING_HOST}\0{gate.UPSTREAM_SIGNALING_HOST}\0"

    def content_problems(self, **files):
        entries = {"classes.dex": self.dex, gate.ANDROID_LIBRARY: self.library,
                   "assets/about/README.md": "api.crossdesk.cn"}
        entries.update({name.replace("__", "."): data for name, data in files.items()})
        with zipfile.ZipFile(self.apk, "w") as archive:
            for name, data in entries.items():
                if data is not None:
                    archive.writestr(name, data)
        return gate.android_content_problems("apk", self.apk)

    def test_fork_apk_passes(self):
        self.assertEqual(self.content_problems(), [])

    def test_upstream_signaling_default_in_any_dex_fails(self):
        problems = self.content_problems(classes2__dex="api.crossdesk.cn")
        self.assertEqual(len(problems), 1)
        self.assertIn("upstream address api.crossdesk.cn is present", problems[0])

    def test_missing_fork_server_or_feed_fails(self):
        problems = self.content_problems(classes__dex="nothing here")
        self.assertEqual(len(problems), 3)
        self.assertIn("default signaling host crossdesk.ecom.io.vn is missing", problems[0])

    def test_upstream_update_origins_fail_in_dex_and_library(self):
        for origin in gate.UPSTREAM_UPDATE_ORIGINS:
            with self.subTest(origin=origin):
                self.assertEqual(len(self.content_problems(classes__dex=self.dex + origin)), 1)
                self.library, library = self.library + origin, self.library
                self.assertEqual(len(self.content_problems()), 1)
                self.library = library

    def test_missing_library_or_dex_fails(self):
        self.assertTrue(any("no dex code" in item for item in self.content_problems(classes__dex=None)))
        self.library = None
        self.assertTrue(any("is missing" in item for item in self.content_problems()))

    def test_signer_must_be_only_the_fork_key(self):
        line = "Signer #{} certificate SHA-256 digest: {}\n"
        fork = line.format(1, FORK_CERT)
        self.assertEqual(gate.android_signer_problems("apk", fork, FORK_CERT), [])
        for output in ("", line.format(1, UPSTREAM_CERT), fork + line.format(2, UPSTREAM_CERT)):
            with self.subTest(output=output):
                self.assertEqual(len(gate.android_signer_problems("apk", output, FORK_CERT)), 1)

    def test_badging(self):
        self.assertEqual(gate.android_badging_problems("apk", BADGING, VERSION), [])
        for old, new in ((str(VERSION_CODE), "14"), (VERSION_NAME, "1.7.13"), ("cn.crossdesk.mobile", "cn.other"),
                         ("'arm64-v8a'", "'arm64-v8a' 'x86_64'"), ("native-code", "application-debuggable\nnative-code")):
            with self.subTest(new=new):
                self.assertEqual(len(gate.android_badging_problems("apk", BADGING.replace(old, new), VERSION)), 1)

    def test_leak_scan_reads_unpacked_entries(self):
        self.content_problems()
        labels = {label for label, _ in gate.artifact_files(
            "android", self.apk.parent, VERSION, Path(self.directory.name))}
        self.assertEqual(labels, {f"{self.apk.name}/{name}" for name in
                                  ("classes.dex", gate.ANDROID_LIBRARY, "assets/about/README.md")})

    def test_unsigned_apk_is_checked_strictly(self):
        for dex, code in ((self.dex, 0), (self.dex + gate.UPSTREAM_SIGNALING_HOST, 1), ("nothing here", 1)):
            with self.subTest(dex=dex):
                self.content_problems(classes__dex=dex)
                result = subprocess.run(
                    [sys.executable, "-I", "-B", str(RELEASE_DIR / "check_conformance.py"), "--unsigned-apk",
                     str(self.apk)], stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True)
                self.assertEqual(result.returncode, code, result.stderr)
                self.assertEqual("ERROR: " in result.stderr, code == 1)

    def test_gate_needs_the_certificate(self):
        result = subprocess.run(
            [sys.executable, "-B", str(RELEASE_DIR / "check_conformance.py"), "--dist", self.directory.name,
             "--version", VERSION, "--platforms", "android", "--public-key", "0" * 64],
            stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True)
        self.assertEqual(result.returncode, 2)
        self.assertIn("--android-cert", result.stderr)


def has_openssl3():
    """make_release_feed.py cần `openssl pkeyutl -rawin`; LibreSSL của macOS không có."""
    if shutil.which("openssl") is None:
        return False
    output = subprocess.run(["openssl", "version"], stdout=subprocess.PIPE, universal_newlines=True).stdout
    return re.match(r"OpenSSL [3-9]", output) is not None


class AndroidFeedKeyTest(unittest.TestCase):
    def test_app_reads_keys_that_the_feed_has(self):
        source = (RELEASE_DIR.parents[1] / "apps/android/app/src/main/java/cn/crossdesk/mobile/ForkDefaults.java")
        pairs = re.search(r"DESKTOP_DOWNLOADS =\s*Map\.of\(([^)]*)\)", source.read_text(encoding="utf-8")).group(1)
        names = re.findall(r'"([^"]+)"', pairs)
        wanted = {platform: assets[0][0] for platform, assets in feed.PLATFORM_ASSETS.items() if platform != "android"}
        self.assertEqual(dict(zip(names[::2], names[1::2])), wanted)


@unittest.skipUnless(os.name != "nt" and has_openssl3(), "needs OpenSSL 3 and POSIX file modes")
class AndroidFeedTest(unittest.TestCase):
    def test_entry_has_what_the_app_reads(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            key = root / "key.pem"
            subprocess.run(["openssl", "genpkey", "-algorithm", "ed25519", "-out", str(key)], check=True)
            key.chmod(0o600)
            public = subprocess.run(["openssl", "pkey", "-in", str(key), "-pubout", "-outform", "DER"],
                                    check=True, stdout=subprocess.PIPE).stdout[-32:].hex()
            name = f"crossdesk-android-arm64-{VERSION}.apk"
            (root / name).write_bytes(b"apk")
            (root / "notes.md").write_text("notes\n", encoding="utf-8")
            (root / "current.json").write_text(json.dumps(
                {"version": "1.7.13-1-20261218", "downloads": {"windows-x64": {"version": "kept"}}}),
                encoding="utf-8")
            subprocess.run(
                [sys.executable, "-B", str(RELEASE_DIR / "make_release_feed.py"), "--dist", directory,
                 "--tag", VERSION, "--platforms", "android", "--notes", str(root / "notes.md"),
                 "--current", str(root / "current.json"), "--public-key", public, "--private-key", str(key),
                 "--output", str(root / "feed.json")], check=True, stdout=subprocess.DEVNULL)
            downloads = json.loads((root / "feed.json").read_text(encoding="utf-8"))["downloads"]
        self.assertEqual(downloads["windows-x64"], {"version": "kept"})
        entry = downloads["android-arm64"]
        self.assertEqual((entry["version"], entry["filename"], entry["size"], entry["sha256"]),
                         (VERSION[1:], name, 3, hashlib.sha256(b"apk").hexdigest()))
        self.assertEqual(entry["url"], f"https://github.com/thuongtin/crossdesk/releases/download/{VERSION}/{name}")
        payload = json.loads(entry["update"]["payload"])
        self.assertEqual((payload["platform"], payload["sha256"]), ("android-arm64", entry["sha256"]))


# APK giả là một dòng JSON {"signer", "badging"}; aapt2 và apksigner giả đọc lại dòng đó.
FAKE_AAPT2 = r"""#!/usr/bin/env python3
import json, sys
print(json.load(open(sys.argv[3]))["badging"], end="")
"""
FAKE_APKSIGNER = r"""#!/usr/bin/env python3
import json, sys
print("Signer #1 certificate SHA-256 digest: " + json.load(open(sys.argv[3]))["signer"])
"""
# adb giả: ghi mọi lệnh vào calls.txt và giữ trạng thái thiết bị trong state.json.
FAKE_ADB = r"""#!/usr/bin/env python3
import json, os, shutil, sys
root = os.environ["FAKE_ADB_ROOT"]
state = json.load(open(root + "/state.json"))
arguments = sys.argv[1:]
with open(root + "/calls.txt", "a") as calls:
    calls.write(json.dumps(arguments) + "\n")
if arguments == ["devices"]:
    print("List of devices attached")
    for serial in state["serials"]:
        print(serial + "\tdevice")
    sys.exit(0)
if arguments[0] == "connect":
    sys.exit(0)
serial, command = arguments[1], arguments[2:]
if serial not in state["serials"]:
    print("error: device '%s' not found" % serial, file=sys.stderr)
    sys.exit(1)
installed = root + "/device.apk"
if command == ["get-state"]:
    print("device")
elif command[:2] == ["shell", "getprop"]:
    print(state["model"] + "\r")
elif command[:4] == ["shell", "pm", "list", "packages"]:
    if os.path.exists(installed):
        print("package:" + command[4])
elif command[:3] == ["shell", "pm", "path"]:
    print("package:/data/app/x/base.apk")
elif command[0] == "pull":
    shutil.copy(installed, command[2])
elif command[:2] == ["install", "-r"]:
    if state["install_error"]:
        print("adb: failed to install on " + serial + ": " + state["install_error"], file=sys.stderr)
        sys.exit(1)
    shutil.copy(command[2], installed)
elif command[:2] == ["shell", "pidof"]:
    pids = state["pids"]
    pid = pids[0]
    state["pids"] = pids[1:] or pids
    json.dump(state, open(root + "/state.json", "w"))
    if not pid:
        sys.exit(1)
    print(pid)
elif command[0] == "logcat":
    print(state["crash"])
elif command[:2] in (["shell", "date"], ["shell", "am"]):
    print("12-19 18:42:52.000")
else:
    print("unexpected adb command", file=sys.stderr)
    sys.exit(9)
"""


@unittest.skipIf(os.name == "nt" or shutil.which("shasum") is None, "needs bash, shasum and POSIX execute bits")
class InstallScriptTest(unittest.TestCase):
    SERIAL = "192.0.2.10:40000"

    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.addCleanup(self.directory.cleanup)
        self.root = Path(self.directory.name)
        tools = self.root / "sdk" / "build-tools" / "36.0.0"
        for path, text in ((tools / "aapt2", FAKE_AAPT2), (tools / "apksigner", FAKE_APKSIGNER),
                           (tools / "zipalign", "#!/bin/sh\n"), (self.root / "jdk/bin/java", "#!/bin/sh\n"),
                           (self.root / "bin/adb", FAKE_ADB), (self.root / "bin/sleep", "#!/bin/sh\n")):
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(text, encoding="utf-8")
            path.chmod(0o755)
        self.state = {"serials": [self.SERIAL], "model": "25079RPDCG", "install_error": "", "pids": ["100"],
                      "crash": "--------- beginning of crash"}

    def write_apk(self, path, signer=FORK_CERT, code=VERSION_CODE, name=VERSION_NAME):
        badging = BADGING.replace(str(VERSION_CODE), str(code)).replace(VERSION_NAME, name)
        path.write_text(json.dumps({"signer": signer, "badging": badging}), encoding="utf-8")
        return path

    def install(self, device=SERIAL, installed=None, **apk):
        """Chạy script với APK mới và, nếu có, APK đang cài; trả về (kết quả, các lệnh adb đã gọi)."""
        if installed is not None:
            self.write_apk(self.root / "device.apk", **installed)
        (self.root / "state.json").write_text(json.dumps(self.state), encoding="utf-8")
        calls_path = self.root / "calls.txt"
        calls_path.write_text("", encoding="utf-8")
        environment = dict(os.environ, PATH=f"{self.root / 'bin'}:{os.environ['PATH']}", FAKE_ADB_ROOT=str(self.root),
                           ANDROID_HOME=str(self.root / "sdk"), JAVA_HOME=str(self.root / "jdk"),
                           CROSSDESK_RELEASE_CONFIG=str(self.root / "none.env"), CROSSDESK_ANDROID_DEVICE=device)
        result = subprocess.run(
            ["bash", str(RELEASE_DIR / "install_android.sh"), str(self.write_apk(self.root / "new.apk", **apk))],
            env=environment, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
            universal_newlines=True)
        lines = calls_path.read_text(encoding="utf-8").splitlines()
        calls = [json.loads(line) for line in lines]
        for call in calls:
            # "install -d" cho phép hạ phiên bản; "logcat -d" chỉ là đọc rồi thoát.
            self.assertFalse({"uninstall", "clear"} & set(call) or ("install" in call and "-d" in call),
                             f"destructive adb command: {call}")
        self.assertNotIn(self.SERIAL, result.stdout)
        return result, calls

    def installs(self, calls):
        return [call for call in calls if "install" in call]

    def assert_refused(self, message, **arguments):
        result, calls = self.install(**arguments)
        self.assertEqual(result.returncode, 1, result.stdout)
        self.assertIn(message, result.stdout)
        self.assertEqual(self.installs(calls), [])

    def test_updates_an_app_signed_by_the_fork(self):
        result, calls = self.install(installed={"code": 8, "name": "1.7.9-1"})
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertEqual([call[2:4] for call in self.installs(calls)], [["install", "-r"]])
        self.assertIn("the app is running", result.stdout)

    def test_first_install(self):
        result, calls = self.install()
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertEqual(len(self.installs(calls)), 1)

    def test_signer_mismatch_stops_without_touching_the_app(self):
        self.assert_refused("Signer mismatch", installed={"signer": UPSTREAM_CERT, "code": 8, "name": "1.7.9-1"})

    def test_refuses_an_apk_not_signed_by_the_fork(self):
        self.assert_refused("not signed by the fork release key", signer=UPSTREAM_CERT)

    def test_refuses_a_downgrade(self):
        self.assert_refused("already has the newer", installed={"code": VERSION_CODE + 1, "name": "1.7.13-3"})

    def test_refuses_another_model(self):
        self.state["model"] = "Pixel"
        self.assert_refused("not 25079RPDCG")

    def test_finds_the_single_matching_device_without_configuration(self):
        result, _ = self.install(device="")
        self.assertEqual(result.returncode, 0, result.stdout)
        self.state["serials"] = []
        self.assert_refused("Found 0 connected", device="")

    def test_finds_the_new_wireless_port_on_the_same_host(self):
        # Cổng trên 50000 cũng thuộc khoảng cổng tạm của Android (32768-60999).
        for port in range(60999, 50000, -1):
            listener = socket.socket()
            self.addCleanup(listener.close)
            try:
                listener.bind(("127.0.0.1", port))
                break
            except OSError:
                continue
        listener.listen(16)
        self.state["serials"] = [f"127.0.0.1:{port}"]
        result, calls = self.install(device="127.0.0.1:1")
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertEqual(self.installs(calls)[0][1], f"127.0.0.1:{port}")
        self.assertNotIn("127.0.0.1", result.stdout)

    def test_unknown_usb_serial_is_not_scanned(self):
        self.assert_refused("not connected over USB", device="ABCDEF")

    def test_install_error_hides_the_address(self):
        self.state["install_error"] = "INSTALL_FAILED_USER_RESTRICTED"
        result, _ = self.install()
        self.assertEqual(result.returncode, 1)
        self.assertIn("<device>: INSTALL_FAILED_USER_RESTRICTED", result.stdout)

    def test_unconfirmed_install_says_what_to_do_on_the_device(self):
        for error, expected in (("INSTALL_FAILED_USER_RESTRICTED: Install canceled by user", True),
                                ("INSTALL_FAILED_INSUFFICIENT_STORAGE", False)):
            with self.subTest(error=error):
                self.state["install_error"] = error
                result, _ = self.install()
                self.assertEqual(result.returncode, 1)
                self.assertEqual("Unlock the device" in result.stdout, expected, result.stdout)
                self.assertEqual("adb install failed" in result.stdout, not expected, result.stdout)

    def test_detects_an_app_that_does_not_stay_alive(self):
        for pids, message in (([""], "did not start"), (["100", "100", ""], "stopped or restarted"),
                              (["100", "101"], "stopped or restarted")):
            with self.subTest(pids=pids):
                self.state["pids"] = pids
                result, _ = self.install()
                self.assertEqual(result.returncode, 1)
                self.assertIn(message, result.stdout)

    def test_detects_a_crash_record(self):
        self.state["crash"] = "Process: cn.crossdesk.mobile, PID: 99"
        result, _ = self.install()
        self.assertEqual(result.returncode, 1)
        self.assertIn("crashed after launch", result.stdout)


if __name__ == "__main__":
    unittest.main()
