"""Cổng lớp 13: bản chẩn đoán người dùng sao chép không được lộ ID thiết bị, mật khẩu, token, địa chỉ IP
hay tên máy.

Báo lỗi từ máy ở xa đi qua tin nhắn và issue, nên mọi chữ trong bản chẩn đoán phải qua bộ che của
`libs/diagnostics`. Cổng biên dịch test thật của thư viện và chạy nó với nhiều seed: mỗi vòng sinh
bí mật giả ở nhiều dạng (ID nhóm, IPv6 nén, token trong JSON, đường dẫn home...) xen với chữ an toàn
(tên codec, mã lỗi, tên tệp), rồi đòi bản chẩn đoán EN và VI không chứa bí mật nào mà vẫn giữ chữ an
toàn. Lỗi che sót hay che thừa thường chỉ hiện ở vài seed, nên một seed là không đủ.

Module được `regression_gates.py` nhập ở cuối tệp để cổng đăng ký vào GATES.
"""

from __future__ import annotations

import os
import subprocess
import sys
import tempfile
from pathlib import Path

import regression_gates as gates
from regression_gates import Skip, gate

DIAGNOSTICS_DIR = "libs/diagnostics"
DIAGNOSTICS_TEST = "libs/diagnostics/tests/diagnostic_summary_test.cpp"
# Seed mặc định của test và bảy seed cố định khác; mỗi seed chạy dưới một giây.
DIAGNOSTICS_SEEDS = (20261214, 1, 2, 3, 4, 5, 6, 7)
DIAGNOSTICS_ROUNDS = 3000


@gate("diagnostic-redaction", 13)
def gate_diagnostic_redaction(context):
    root = context.root
    compiler = gates.find_cxx()
    include = gates.find_nlohmann_include()
    if not compiler or not include:
        missing = "a C++ compiler" if not compiler else "nlohmann_json headers (CROSSDESK_NLOHMANN_INCLUDE)"
        if sys.platform.startswith("linux"):
            raise Skip(f"needs {missing}")
        return [f"needs {missing}"]
    sources = sorted((root / DIAGNOSTICS_DIR / "src").glob("*.cpp"))
    if not sources:
        return [f"no sources under {DIAGNOSTICS_DIR}/src"]
    problems = []
    with tempfile.TemporaryDirectory(prefix="crossdesk-verify-diagnostics-") as directory:
        binary = Path(directory) / ("diagnostics.exe" if os.name == "nt" else "diagnostics")
        error = gates.compile_cxx(compiler, [*sources, root / DIAGNOSTICS_TEST], binary,
                                  [root / DIAGNOSTICS_DIR / "include", include])
        if error:
            return [f"cannot build {DIAGNOSTICS_TEST}: {error}"]
        for seed in DIAGNOSTICS_SEEDS:
            result = subprocess.run([str(binary), str(seed), str(DIAGNOSTICS_ROUNDS)], capture_output=True,
                                    text=True, errors="replace", timeout=120, stdin=subprocess.DEVNULL)
            marker = (f"diagnostic summary: rules, parsing and {DIAGNOSTICS_ROUNDS} seeded rounds passed "
                      f"(seed {seed})")
            if result.returncode != 0 or marker not in result.stdout.splitlines():
                lines = (result.stdout + result.stderr).strip().splitlines()
                problems.append(f"seed {seed}: exit {result.returncode}: " + " | ".join(lines[:3])[:400])
    return problems
