#!/usr/bin/env bash
# Chọn Python 3.9+ của máy rồi chạy run_checks.py; dùng được trên macOS, Linux, WSL và Git Bash.
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
export PYTHONDONTWRITEBYTECODE=1

PYTHON=()
case "$(uname -s)" in
  MINGW* | MSYS* | CYGWIN*)
    # python3 trên Windows thường là stub của Microsoft Store, nên dùng py launcher.
    if command -v py >/dev/null 2>&1; then
      PYTHON=(py -3)
    fi
    # Các cổng chạy script bash qua đường dẫn này; Python của Windows không tự tìm được Git Bash.
    if [[ -z "${CROSSDESK_VERIFY_BASH:-}" ]] && command -v cygpath >/dev/null 2>&1; then
      CROSSDESK_VERIFY_BASH="$(cygpath -m "$BASH")"
      export CROSSDESK_VERIFY_BASH
    fi
    ;;
esac
if [[ ${#PYTHON[@]} -eq 0 ]]; then
  for candidate in python3 python; do
    if command -v "$candidate" >/dev/null 2>&1 &&
      "$candidate" -c 'import sys; sys.exit(0 if sys.version_info >= (3, 9) else 1)' 2>/dev/null; then
      PYTHON=("$candidate")
      break
    fi
  done
fi
if [[ ${#PYTHON[@]} -eq 0 ]]; then
  echo "run_checks.sh: no Python 3.9+ found" >&2
  exit 1
fi

exec "${PYTHON[@]}" -B "$HERE/run_checks.py" "$@"
