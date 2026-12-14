#!/usr/bin/env python3
"""Smoke cập nhật macOS từ bản phát hành trước lên gói vừa build, không được hỏi mật khẩu quản trị.

Lớp lỗi: "cập nhật macOS hỏi mật khẩu admin" (2026-11-29, 2026-12-02). Các bước:
1. Biên dịch driver từ mã của chính commit release (apps/desktop/tests/macos_bundle_install_test.cpp
   cùng bundle_install.cpp). `nm -u` của driver không được có Authorization Services, SMJobBless hay
   kết nối XPC tới helper root: driver không có cách nào gọi tới đường cần quyền.
2. Trình cập nhật đóng gói trong gói mới (Contents/MacOS/crossdesk_updater) cũng không được import
   các hàm đó và không được còn chuỗi osascript.
3. Chép bản phát hành trước vào thư mục tạm, chạy driver --smoke: kiểm SHA-256, codesign --strict,
   Team ID (đọc từ chữ ký của bản trước, không in ra), đổi chỗ, chạy thử bản mới, diễn tập rollback.
4. Trong lúc đó `log stream --info` nghe authd và SecurityAgent. Hai marker do `logger` gửi ở đầu
   và cuối chứng minh luồng log thật sự sống; một chương trình dò nhỏ xin quyền admin mà không cho
   phép tương tác (không hiện hộp thoại nào) chứng minh authd thật sự hiện ra trong luồng đó. Sự kiện
   cấp quyền nào quy được về driver, thư mục tạm hay các công cụ nó gọi (pkgutil, ditto, codesign,
   installer, osascript) đều làm smoke trượt.
5. /Applications/CrossDesk.app không được đổi (phiên bản, inode, mtime của Info.plist).

Kết quả ghi vào báo cáo JSON (format 1) để build_macos.sh dừng bản publish khi trượt.

Chạy tay: python3 scripts/release/macos_update_smoke.py --package <gói mới.pkg> --version <v...>
          --source <cây mã của commit release> [--previous-app APP | --previous-pkg PKG |
          --previous-tag TAG] [--cache DIR] [--report FILE]
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import plistlib
import re
import secrets
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

REPOSITORY = "thuongtin/crossdesk"
DRIVER_TEST = "apps/desktop/tests/macos_bundle_install_test.cpp"
DRIVER_ENGINE = "apps/desktop/src/platform/macos/updater/bundle_install.cpp"
INSTALLED_APP = Path("/Applications/CrossDesk.app")

# Mỗi import là một đường tới hộp thoại mật khẩu quản trị.
PROMPT_IMPORTS = (
    "_AuthorizationCreate",
    "_AuthorizationCopyRights",
    "_AuthorizationExecuteWithPrivileges",
    "_SMJobBless",
)
# Driver chỉ chạy đường không cần quyền, nên cũng không được nói chuyện với helper root.
HELPER_IMPORTS = ("_xpc_connection_create_mach_service",)
PROMPT_STRINGS = (b"osascript", b"with administrator privileges")
# Công cụ mà đường cập nhật gọi; sự kiện cấp quyền của chúng trong lúc smoke là do smoke gây ra.
UPDATE_TOOLS = frozenset({"osascript", "pkgutil", "ditto", "codesign", "installer", "pkgbuild",
                          "security_authtrampoline"})
LOG_PREDICATE = ('subsystem == "com.apple.Authorization" OR process == "authd" OR process == "SecurityAgent"'
                 ' OR (process == "logger" AND eventMessage CONTAINS "{token}")')
# authd ghi tiến trình theo ba dạng: "client '<path>' [pid]", "created by '<path>' [pid]" và
# "Process <path> (PID n) evaluates ...".
PROCESS_PATTERNS = (
    re.compile(r"client '([^']+)' \[(\d+)\]"),
    re.compile(r"created by '([^']+)' \[(\d+)\]"),
    re.compile(r"Process (/[^()]*?) \(PID (\d+)\)"),
)
MARKER_WAIT = 15.0
# Đối chứng dương cho bộ nghe log: xin quyền admin KHÔNG kèm kAuthorizationFlagInteractionAllowed, nên
# macOS không bao giờ hiện hộp thoại (AuthorizationCopyRights trả errAuthorizationInteractionNotAllowed),
# nhưng authd vẫn ghi "Process <đường dẫn> (PID n) evaluates 1 rights". Chỉ khi thấy dòng đó mới chắc
# rằng một lần hỏi mật khẩu thật trong lúc smoke không thể lọt qua.
DETECTOR_SOURCE = r"""
#include <Security/Authorization.h>

int main(void) {
  AuthorizationRef reference = NULL;
  if (AuthorizationCreate(NULL, kAuthorizationEmptyEnvironment, kAuthorizationFlagDefaults, &reference) != 0)
    return 2;
  AuthorizationItem item = {"system.privilege.admin", 0, NULL, 0};
  AuthorizationRights rights = {1, &item};
  OSStatus result = AuthorizationCopyRights(reference, &rights, kAuthorizationEmptyEnvironment,
                                            kAuthorizationFlagExtendRights, NULL);
  AuthorizationFree(reference, kAuthorizationFlagDefaults);
  return result == errAuthorizationInteractionNotAllowed || result == errAuthorizationDenied ? 0 : 3;
}
"""


def parse_events(lines):
    """Sự kiện của `log stream --style ndjson`; dòng không phải JSON (dòng "Filtering ...") bị bỏ qua."""
    events = []
    for line in lines:
        line = line.strip()
        if not line.startswith("{"):
            continue
        try:
            event = json.loads(line)
        except ValueError:
            continue
        if isinstance(event, dict) and "eventMessage" in event:
            events.append(event)
    return events


def event_processes(message):
    """Các cặp (đường dẫn, pid) mà một thông điệp authd nhắc tới."""
    found = []
    for pattern in PROCESS_PATTERNS:
        found.extend((path, int(pid)) for path, pid in pattern.findall(message))
    return found


def is_marker(event, token):
    return event.get("processImagePath", "").endswith("/logger") and token in event.get("eventMessage", "")


def attributed_events(events, own_paths, own_pids, token=""):
    """Mô tả các sự kiện cấp quyền hay SecurityAgent quy được về lần smoke này."""
    prefixes = [str(path) for path in own_paths]
    found = []
    for event in events:
        if token and is_marker(event, token):
            continue
        message = event.get("eventMessage", "")
        process = event.get("processImagePath", "").rsplit("/", 1)[-1]
        reasons = []
        for path, pid in event_processes(message):
            if pid in own_pids:
                reasons.append(f"process {pid} started by the smoke")
            elif any(path == prefix or path.startswith(prefix.rstrip("/") + "/") for prefix in prefixes):
                reasons.append(f"{path} belongs to the smoke")
            elif path.rsplit("/", 1)[-1] in UPDATE_TOOLS:
                reasons.append(f"{path.rsplit('/', 1)[-1]} is a tool the update path runs")
        if process == "SecurityAgent" and any(prefix in message for prefix in prefixes):
            reasons.append("SecurityAgent mentions the smoke")
        if reasons:
            found.append(f"{process}: {message[:200]} ({'; '.join(sorted(set(reasons)))})")
    return found


def forbidden_imports(nm_output, forbidden):
    symbols = {line.strip().split()[-1] for line in nm_output.splitlines() if line.strip()}
    return sorted(name for name in forbidden if name in symbols)


def mac_asset(tag):
    return f"crossdesk-macos-arm64-{tag}.pkg"


def pick_previous(releases, version):
    """Tag phát hành mới nhất khác bản đang build và thật sự có gói macOS.

    `releases` là JSON của REST API (`gh api repos/<repo>/releases`). Bỏ bản nháp, bản pre-release và
    release không kèm gói Mac (ví dụ một bản chỉ phát hành cho Windows), vì smoke tải đúng gói đó.
    """
    current = {version, "v" + version.lstrip("v")}

    def usable(item):
        tag = item.get("tag_name")
        if not tag or tag in current or item.get("draft") or item.get("prerelease"):
            return False
        return any(asset.get("name") == mac_asset(tag) for asset in item.get("assets") or [])

    candidates = sorted(filter(usable, releases), key=lambda item: item.get("published_at") or "", reverse=True)
    return candidates[0]["tag_name"] if candidates else None


def snapshot(app):
    """Những gì không được đổi ở bản đang cài thật: có hay không, phiên bản, inode, mtime Info.plist."""
    info = app / "Contents" / "Info.plist"
    if not info.is_file():
        return {"exists": app.exists()}
    try:
        version = plistlib.loads(info.read_bytes()).get("CFBundleShortVersionString")
    except Exception:  # Info.plist hỏng vẫn phải so được trước và sau.
        version = None
    return {"exists": True, "version": version, "inode": app.stat().st_ino, "info_mtime": info.stat().st_mtime_ns}


def sha256_file(path):
    digest = hashlib.sha256()
    with open(path, "rb") as stream:
        for block in iter(lambda: stream.read(1 << 20), b""):
            digest.update(block)
    return digest.hexdigest()


def run(command, **kwargs):
    return subprocess.run(command, capture_output=True, text=True, errors="replace", **kwargs)


def expand_app(package, directory):
    expanded = directory / "expanded"
    result = run(["/usr/sbin/pkgutil", "--expand-full", str(package), str(expanded)], timeout=600)
    if result.returncode != 0:
        raise RuntimeError(f"cannot expand {package.name}: {result.stderr.strip()[:200]}")
    apps = sorted(expanded.glob("*/Payload/CrossDesk.app")) + sorted(expanded.glob("Payload/CrossDesk.app"))
    if len(apps) != 1:
        raise RuntimeError(f"{package.name} does not contain exactly one CrossDesk.app")
    return apps[0]


def previous_package(tag, cache):
    asset = mac_asset(tag)
    target = cache / tag / asset
    if not target.is_file():
        target.parent.mkdir(parents=True, exist_ok=True)
        result = run(["gh", "release", "download", tag, "-R", REPOSITORY, "-p", asset, "-D", str(target.parent),
                      "--clobber"], timeout=900)
        if result.returncode != 0 or not target.is_file():
            raise RuntimeError(f"cannot download {asset}: {result.stderr.strip()[:200]}")
    return target


def latest_tag(version):
    result = run(["gh", "api", f"repos/{REPOSITORY}/releases?per_page=50"], timeout=120)
    if result.returncode != 0:
        raise RuntimeError(f"cannot list releases: {result.stderr.strip()[:200]}")
    tag = pick_previous(json.loads(result.stdout or "[]"), version)
    if not tag:
        raise RuntimeError("no earlier release with a crossdesk-macos-arm64 package to update from")
    return tag


class LogWatch:
    """`log stream` cho authd và SecurityAgent, có marker đầu và cuối để chứng minh nó đang nghe."""

    def __init__(self, path):
        self.path = path
        self.token = "crossdesk-update-smoke-" + secrets.token_hex(6)
        self.process = None

    def _marker_seen(self, label):
        lines = self.path.read_text(encoding="utf-8", errors="replace").splitlines()
        return any(is_marker(event, f"{self.token} {label}") for event in parse_events(lines))

    def _mark(self, label):
        subprocess.run(["/usr/bin/logger", f"{self.token} {label}"], check=False)
        deadline = time.monotonic() + MARKER_WAIT
        while time.monotonic() < deadline:
            if self._marker_seen(label):
                return True
            time.sleep(0.25)
            subprocess.run(["/usr/bin/logger", f"{self.token} {label}"], check=False)
        return False

    def start(self):
        output = open(self.path, "w", encoding="utf-8")
        self.process = subprocess.Popen(
            ["/usr/bin/log", "stream", "--info", "--style", "ndjson",
             "--predicate", LOG_PREDICATE.format(token=self.token)],
            stdout=output, stderr=subprocess.DEVNULL, stdin=subprocess.DEVNULL)
        output.close()
        return self._mark("begin")

    def stop(self):
        seen = self._mark("end")
        self.process.terminate()
        try:
            self.process.wait(timeout=10)
        except subprocess.TimeoutExpired:
            self.process.kill()
            self.process.wait()
        return seen

    def events(self):
        return parse_events(self.path.read_text(encoding="utf-8", errors="replace").splitlines())


def build_driver(source, output):
    compiler = shutil.which("clang++") or "/usr/bin/clang++"
    result = run([compiler, "-std=c++20", "-O1", "-w", f"-I{source / 'apps/desktop/src'}",
                  str(source / DRIVER_TEST), str(source / DRIVER_ENGINE),
                  "-framework", "Security", "-framework", "CoreFoundation", "-o", str(output)], timeout=600)
    if result.returncode != 0:
        raise RuntimeError("cannot build the update driver: " + " ".join(result.stderr.strip().splitlines()[:5]))


def build_detector(directory):
    source = directory / "auth-probe.c"
    source.write_text(DETECTOR_SOURCE, encoding="utf-8")
    binary = directory / "auth-probe"
    compiler = shutil.which("clang") or "/usr/bin/clang"
    result = run([compiler, "-O1", "-w", str(source), "-framework", "Security", "-o", str(binary)], timeout=300)
    if result.returncode != 0:
        raise RuntimeError("cannot build the authorization probe: " + " ".join(result.stderr.strip().splitlines()[:5]))
    return binary


def smoke(args, report, work, detector):
    source = Path(args.source).resolve()
    if not (source / DRIVER_TEST).is_file() or not (source / DRIVER_ENGINE).is_file():
        report["skipped"] = True
        raise RuntimeError(f"{source.name} has no {DRIVER_TEST}; this commit predates the user-level update path")
    package = Path(args.package).resolve()
    version = args.version.lstrip("v")
    problems = []

    if args.previous_app:
        previous_app = Path(args.previous_app).resolve()
        report["previous_source"] = "app"
    else:
        if args.previous_pkg:
            previous = Path(args.previous_pkg).resolve()
            report["previous_source"] = "pkg"
        else:
            tag = args.previous_tag or latest_tag(version)
            previous = previous_package(tag, Path(args.cache).expanduser())
            report["previous_source"] = f"release {tag}"
        previous_dir = work / "previous"
        previous_dir.mkdir()
        previous_app = expand_app(previous, previous_dir)
    info = plistlib.loads((previous_app / "Contents" / "Info.plist").read_bytes())
    report["previous_version"] = info.get("CFBundleShortVersionString")
    report["previous_build"] = info.get("CFBundleVersion")

    new_dir = work / "new"
    new_dir.mkdir()
    updater = expand_app(package, new_dir) / "Contents" / "MacOS" / "crossdesk_updater"
    updater_imports = forbidden_imports(run(["/usr/bin/nm", "-u", str(updater)]).stdout, PROMPT_IMPORTS)
    updater_bytes = updater.read_bytes()
    updater_strings = [text.decode() for text in PROMPT_STRINGS if text in updater_bytes]
    report["updater_prompt_imports"] = updater_imports
    report["updater_prompt_strings"] = updater_strings
    if updater_imports or updater_strings:
        problems.append("the packaged crossdesk_updater can still ask for a password: "
                        + ", ".join(updater_imports + updater_strings))
    shutil.rmtree(new_dir, ignore_errors=True)

    driver = work / "update-driver"
    build_driver(source, driver)
    driver_imports = forbidden_imports(run(["/usr/bin/nm", "-u", str(driver)]).stdout,
                                       PROMPT_IMPORTS + HELPER_IMPORTS)
    report["driver_privileged_imports"] = driver_imports
    if driver_imports:
        problems.append("the update driver links privileged APIs: " + ", ".join(driver_imports))

    # TMPDIR trỏ vào thư mục làm việc để mọi thứ driver tạo ra (bản cài thử, bản mới, bản dự phòng)
    # nằm dưới `work`, nhờ vậy sự kiện cấp quyền nhắc tới chúng quy được về smoke.
    driver_tmp = work / "driver-tmp"
    driver_tmp.mkdir()
    environment = dict(os.environ, TMPDIR=str(driver_tmp) + "/")
    probe_binary = build_detector(detector)
    before = snapshot(INSTALLED_APP)
    watch = LogWatch(work / "authorization.ndjson")
    listening = watch.start()
    probe = subprocess.Popen([str(probe_binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                             stdin=subprocess.DEVNULL)
    try:
        probe_exit = probe.wait(timeout=60)
    except subprocess.TimeoutExpired:
        probe.kill()
        probe_exit = probe.wait()
    process = subprocess.Popen([str(driver), "--smoke", str(previous_app), str(package), version,
                                "--sha256", sha256_file(package)], env=environment,
                               stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace")
    try:
        output, _ = process.communicate(timeout=900)
    except subprocess.TimeoutExpired:
        process.kill()
        output, _ = process.communicate()
        problems.append("the update driver did not finish within 15 minutes")
    listening = watch.stop() and listening
    after = snapshot(INSTALLED_APP)

    report["driver_output"] = output.strip().splitlines()[-20:]
    if process.returncode != 0 or "SMOKE OK" not in output:
        problems.append(f"the update from {report['previous_version']} to {version} failed "
                        f"(exit {process.returncode})")
    if not listening:
        problems.append("log stream did not deliver the begin and end markers, so a password prompt "
                        "could have gone unseen")
    events = watch.events()
    # `detector` nằm ngoài `work`, nên sự kiện của chương trình dò không bị tính là của smoke.
    report["authorization_detector_seen"] = bool(attributed_events(events, [detector], {probe.pid}, watch.token))
    if not report["authorization_detector_seen"]:
        problems.append(f"authd never reported the probe asking for a right (probe exit {probe_exit}), "
                        "so a password prompt could have gone unseen")
    attributed = attributed_events(events, [work, package], {process.pid}, watch.token)
    report["authorization_events_seen"] = len([event for event in events if not is_marker(event, watch.token)])
    report["authorization_events_from_smoke"] = attributed
    if attributed:
        problems.append("the update asked macOS for authorization: " + attributed[0])
    report["installed_app_unchanged"] = before == after
    if before != after:
        problems.append(f"{INSTALLED_APP} changed during the smoke")
    return problems


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--package", required=True, help="the new .pkg")
    parser.add_argument("--version", required=True, help="the version the new app reports")
    parser.add_argument("--source", required=True, help="source tree of the release commit")
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--previous-app", help="an installed-style CrossDesk.app of the previous release")
    group.add_argument("--previous-pkg", help="the previous release .pkg")
    group.add_argument("--previous-tag",
                       help=f"a release tag of {REPOSITORY} (default: the latest one with a macOS package)")
    parser.add_argument("--cache", default="~/build/crossdesk/previous-releases",
                        help="where downloaded previous releases are kept")
    parser.add_argument("--report", help="write the JSON report here")
    args = parser.parse_args(argv)

    report = {"format": 1, "ok": False, "skipped": False, "error": "", "version": args.version.lstrip("v")}
    if sys.platform != "darwin":
        parser.error("the update smoke runs on macOS only")
    with tempfile.TemporaryDirectory(prefix="crossdesk-update-smoke-") as directory:
        root = Path(directory).resolve()
        work, detector = root / "update", root / "detector"
        work.mkdir()
        detector.mkdir()
        try:
            problems = smoke(args, report, work, detector)
        except (OSError, RuntimeError, ValueError, subprocess.SubprocessError) as error:
            problems = [str(error)]
    report["ok"] = not problems and not report["skipped"]
    report["error"] = "; ".join(problems)
    if args.report:
        Path(args.report).parent.mkdir(parents=True, exist_ok=True)
        Path(args.report).write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    for line in report.get("driver_output", []):
        print(f"  | {line}")
    status = "PASS" if report["ok"] else ("SKIPPED" if report["skipped"] else "FAIL")
    print(f"macos-update-smoke: {status} {report.get('previous_version') or '?'} -> {report['version']}"
          f" (authorization probe seen: {'yes' if report.get('authorization_detector_seen') else 'no'},"
          f" events seen {report.get('authorization_events_seen', 0)},"
          f" from the smoke {len(report.get('authorization_events_from_smoke', []))})")
    for problem in problems:
        print(f"  - {problem}", file=sys.stderr)
    return 0 if report["ok"] else 1


if __name__ == "__main__":
    sys.exit(main())
