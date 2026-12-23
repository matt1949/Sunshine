[CmdletBinding()]
param(
    # MSYS2 安装目录
    [string] $Msys2Root = 'C:\msys64',
    # libtailcat.dll 所在目录（远端游玩必需）；留空则打出的包不含该运行时
    [string] $TailcatDir = '',
    # 可选：先用 tools/tailcat/build-native.ps1 构建 Tailcat 运行时
    [string] $TailcatSource = '',
    [string] $GoExe = '',
    # 关闭托盘（去掉静态 Qt，包体积明显更小，但不再有托盘图标）
    [switch] $NoTray,
    # 首次使用时安装 MSYS2 构建依赖
    [switch] $InstallDeps,
    # 只构建不压缩
    [switch] $NoZip
)

$ErrorActionPreference = 'Stop'
$projectRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$shell = Join-Path $Msys2Root 'msys2_shell.cmd'
if (!(Test-Path -LiteralPath $shell)) {
    throw "未找到 $shell。请先安装 MSYS2（https://www.msys2.org/），或用 -Msys2Root 指定安装目录。"
}

if (!(Get-Command npm -ErrorAction SilentlyContinue)) {
    throw '未检测到 Node.js/npm。Web UI 需要 npm 构建，请安装 Node.js LTS 并确保 npm 在 PATH 中。'
}

# 可选：构建 Tailcat 运行时（远端游玩依赖）
if ($TailcatSource -and $GoExe) {
    Write-Host '==> 构建 Tailcat 运行时'
    & (Join-Path $projectRoot 'tools\tailcat\build-native.ps1') `
        -Target Windows -TailcatSource $TailcatSource -Go $GoExe -Msys2 $Msys2Root
    if ($LASTEXITCODE -ne 0) { throw "Tailcat 构建失败（$LASTEXITCODE）" }
    $TailcatDir = Join-Path $projectRoot 'cmake-build-tailcat\windows-amd64'
}

if ($InstallDeps) {
    Write-Host '==> 安装 MSYS2 构建依赖（首次较慢）'
    $packages = @(
        'git', 'ninja', 'pkgconf',
        'mingw-w64-ucrt-x86_64-toolchain',
        'mingw-w64-ucrt-x86_64-cmake',
        'mingw-w64-ucrt-x86_64-boost',
        'mingw-w64-ucrt-x86_64-cppwinrt',
        'mingw-w64-ucrt-x86_64-curl-winssl',
        'mingw-w64-ucrt-x86_64-miniupnpc',
        'mingw-w64-ucrt-x86_64-nlohmann-json',
        'mingw-w64-ucrt-x86_64-onevpl',
        'mingw-w64-ucrt-x86_64-openssl',
        'mingw-w64-ucrt-x86_64-opus',
        'mingw-w64-ucrt-x86_64-qt6-static',
        'mingw-w64-ucrt-x86_64-MinHook'
    ) -join ' '
    & $shell -defterm -here -no-start -ucrt64 -c "pacman -Syu --noconfirm --needed $packages"
    if ($LASTEXITCODE -ne 0) { throw "依赖安装失败（$LASTEXITCODE）" }
}

$unixRoot = $projectRoot.Replace('\', '/')
$tailcatUnix = ''
if ($TailcatDir) {
    if (!(Test-Path -LiteralPath (Join-Path $TailcatDir 'libtailcat.dll'))) {
        throw "$TailcatDir 中没有 libtailcat.dll"
    }
    $tailcatUnix = $TailcatDir.Replace('\', '/')
}

Write-Host '==> 编译轻量版 StarCore'
$envPrefix = ''
if ($NoTray) { $envPrefix += 'SLIM_NO_TRAY=1 ' }
if ($tailcatUnix) { $envPrefix += "SUNSHINE_TAILCAT_DIR='$tailcatUnix' " }
$command = "cd '$unixRoot' && ${envPrefix}bash packaging/windows/build-slim.sh"
& $shell -defterm -here -no-start -ucrt64 -c $command
if ($LASTEXITCODE -ne 0) { throw "构建失败（$LASTEXITCODE）" }

$dist = Join-Path $projectRoot 'dist\StarCore-slim'
if (!(Test-Path -LiteralPath $dist)) { throw "未生成 $dist" }

if (!$NoZip) {
    $version = 'slim'
    try {
        $version = (git -C $projectRoot describe --tags --always 2>$null)
    } catch { }
    if (!$version) { $version = Get-Date -Format 'yyyyMMdd' }

    $zip = Join-Path $projectRoot "dist\StarCore-$version-Windows-x64-slim.zip"
    if (Test-Path -LiteralPath $zip) { Remove-Item -LiteralPath $zip -Force }
    Write-Host "==> 压缩为 $zip"
    Compress-Archive -Path (Join-Path $dist '*') -DestinationPath $zip -CompressionLevel Optimal
    Write-Host "完成：$zip"
} else {
    Write-Host "完成：$dist"
}
