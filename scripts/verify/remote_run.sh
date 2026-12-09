#!/usr/bin/env bash
# Chạy trên máy từ xa (Windows qua Git Bash, hoặc WSL): giải nén cây mã vừa gửi lên rồi chạy kiểm tra.
# Cách dùng: remote_run.sh <thư mục làm việc> <token> <commit> <nền tảng>
set -euo pipefail

if [[ $# -ne 4 ]]; then
  echo "usage: remote_run.sh <work-dir> <token> <commit> <platform>" >&2
  exit 2
fi
WORK="$1"
TOKEN="$2"
COMMIT="$3"
PLATFORM="$4"

# Chỉ xoá trong thư mục dành riêng cho việc kiểm tra, không bao giờ đụng checkout build thật.
case "$WORK" in
  */crossdesk-verify) ;;
  *)
    echo "remote_run.sh: refusing work dir that does not end in crossdesk-verify" >&2
    exit 2
    ;;
esac
if [[ ! -f "$WORK/tree.tgz" ]]; then
  echo "remote_run.sh: $WORK/tree.tgz is missing" >&2
  exit 1
fi

rm -rf "$WORK/tree"
mkdir -p "$WORK/tree"
tar -xzf "$WORK/tree.tgz" -C "$WORK/tree"
cd "$WORK/tree"

if [[ -f .verify-deps/include/nlohmann/json.hpp ]]; then
  CROSSDESK_NLOHMANN_INCLUDE="$PWD/.verify-deps/include"
  if command -v cygpath >/dev/null 2>&1; then
    CROSSDESK_NLOHMANN_INCLUDE="$(cygpath -m "$CROSSDESK_NLOHMANN_INCLUDE")"
  fi
  export CROSSDESK_NLOHMANN_INCLUDE
fi
export CROSSDESK_VERIFY_COMMIT="$COMMIT"

exec bash scripts/verify/run_checks.sh --platform "$PLATFORM" --token "$TOKEN"
