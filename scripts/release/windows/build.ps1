# Build và đóng gói bộ cài Windows x64 của CrossDesk Postcard trong thư mục build riêng.
# Script này được build_windows.sh chép sang máy Windows rồi chạy qua SSH.
# Tương thích Windows PowerShell 5.1.
param(
  [Parameter(Mandatory = $true)] [string]$Root,
  [Parameter(Mandatory = $true)] [string]$RepoUrl,
  [Parameter(Mandatory = $true)] [string]$Commit,
  [Parameter(Mandatory = $true)] [string]$Version,
  [Parameter(Mandatory = $true)] [string]$PublicKey,
  [Parameter(Mandatory = $true)] [string]$ReleaseNotes,
  # Bản publish bắt buộc chạy được bước kiểm kết nối signaling (cần phiên SSH elevated).
  [switch]$RequireSignalingCheck
)

$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"
Set-StrictMode -Version Latest

$ForkUrl = "https://github.com/thuongtin/crossdesk"
$CudaPackage = "cuda 12.6.3"
$InetcUrl = "https://github.com/DigitalMediaServer/NSIS-INetC-plugin/releases/download/v1.0.5.7/InetC.zip"
$InetcSha256 = "b01077e56ebb19c005b45d40f837958ca6a92f51a5a937dc1bb497c7c7f2aa93"

function Write-Step {
  param([string]$Message)
  Write-Host "[windows $(Get-Date -Format HH:mm:ss)] $Message"
}

# Chạy lệnh native và dừng khi mã thoát khác 0. Hạ ErrorActionPreference trong
# phạm vi hàm để PowerShell 5.1 không coi dòng stderr của git là lỗi.
function Invoke-Native {
  param([string]$File, [string[]]$Arguments)
  $ErrorActionPreference = "Continue"
  & $File @Arguments
  if ($LASTEXITCODE -ne 0) {
    throw "$File $($Arguments -join ' ') failed with exit code $LASTEXITCODE"
  }
}

function Test-Native {
  param([string]$File, [string[]]$Arguments)
  $ErrorActionPreference = "Continue"
  & $File @Arguments 2>&1 | Out-Null
  return ($LASTEXITCODE -eq 0)
}

function Test-Elevated {
  $principal = New-Object Security.Principal.WindowsPrincipal(
    [Security.Principal.WindowsIdentity]::GetCurrent())
  return $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
}

# Báo cáo của bước kiểm khi app không được chạy; build_windows.sh và gate coi là trượt.
function Write-SignalingSkip {
  param([string]$Path, [string]$Reason)
  Write-Step "WARNING: the signaling check did not run: $Reason"
  [ordered]@{ format = 1; platform = "windows"; reached = "none"; ok = $false; skipped = $true
    error = $Reason } | ConvertTo-Json | Set-Content -Path $Path -Encoding ASCII
}

# Báo cáo smoke phát hành khi script không chạy hoặc không tự ghi được; build_windows.sh và gate coi là trượt.
function Write-SmokeFailure {
  param([string]$Path, [string]$Reason, [bool]$Skipped)
  Write-Step "WARNING: the release smoke did not pass: $Reason"
  [ordered]@{ format = 1; platform = "windows"; ok = $false; skipped = $Skipped
    error = $Reason } | ConvertTo-Json | Set-Content -Path $Path -Encoding ASCII
}

# crossdesk.exe đòi quyền admin (manifest requireAdministrator) và bước kiểm thêm một rule firewall
# tạm, nên bản publish cần phiên SSH elevated. Kiểm ngay từ đầu để không mất cả lượt build.
if ($RequireSignalingCheck -and !(Test-Elevated)) {
  throw "Publishing needs an elevated SSH session on the Windows builder: the signaling check runs crossdesk.exe, which requires administrator rights"
}

if ($RepoUrl -ne $ForkUrl) {
  throw "Refusing to build from $RepoUrl; only $ForkUrl is allowed"
}
if ($Version -notmatch '^v[0-9]+\.[0-9]+\.[0-9]+-[0-9]+-[0-9A-Za-z]+$') {
  throw "Invalid version: $Version"
}
if ($PublicKey -notmatch '^[0-9a-f]{64}$') {
  throw "Invalid update public key"
}
# Mục Changes của release notes, nhúng vào hộp thoại Release Notes của app.
if (!(Test-Path -PathType Leaf $ReleaseNotes) -or (Get-Item $ReleaseNotes).Length -eq 0) {
  throw "Missing release notes file: $ReleaseNotes"
}
$ReleaseNotes = (Resolve-Path $ReleaseNotes).Path

$src = Join-Path $Root "src"
$tools = Join-Path $Root "tools"
$out = Join-Path $Root "out\$Version"
New-Item -ItemType Directory -Force -Path $tools | Out-Null

# Bản clone riêng: chỉ clone từ fork, checkout đúng commit rồi xoá sạch file thừa.
Write-Step "Preparing $src at $Commit"
if (!(Test-Path (Join-Path $src ".git"))) {
  Invoke-Native git @("clone", "--no-checkout", $RepoUrl, $src)
}
$origin = (& git -C $src remote get-url origin).Trim()
if ($origin -ne $RepoUrl -and $origin -ne "$RepoUrl.git") {
  throw "Build clone $src points at $origin, expected $RepoUrl"
}
# Không để fetch tự kéo submodule theo mọi commit mới (xem prepare_clone trong lib.sh): commit minirtc
# mà lịch sử cũ ghim có thể đã bị upstream force-push mất. Bước submodule update chỉ lấy commit cần build.
Invoke-Native git @("-C", $src, "fetch", "--no-recurse-submodules", "--force", "--prune", "origin", "+refs/heads/*:refs/remotes/origin/*")
if (!(Test-Native git @("-C", $src, "cat-file", "-e", "$Commit^{commit}"))) {
  Invoke-Native git @("-C", $src, "fetch", "--no-recurse-submodules", "origin", $Commit)
}
Invoke-Native git @("-C", $src, "checkout", "--force", "--detach", $Commit)
Invoke-Native git @("-C", $src, "submodule", "sync", "--recursive")
Invoke-Native git @("-C", $src, "submodule", "update", "--init", "--recursive", "--force")
Invoke-Native git @("-C", $src, "clean", "-ffdxq")
Invoke-Native git @("-C", $src, "submodule", "foreach", "--quiet", "--recursive", "git clean -ffdxq")
$head = (& git -C $src rev-parse HEAD).Trim()
if ($head -ne $Commit) {
  throw "Checkout of $Commit failed, HEAD is $head"
}
$status = (& git -C $src status --porcelain --ignore-submodules=none | Out-String).Trim()
if ($status -ne "") {
  throw "Build clone is not clean after checkout: $status"
}

# Plugin NSIS nằm trong thư mục tools thay vì Program Files, nạp qua NSISCONFDIR
# nên không cần quyền admin và không sửa bản NSIS đang cài trên máy.
Write-Step "Preparing NSIS plugins"
$pluginDir = Join-Path $tools "nsis-plugins\x86-unicode"
New-Item -ItemType Directory -Force -Path $pluginDir | Out-Null
$inetcDll = Join-Path $pluginDir "INetC.dll"
if (!(Test-Path $inetcDll)) {
  $zip = Join-Path $tools "InetC-1.0.5.7.zip"
  Invoke-WebRequest -UseBasicParsing -Uri $InetcUrl -OutFile $zip
  $actual = (Get-FileHash -Algorithm SHA256 -Path $zip).Hash.ToLowerInvariant()
  if ($actual -ne $InetcSha256) {
    Remove-Item -Force $zip
    throw "INetC download checksum mismatch: $actual"
  }
  $extractDir = Join-Path $tools "InetC"
  Expand-Archive -Path $zip -DestinationPath $extractDir -Force
  Copy-Item (Join-Path $extractDir "x86-unicode\INetC.dll") $inetcDll -Force
}
Copy-Item (Join-Path $src "apps\desktop\scripts\windows\nsProcess.dll") $pluginDir -Force
$nsisConfDir = Join-Path $tools "nsisconf"
New-Item -ItemType Directory -Force -Path $nsisConfDir | Out-Null
Set-Content -Path (Join-Path $nsisConfDir "nsisconf.nsh") -Encoding ASCII `
  -Value "!addplugindir /x86-unicode `"$pluginDir`""
$env:NSISCONFDIR = $nsisConfDir

# CUDA lấy từ gói xmake giống CI upstream; dự án probe chỉ dùng để hỏi installdir.
Write-Step "Resolving $CudaPackage"
$env:XMAKE_THEME = "plain"
$probe = Join-Path $tools "cuda-probe"
New-Item -ItemType Directory -Force -Path $probe | Out-Null
Set-Content -Path (Join-Path $probe "xmake.lua") -Encoding ASCII -Value @"
add_requires("$CudaPackage")
target("cuda_probe")
    set_kind("phony")
    add_packages("cuda")
"@
Push-Location $probe
try {
  Invoke-Native xmake @("require", "-y", $CudaPackage)
  $ErrorActionPreference = "Continue"
  $info = & xmake require --info $CudaPackage 2>&1 | Out-String
  $ErrorActionPreference = "Stop"
} finally {
  Pop-Location
}
$match = [regex]::Match($info, 'installdir:\s*(\S.*)')
if (!$match.Success) {
  throw "Cannot resolve the CUDA install directory from xmake"
}
$env:CUDA_PATH = $match.Groups[1].Value.Trim()
Remove-Item Env:XMAKE_THEME
Write-Step "CUDA_PATH=$($env:CUDA_PATH)"

# Phiên bản nhúng trong app không có tiền tố v, giống bản fork đã phát hành;
# tên bộ cài vẫn giữ tiền tố v theo tag.
$AppVersion = $Version.Substring(1)
Write-Step "Building CrossDesk $AppVersion for Windows x64"
$env:CROSSDESK_UPDATE_PUBLIC_KEY = $PublicKey
Push-Location $src
try {
  $configureArgs = @("f", "-y", "-p", "windows", "-a", "x64", "-m", "release",
    "--CROSSDESK_VERSION=$AppVersion", "--CROSSDESK_UPDATE_PUBLIC_KEY=$PublicKey", "--USE_CUDA=true")
  # Ref cũ hơn option CROSSDESK_RELEASE_NOTES (dry-run với --ref) không nhận tham số này, xmake sẽ
  # từ chối cấu hình; khi đó build không nhúng notes và gate báo thiếu.
  $optionsFile = Join-Path $src "apps\desktop\xmake\options.lua"
  if ((Test-Path -PathType Leaf $optionsFile) -and
      (Select-String -Path $optionsFile -SimpleMatch -Quiet 'option("CROSSDESK_RELEASE_NOTES")')) {
    $configureArgs += "--CROSSDESK_RELEASE_NOTES=$ReleaseNotes"
  } else {
    Write-Step "WARNING: $Commit has no CROSSDESK_RELEASE_NOTES option; the build embeds no release notes"
  }
  # Bản phát hành đổi thư mục home của máy build thành "~" (xem apps/desktop/xmake/build_paths.lua).
  # Ref cũ hơn option này không nhận tham số; khi đó kiểm tra rò rỉ đường dẫn sẽ báo lỗi.
  $buildPathsFile = Join-Path $src "apps\desktop\xmake\build_paths.lua"
  if ((Test-Path -PathType Leaf $buildPathsFile) -and
      (Select-String -Path $buildPathsFile -SimpleMatch -Quiet 'option("CROSSDESK_REMAP_BUILD_PATHS")')) {
    $configureArgs += "--CROSSDESK_REMAP_BUILD_PATHS=y"
  } else {
    Write-Step "WARNING: $Commit has no CROSSDESK_REMAP_BUILD_PATHS option; the build keeps build machine paths"
  }
  Invoke-Native xmake $configureArgs
  Invoke-Native xmake @("b", "-vy", "crossdesk")
} finally {
  Pop-Location
}

Write-Step "Packaging installer"
Invoke-Native powershell @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File",
  (Join-Path $src "apps\desktop\scripts\windows\pkg_x64.ps1"), $Version)

$installerName = "crossdesk-win-x64-$Version.exe"
$installer = Join-Path $src "apps\desktop\scripts\windows\$installerName"
if (!(Test-Path $installer)) {
  throw "Missing installer: $installer"
}

# Thư mục out chứa bộ cài và bản sao các file thực thi gốc để chạy fork-conformance gate. Gate quét
# cả usbmmidd_v2 vì bộ cài nén payload: bản sao trong gate phải đủ mọi tệp mà nsis_script.nsi đóng gói,
# trừ VBCABLE_Driver_Pack46.zip: gói driver của bên thứ ba đã nén sẵn, quét chuỗi trong đó không có nghĩa.
if (Test-Path $out) {
  Remove-Item -Recurse -Force $out
}
$gate = Join-Path $out "gate"
New-Item -ItemType Directory -Force -Path $gate | Out-Null
Copy-Item $installer $out
$buildDir = Join-Path $src "build\windows\x64\release"
Get-ChildItem -Path $buildDir -File | Where-Object { $_.Extension -in ".exe", ".dll" } |
  ForEach-Object { Copy-Item $_.FullName $gate }
if (!(Test-Path (Join-Path $gate "crossdesk.exe"))) {
  throw "Missing crossdesk.exe in $buildDir"
}
$driverDir = Join-Path $buildDir "usbmmidd_v2"
if (Test-Path -PathType Container $driverDir) {
  Copy-Item -Recurse $driverDir $gate
}
# pkg.ps1 sinh Repair-CrossDesk-Service.cmd từ mẫu này (chỉ thay build ID) rồi xoá bản sinh ra, nên gate
# quét chính mẫu đó. Ref cũ hơn v1.7.10 không có mẫu.
$repairTemplate = Join-Path $src "apps\desktop\scripts\windows\Repair-CrossDesk-Service.cmd.in"
if (Test-Path -PathType Leaf $repairTemplate) {
  Copy-Item $repairTemplate (Join-Path $gate "Repair-CrossDesk-Service.cmd")
}
# Danh tính của máy build để gate tìm thư mục home và tên tài khoản trong artifact. Tệp chỉ nằm
# trong dist (không commit, không tải lên release) và log không bao giờ in nội dung của nó.
Set-Content -Path (Join-Path $out "build-identity.txt") -Encoding UTF8 `
  -Value @("home=$($env:USERPROFILE)", "account=$($env:USERNAME)")

$signature = Get-AuthenticodeSignature (Join-Path $out $installerName)
Set-Content -Path (Join-Path $out "windows-signing.txt") -Encoding ASCII `
  -Value "authenticode=$($signature.Status)"
$hash = (Get-FileHash -Algorithm SHA256 -Path (Join-Path $out $installerName)).Hash.ToLowerInvariant()
Write-Step "Installer ready: $installerName sha256=$hash authenticode=$($signature.Status)"

# App vừa build phải kết nối được tới signaling server của fork: bắt tay TLS, đăng nhập bằng một ID
# bị từ chối và xin được ID mới (docs/RELEASE.md, mục kiểm kết nối). v1.7.7-6 và v1.7.7-7 qua gate cũ
# trong khi app không kết nối được. Chạy trên một bản sao của gate, để gate vẫn đúng nội dung bộ cài
# khi kiểm build path. Bản sao nằm ngoài thư mục cài đặt, nên mở tạm một rule firewall cho đúng tệp
# đó và luôn xoá rule sau khi chạy. Script này chỉ ghi kết quả vào signaling-windows.json;
# build_windows.sh đọc tệp đó và quyết định có dừng bản phát hành hay không.
Write-Step "Checking the signaling connection of the built app"
$signalingReport = Join-Path $out "signaling-windows.json"
$signalingLog = Join-Path $out "signaling-check.log"
$probeHeader = Join-Path $src "apps\desktop\src\gui\runtime\signaling_check.h"
if (!(Test-Path -PathType Leaf $probeHeader) -or
    !(Select-String -Path $probeHeader -SimpleMatch -Quiet -Pattern 'kSignalingCheckArgument[] = "--signaling-check"')) {
  # Commit cũ (dry-run với --ref) chưa có chế độ kiểm: chạy app sẽ mở GUI thường.
  Write-SignalingSkip $signalingReport "this commit has no --signaling-check mode"
} elseif (!(Test-Elevated)) {
  Write-SignalingSkip $signalingReport "the Windows build account is not elevated; crossdesk.exe requires administrator rights"
} else {
  $probeDir = Join-Path $out "signaling-probe"
  New-Item -ItemType Directory -Force -Path $probeDir | Out-Null
  Get-ChildItem -Path $gate -File | ForEach-Object { Copy-Item $_.FullName $probeDir }
  $probe = Join-Path $probeDir "crossdesk.exe"
  $ruleName = "CrossDeskReleaseSignalingCheck-$Version"
  $ruleAdded = $false
  try {
    if (!(Test-Native netsh @("advfirewall", "firewall", "add", "rule", "name=$ruleName", "dir=in",
        "action=allow", "program=$probe", "enable=yes"))) {
      Write-SignalingSkip $signalingReport "cannot add the temporary firewall rule"
    } else {
      $ruleAdded = $true
      $process = Start-Process -FilePath $probe -ArgumentList @("--signaling-check", "`"$signalingReport`"") `
        -WorkingDirectory $probeDir -NoNewWindow -PassThru `
        -RedirectStandardOutput $signalingLog -RedirectStandardError "$signalingLog.stderr"
      # Giữ handle ngay từ đầu, nếu không PowerShell 5.1 trả ExitCode rỗng sau khi tiến trình thoát.
      $null = $process.Handle
      if ($process.WaitForExit(90000)) {
        Write-Step "Signaling check exit code $($process.ExitCode)"
      } else {
        $process.Kill()
        $process.WaitForExit()
        Write-Step "WARNING: the signaling check did not finish within 90 seconds"
      }
    }
  } catch {
    # Không để lỗi của bước kiểm làm mất bộ cài đã build; báo cáo ghi lại là trượt.
    Write-Step "WARNING: the signaling check failed: $($_.Exception.Message)"
    if (!(Test-Path $signalingReport)) {
      Write-SignalingSkip $signalingReport "the signaling check could not start"
    }
  } finally {
    if ($ruleAdded) {
      Invoke-Native netsh @("advfirewall", "firewall", "delete", "rule", "name=$ruleName") | Out-Null
    }
    Remove-Item -Recurse -Force $probeDir -ErrorAction SilentlyContinue
  }
}

# Hai bản sao của app vừa build nối với nhau qua IP LAN của máy này (docs/VERIFY.md, mục smoke phát
# hành): bên điều khiển phải giải mã đủ khung đúng kích thước của màn hình tổng hợp, host phải nhận đủ
# kịch bản input, và một chuỗi phải đi qua clipboard theo cả hai chiều. Mỗi bản chạy trong hồ sơ kiểm
# thử riêng, không chạm CrossDesk đã cài, service, clipboard hay thiết bị thật. Bước này không thêm,
# sửa hay tắt rule tường lửa nào: script chụp các rule gắn với đúng exe và tiến trình hộp thoại tường
# lửa trước và sau lượt chạy; rule Windows tự sinh cho exe đó bị xoá và lượt chạy hỏng. Script tự dừng
# hai app khi quá hạn; taskkill sau 600 giây là hạn giờ cứng cuối cùng. Kết quả chỉ ghi vào
# release-smoke-windows.json; build_windows.sh đọc tệp đó và quyết định có dừng bản phát hành hay không.
Write-Step "Connecting two isolated copies of the built app (release smoke)"
$smokeReport = Join-Path $out "release-smoke-windows.json"
$smokeLog = Join-Path $out "release-smoke.log"
$smokeScript = Join-Path $src "scripts\verify\release_smoke.py"
$python = Get-Command python -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
if (!(Test-Path -PathType Leaf $smokeScript)) {
  # Commit cũ (dry-run với --ref) chưa có smoke phát hành.
  Write-SmokeFailure $smokeReport "this commit has no release smoke" $true
} elseif (!$python) {
  Write-SmokeFailure $smokeReport "python is not on PATH on the Windows builder" $true
} elseif (!(Test-Elevated)) {
  Write-SmokeFailure $smokeReport "the Windows build account is not elevated; crossdesk.exe requires administrator rights" $true
} else {
  $smokeDir = Join-Path $out "smoke-probe"
  # Log của hai app nằm ngoài out, để không theo bộ cài về máy chạy release.
  $smokeLogs = Join-Path $Root "release-smoke\$Version"
  Remove-Item -Recurse -Force $smokeLogs -ErrorAction SilentlyContinue
  New-Item -ItemType Directory -Force -Path $smokeDir | Out-Null
  Get-ChildItem -Path $gate -File | ForEach-Object { Copy-Item $_.FullName $smokeDir }
  try {
    $smokeArguments = @("-I", "`"$smokeScript`"", "--binary", "`"$(Join-Path $smokeDir 'crossdesk.exe')`"",
      "--version", $Version, "--report", "`"$smokeReport`"", "--out", "`"$smokeLogs`"")
    $process = Start-Process -FilePath $python.Source -ArgumentList $smokeArguments `
      -WorkingDirectory $smokeDir -NoNewWindow -PassThru `
      -RedirectStandardOutput $smokeLog -RedirectStandardError "$smokeLog.stderr"
    # Giữ handle ngay từ đầu, nếu không PowerShell 5.1 trả ExitCode rỗng sau khi tiến trình thoát.
    $null = $process.Handle
    if ($process.WaitForExit(600000)) {
      Write-Step "Release smoke exit code $($process.ExitCode)"
      if (!(Test-Path $smokeReport)) {
        Write-SmokeFailure $smokeReport "the release smoke wrote no report" $false
      }
    } else {
      & taskkill.exe /T /F /PID $process.Id 2>&1 | Out-Null
      $process.WaitForExit()
      Write-SmokeFailure $smokeReport "the release smoke did not finish within 600 seconds" $false
    }
  } catch {
    # Không để lỗi của bước kiểm làm mất bộ cài đã build; báo cáo ghi lại là trượt.
    Write-SmokeFailure $smokeReport "the release smoke could not start: $($_.Exception.Message)" $false
  } finally {
    Remove-Item -Recurse -Force $smokeDir -ErrorAction SilentlyContinue
  }
  if (Test-Path $smokeLog) {
    Get-Content $smokeLog | ForEach-Object { Write-Host $_ }
  }
}
