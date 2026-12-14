#!/usr/bin/env bash
# Điểm vào kiểm tra hồi quy của fork, thay cho CI: chạy cùng một bộ kiểm tra trên Mac này, trên
# Windows (Git Bash qua ssh) và trên WSL (qua ssh, nice -n 19, XMAKE_GLOBALDIR riêng).
#
# Không tin exit 0: mỗi máy in transcript có sentinel (scripts/verify/run_checks.py), và lượt chạy
# chỉ đạt khi transcript của từng máy qua bước --validate (đủ kiểm tra, không FAIL, chỉ SKIP đã
# khai báo, token khớp, có VERIFY-END) và exit code cũng bằng 0.
#
# Cách dùng:
#   scripts/verify_local.sh                     # cả ba máy
#   scripts/verify_local.sh mac wsl             # chỉ những máy được nêu
#   scripts/verify_local.sh mac --artefacts build/macosx/arm64/release/CrossDesk.app
#   scripts/verify_local.sh --long              # test có seed chạy nhiều seed hơn (vài phút)
#   scripts/verify_local.sh mac --gui build/macosx/arm64/release/crossdesk
#   scripts/verify_local.sh windows --windows-gui C:/build/x/build/windows/x64/release/crossdesk.exe
#                                               # thêm fuzzer GUI có seed trên bản build đã dựng sẵn
#
# Máy xa lấy từ các khoá CROSSDESK_RELEASE_{WINDOWS,LINUX}_SSH[_PORT] trong release.env (chỉ đọc
# đúng các khoá đó, không source cả tệp), hoặc ghi đè bằng biến môi trường:
#   CROSSDESK_VERIFY_WINDOWS_SSH, CROSSDESK_VERIFY_WINDOWS_PORT, CROSSDESK_VERIFY_WINDOWS_DIR,
#   CROSSDESK_VERIFY_WINDOWS_BASH, CROSSDESK_VERIFY_WSL_SSH, CROSSDESK_VERIFY_WSL_PORT,
#   CROSSDESK_VERIFY_WSL_JUMP (máy trung gian khi không vào thẳng được cổng của WSL; để trống thì
#   tự thử vào thẳng rồi mới đi vòng qua máy Windows).
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
RELEASE_ENV="${CROSSDESK_RELEASE_ENV:-$HOME/.config/crossdesk/release.env}"

die() {
  echo "verify_local: $*" >&2
  exit 2
}

usage() {
  sed -n '2,23p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
  exit "${1:-0}"
}

TARGETS=()
ARTEFACTS=()
LONG_MODE=()
GUI_BINARY=""
WINDOWS_GUI=""
while [[ $# -gt 0 ]]; do
  case "$1" in
    mac | macos) TARGETS+=(mac) ;;
    windows | win) TARGETS+=(windows) ;;
    wsl | linux) TARGETS+=(wsl) ;;
    --artefacts)
      [[ $# -ge 2 ]] || die "--artefacts needs a path"
      ARTEFACTS+=("$2")
      shift
      ;;
    --long) LONG_MODE=(--long) ;;
    --gui)
      [[ $# -ge 2 ]] || die "--gui needs the path of a macOS build"
      GUI_BINARY="$2"
      shift
      ;;
    --windows-gui)
      [[ $# -ge 2 ]] || die "--windows-gui needs the path of crossdesk.exe on the Windows machine"
      WINDOWS_GUI="$2"
      shift
      ;;
    -h | --help) usage 0 ;;
    *) die "unknown argument: $1" ;;
  esac
  shift
done
[[ ${#TARGETS[@]} -gt 0 ]] || TARGETS=(mac windows wsl)
if [[ ${#ARTEFACTS[@]} -gt 0 && " ${TARGETS[*]} " != *" mac "* ]]; then
  # Artefact chỉ được quét trên Mac này; bỏ qua lặng lẽ sẽ cho ALL OK mà chưa quét gì.
  die "--artefacts is scanned on this Mac only: add the mac target (scripts/verify_local.sh mac --artefacts <path>)"
fi
# Cờ GUI không có máy đích tương ứng thì lượt chạy sẽ báo đạt mà fuzzer chưa chạy: từ chối luôn.
if [[ -n "$GUI_BINARY" ]]; then
  [[ " ${TARGETS[*]} " == *" mac "* ]] || die "--gui runs on this Mac only: add the mac target"
  [[ -f "$GUI_BINARY" ]] || die "--gui: no such file: $GUI_BINARY"
  GUI_BINARY="$(cd "$(dirname "$GUI_BINARY")" && pwd)/$(basename "$GUI_BINARY")"
fi
if [[ -n "$WINDOWS_GUI" ]]; then
  [[ " ${TARGETS[*]} " == *" windows "* ]] || die "--windows-gui runs on the Windows machine only: add the windows target"
  # Lệnh tới máy Windows đi qua cmd.exe trong đúng một cặp nháy kép: chỉ nhận đường dẫn không khoảng trắng.
  [[ "$WINDOWS_GUI" == [A-Za-z]:/*.exe && "$WINDOWS_GUI" != *[\ \"\'\&\|\<\>^%]* ]] ||
    die "--windows-gui must look like C:/.../crossdesk.exe (forward slashes, no spaces)"
fi

# Đọc một khoá trong release.env mà không chạy tệp đó; bỏ một cặp nháy bao ngoài nếu có.
env_value() {
  local key="$1" line
  [[ -f "$RELEASE_ENV" ]] || return 0
  line="$(sed -n "s/^${key}=//p" "$RELEASE_ENV" | tail -n 1)"
  line="${line%\"}"
  line="${line#\"}"
  line="${line%\'}"
  line="${line#\'}"
  printf '%s' "$line"
}

random_token() {
  od -An -N8 -tx1 /dev/urandom | tr -d ' \n'
}

COMMIT="$(git -C "$ROOT" rev-parse --short=12 HEAD)"
if [[ -n "$(git -C "$ROOT" status --porcelain)" ]]; then
  COMMIT="$COMMIT+dirty"
fi
# Kèm PID để hai lượt chạy cùng một giây không ghi đè log của nhau.
STAMP="$(date +%Y%m%d-%H%M%S)-$$"
LOG_DIR="$ROOT/build/verify/$STAMP"
mkdir -p "$ROOT/build/verify"
mkdir "$LOG_DIR"

PYTHON="$(command -v python3 || true)"
[[ -n "$PYTHON" ]] || die "python3 is required on this Mac"
export PYTHONDONTWRITEBYTECODE=1

SSH_COMMON=(-o BatchMode=yes -o ConnectTimeout=15 -o ServerAliveInterval=30 -o ServerAliveCountMax=10)

# Gói cây mã đang làm (tệp đã track và tệp mới chưa bị ignore) kèm header nlohmann cho máy thiếu nó.
# Trên máy xa, mỗi lượt chạy dùng thư mục riêng <thư mục làm việc>/run-<token>, để hai lượt chạy
# song song không giải nén hay kiểm nhầm cây mã của nhau.
TREE_ARCHIVE="$LOG_DIR/tree.tgz"
build_tree_archive() {
  local list="$LOG_DIR/tree.list" deps="$LOG_DIR/deps" include
  (cd "$ROOT" && git ls-files -z --cached --others --exclude-standard) |
    while IFS= read -r -d '' name; do
      if [[ -f "$ROOT/$name" || -L "$ROOT/$name" ]]; then
        printf '%s\0' "$name"
      fi
    done >"$list"
  # git ls-files không liệt kê tệp bên trong submodule: nối thêm header công khai mà test C++ cần.
  "$PYTHON" -B -c 'import sys; sys.path.insert(0, sys.argv[1]); import regression_gates as g; sys.stdout.write("".join(n + "\0" for n in g.submodule_headers(sys.argv[2])))' "$ROOT/scripts/verify" "$ROOT" >"$LOG_DIR/submodule.list"
  [[ -s "$LOG_DIR/submodule.list" ]] || die "MiniRTC headers not found under deps/submodules (run git submodule update --init)"
  cat "$LOG_DIR/submodule.list" >>"$list"
  include="$("$PYTHON" -B -c 'import sys; sys.path.insert(0, sys.argv[1]); import regression_gates as g; print(g.find_nlohmann_include() or "")' "$ROOT/scripts/verify")"
  [[ -n "$include" ]] || die "nlohmann/json.hpp not found on this Mac (needed by version-order-cpp on the remotes)"
  mkdir -p "$deps/.verify-deps/include"
  cp -R "$include/nlohmann" "$deps/.verify-deps/include/"
  # bsdtar áp -C cuối cùng cho cả danh sách -T, nên tạo tar từ gốc repo trước rồi mới nối thư mục deps.
  (cd "$ROOT" && COPYFILE_DISABLE=1 tar --no-mac-metadata --no-xattrs --no-acls --no-fflags -cf "$LOG_DIR/tree.tar" --null -T "$list")
  COPYFILE_DISABLE=1 tar --no-mac-metadata --no-xattrs --no-acls --no-fflags -rf "$LOG_DIR/tree.tar" -C "$deps" .verify-deps
  gzip -c "$LOG_DIR/tree.tar" >"$TREE_ARCHIVE"
  rm -f "$LOG_DIR/tree.tar"
  echo "verify_local: packed $(tr -cd '\0' <"$list" | wc -c | tr -d ' ') files ($(du -h "$TREE_ARCHIVE" | cut -f1))"
}

STATUS_LINES=()
FAILED=()

# Ghi nhận kết quả một máy: đạt khi exit 0 và transcript qua --validate.
record() {
  local label="$1" platform="$2" token="$3" code="$4" log="$5" extra=()
  local verdict
  if [[ "$platform" == macos && ${#ARTEFACTS[@]} -gt 0 ]]; then
    extra=(--expect-artefacts)
  fi
  if [[ ( "$platform" == macos && -n "$GUI_BINARY" ) || ( "$platform" == windows && -n "$WINDOWS_GUI" ) ]]; then
    extra+=(--expect-gui)
  fi
  set +e
  verdict="$("$PYTHON" -B "$ROOT/scripts/verify/run_checks.py" --validate "$log" --platform "$platform" \
    --token "$token" "${extra[@]+"${extra[@]}"}" "${LONG_MODE[@]+"${LONG_MODE[@]}"}")"
  local validate_code=$?
  set -e
  if [[ "$code" -ne 0 ]]; then
    verdict="$verdict"$'\n'"  - $label run exited with code $code"
    validate_code=1
  fi
  STATUS_LINES+=("$verdict")
  echo "$verdict"
  if [[ $validate_code -ne 0 ]]; then
    FAILED+=("$label")
  fi
}

run_mac() {
  local token log code
  token="$(random_token)"
  log="$LOG_DIR/macos.log"
  local args=(--platform macos --token "$token" "${LONG_MODE[@]+"${LONG_MODE[@]}"}")
  local item
  for item in "${ARTEFACTS[@]+"${ARTEFACTS[@]}"}"; do
    args+=(--artefacts "$item")
  done
  if [[ -n "$GUI_BINARY" ]]; then
    args+=(--gui-binary "$GUI_BINARY")
  fi
  echo "== macos (this Mac)"
  set +e
  CROSSDESK_VERIFY_COMMIT="$COMMIT" bash "$ROOT/scripts/verify/run_checks.sh" "${args[@]}" </dev/null 2>&1 | tee "$log"
  code=${PIPESTATUS[0]}
  set -e
  record macos macos "$token" "$code" "$log"
}

run_windows() {
  local host port work bash_path posix token log code
  host="${CROSSDESK_VERIFY_WINDOWS_SSH:-$(env_value CROSSDESK_RELEASE_WINDOWS_SSH)}"
  port="${CROSSDESK_VERIFY_WINDOWS_PORT:-$(env_value CROSSDESK_RELEASE_WINDOWS_SSH_PORT)}"
  port="${port:-22}"
  work="${CROSSDESK_VERIFY_WINDOWS_DIR:-C:/build/crossdesk-verify}"
  bash_path="${CROSSDESK_VERIFY_WINDOWS_BASH:-C:\\Program Files\\Git\\bin\\bash.exe}"
  [[ -n "$host" ]] || die "no Windows host: set CROSSDESK_VERIFY_WINDOWS_SSH or CROSSDESK_RELEASE_WINDOWS_SSH"
  [[ "$work" == [A-Za-z]:/*crossdesk-verify && "$work" != *[\ \"]* ]] ||
    die "Windows work dir must look like C:/.../crossdesk-verify (no spaces)"
  token="$(random_token)"
  local drive="${work:0:1}" run="$work/run-$token" win_run
  win_run="${run//\//\\}"
  posix="/$(printf '%s' "$drive" | tr '[:upper:]' '[:lower:]')${run:2}"
  log="$LOG_DIR/windows.log"
  echo "== windows ($posix via Git Bash)"
  set +e
  {
    # Shell mặc định của OpenSSH trên Windows là cmd.exe; lệnh chỉ được có đúng một cặp nháy kép.
    # mkdir của cmd tạo luôn thư mục cha và báo lỗi nếu run-<token> đã có.
    ssh -n "${SSH_COMMON[@]}" -p "$port" "$host" "mkdir $win_run" &&
      scp -q "${SSH_COMMON[@]}" -P "$port" "$TREE_ARCHIVE" "$ROOT/scripts/verify/remote_run.sh" "$host:$run/" </dev/null &&
      ssh -n "${SSH_COMMON[@]}" -p "$port" "$host" \
        "\"$bash_path\" -l $posix/remote_run.sh $posix $token $COMMIT windows ${LONG_MODE[*]+${LONG_MODE[*]}}${WINDOWS_GUI:+ --gui-binary $WINDOWS_GUI}"
  } 2>&1 | tee "$log"
  code=${PIPESTATUS[0]}
  set -e
  record windows windows "$token" "$code" "$log"
}

run_wsl() {
  local target port jump jump_port user host token log code run ssh_args=()
  target="${CROSSDESK_VERIFY_WSL_SSH:-$(env_value CROSSDESK_RELEASE_LINUX_SSH)}"
  port="${CROSSDESK_VERIFY_WSL_PORT:-$(env_value CROSSDESK_RELEASE_LINUX_SSH_PORT)}"
  port="${port:-22}"
  [[ -n "$target" ]] || die "no WSL host: set CROSSDESK_VERIFY_WSL_SSH or CROSSDESK_RELEASE_LINUX_SSH"
  jump="${CROSSDESK_VERIFY_WSL_JUMP:-}"
  if [[ -z "$jump" ]] && ! ssh -n "${SSH_COMMON[@]}" -o ConnectTimeout=8 -p "$port" "$target" true >/dev/null 2>&1; then
    # Cổng của WSL thường chỉ mở trên chính máy Windows: đi vòng qua máy Windows tới 127.0.0.1.
    jump="${CROSSDESK_VERIFY_WINDOWS_SSH:-$(env_value CROSSDESK_RELEASE_WINDOWS_SSH)}"
    [[ -n "$jump" ]] || die "WSL is unreachable and no jump host is configured"
    # -p bên dưới là cổng của WSL; cổng ssh của máy Windows phải đi cùng địa chỉ máy trung gian.
    jump_port="${CROSSDESK_VERIFY_WINDOWS_PORT:-$(env_value CROSSDESK_RELEASE_WINDOWS_SSH_PORT)}"
    if [[ -n "$jump_port" ]]; then
      jump="$jump:$jump_port"
    fi
  fi
  if [[ -n "$jump" ]]; then
    user="${target%@*}"
    host="${target#*@}"
    [[ "$user" != "$target" ]] || user="${USER:-$(id -un)}"
    ssh_args=(-o "HostKeyAlias=[$host]:$port" -J "$jump" -p "$port" "$user@127.0.0.1")
  else
    ssh_args=(-p "$port" "$target")
  fi
  token="$(random_token)"
  run="\$HOME/crossdesk-verify/run-$token"
  log="$LOG_DIR/wsl.log"
  echo "== wsl (nice -n 19${jump:+, via jump host})"
  set +e
  {
    ssh "${SSH_COMMON[@]}" "${ssh_args[@]}" \
      "mkdir -p \"\$HOME/crossdesk-verify\" && mkdir \"$run\" && cat > \"$run/tree.tgz\"" <"$TREE_ARCHIVE" &&
      ssh "${SSH_COMMON[@]}" "${ssh_args[@]}" "cat > \"$run/remote_run.sh\"" <"$ROOT/scripts/verify/remote_run.sh" &&
      ssh -n "${SSH_COMMON[@]}" "${ssh_args[@]}" \
        "nice -n 19 env XMAKE_GLOBALDIR=\"\$HOME/.crossdesk-verify-xmake\" bash \"$run/remote_run.sh\" \"$run\" $token $COMMIT wsl ${LONG_MODE[*]+${LONG_MODE[*]}}"
  } 2>&1 | tee "$log"
  code=${PIPESTATUS[0]}
  set -e
  record wsl wsl "$token" "$code" "$log"
}

[[ "$COMMIT" =~ ^[0-9a-f]+(\+dirty)?$ ]] || die "unexpected commit label: $COMMIT"
for target_name in "${TARGETS[@]}"; do
  if [[ "$target_name" != mac ]]; then
    build_tree_archive
    break
  fi
done

for target_name in "${TARGETS[@]}"; do
  case "$target_name" in
    mac) run_mac ;;
    windows) run_windows ;;
    wsl) run_wsl ;;
  esac
done

echo
echo "== verify_local summary (commit $COMMIT, logs in build/verify/$STAMP)"
for line in "${STATUS_LINES[@]}"; do
  echo "$line"
done
if [[ ${#FAILED[@]} -gt 0 ]]; then
  echo "verify_local: FAILED on: ${FAILED[*]}"
  exit 1
fi
echo "verify_local: ALL OK (${TARGETS[*]})"
