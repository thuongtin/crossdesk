#!/usr/bin/env bash
# Chạy trên máy từ xa (Windows qua Git Bash, hoặc WSL): giải nén cây mã vừa gửi lên rồi chạy kiểm tra.
# Cách dùng: remote_run.sh <thư mục lượt chạy> <token> <commit> <nền tảng> [--long] [--gui-binary <exe>]
#
# Thư mục lượt chạy là <...>/crossdesk-verify/run-<token>, riêng cho từng lượt: hai lượt chạy song
# song trên cùng máy không giải nén hay kiểm nhầm cây mã của nhau.
set -euo pipefail

usage() {
  echo "usage: remote_run.sh <run-dir> <token> <commit> <platform> [--long] [--gui-binary <exe>]" >&2
  exit 2
}
[[ $# -ge 4 ]] || usage
RUN="$1"
TOKEN="$2"
COMMIT="$3"
PLATFORM="$4"
shift 4
MODE=()
while [[ $# -gt 0 ]]; do
  case "$1" in
    --long) MODE+=(--long) ;;
    # Bản build GUI đã dựng sẵn trên máy này, cho cổng gui-smoke-fuzz (verify_local.sh --windows-gui).
    --gui-binary)
      [[ $# -ge 2 && -n "$2" ]] || usage
      MODE+=(--gui-binary "$2")
      shift
      ;;
    *) usage ;;
  esac
  shift
done

# Chỉ xoá trong thư mục dành riêng cho việc kiểm tra, không bao giờ đụng checkout build thật.
case "$TOKEN" in
  "" | *[!0-9a-f]*)
    echo "remote_run.sh: token must be lowercase hex" >&2
    exit 2
    ;;
esac
case "$RUN" in
  */crossdesk-verify/run-"$TOKEN") ;;
  *)
    echo "remote_run.sh: refusing run dir that is not .../crossdesk-verify/run-<token>" >&2
    exit 2
    ;;
esac
BASE="${RUN%/run-"$TOKEN"}"
if [[ ! -f "$RUN/tree.tgz" ]]; then
  echo "remote_run.sh: $RUN/tree.tgz is missing" >&2
  exit 1
fi

cleanup() {
  # Rời thư mục trước khi xoá: Windows không xoá được thư mục đang là thư mục làm việc.
  cd "$BASE" && rm -rf "$RUN/tree" "$RUN/tree.tgz"
}
trap cleanup EXIT

# Lượt chạy bị ngắt giữa chừng để lại run-<token>; dọn những thư mục đã cũ hơn 12 giờ.
find "$BASE" -mindepth 1 -maxdepth 1 -type d -name 'run-*' ! -name "run-$TOKEN" -mmin +720 \
  -exec rm -rf {} + 2>/dev/null || true

mkdir "$RUN/tree"
tar -xzf "$RUN/tree.tgz" -C "$RUN/tree"
cd "$RUN/tree"

if [[ -f .verify-deps/include/nlohmann/json.hpp ]]; then
  CROSSDESK_NLOHMANN_INCLUDE="$PWD/.verify-deps/include"
  if command -v cygpath >/dev/null 2>&1; then
    CROSSDESK_NLOHMANN_INCLUDE="$(cygpath -m "$CROSSDESK_NLOHMANN_INCLUDE")"
  fi
  export CROSSDESK_NLOHMANN_INCLUDE
fi
export CROSSDESK_VERIFY_COMMIT="$COMMIT"

set +e
bash scripts/verify/run_checks.sh --platform "$PLATFORM" --token "$TOKEN" "${MODE[@]+"${MODE[@]}"}"
code=$?
set -e
exit "$code"
