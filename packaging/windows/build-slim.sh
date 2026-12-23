#!/usr/bin/env bash
# 在 MSYS2 UCRT64 环境中构建轻量版 StarCore（Sunshine）Windows 便携包。
# 用法（MSYS2 UCRT64 终端中）：
#   packaging/windows/build-slim.sh
# 可选环境变量：
#   BUILD_DIR            构建目录，默认 build-slim
#   DIST_DIR             暂存目录，默认 dist/StarCore-slim
#   SUNSHINE_TAILCAT_DIR libtailcat.dll 所在目录（远端游玩必需），可传 Windows 路径
#   SLIM_NO_TRAY=1       关闭托盘（去掉静态 Qt 依赖，包体积明显更小）
set -euo pipefail

cd "$(dirname "$0")/../.."

if [[ "${MSYSTEM:-}" != "UCRT64" ]]; then
  echo "请在 MSYS2 UCRT64 环境中运行（开始菜单：MSYS2 UCRT64 Shell）。当前 MSYSTEM=${MSYSTEM:-未设置}" >&2
  exit 1
fi

BUILD_DIR="${BUILD_DIR:-build-slim}"
DIST_DIR="${DIST_DIR:-dist/StarCore}"

# 允许从 PowerShell 传入 Windows 风格路径，并转换为 CMake 可识别的混合路径。
if [[ "${SUNSHINE_TAILCAT_DIR:-}" =~ ^[A-Za-z]: ]]; then
  SUNSHINE_TAILCAT_DIR="$(cygpath -m "$SUNSHINE_TAILCAT_DIR")"
fi

cmake_options=(
  -B "$BUILD_DIR"
  -G Ninja
  -S .
  -DCMAKE_BUILD_TYPE=Release
  -DBUILD_TESTS=OFF
  -DBUILD_DOCS=OFF
  -DBUILD_WERROR=OFF
  -DSUNSHINE_ASSETS_DIR=assets
  -DSUNSHINE_USE_STATIC_QT=ON
  -DCMAKE_PREFIX_PATH="${MINGW_PREFIX}/qt6-static"
)
if [[ "${SLIM_NO_TRAY:-0}" == "1" ]]; then
  cmake_options+=(-DSUNSHINE_ENABLE_TRAY=OFF)
fi
if [[ -n "${SUNSHINE_TAILCAT_DIR:-}" ]]; then
  cmake_options+=("-DSUNSHINE_TAILCAT_DIR=${SUNSHINE_TAILCAT_DIR}")
else
  echo "警告：未提供 SUNSHINE_TAILCAT_DIR，打出的包不包含 libtailcat.dll，远端游玩将不可用。" >&2
fi

# .NET 10 SDK：CI 中 dotnet 不在 msys2 的 PATH 上，这里显式传给 CMake（HIDMaestro 需要）。
if [[ -n "${DOTNET_EXECUTABLE:-}" ]]; then
  if [[ "${DOTNET_EXECUTABLE}" == [A-Za-z]:* ]]; then
    dotnet_exe="${DOTNET_EXECUTABLE//\\//}"
  else
    dotnet_exe="$(cygpath -m "${DOTNET_EXECUTABLE}")"
  fi
  cmake_options+=("-DDOTNET_EXECUTABLE=${dotnet_exe}")
fi

rm -rf "$BUILD_DIR" "$DIST_DIR"

echo "==> 配置"
cmake "${cmake_options[@]}"

echo "==> 编译"
ninja -C "$BUILD_DIR" sunshine sunshinesvc dxgi-info audio-info vddinstall

echo "==> 去除调试符号"
for exe in "$BUILD_DIR/sunshine.exe" "$BUILD_DIR/tools/sunshinesvc.exe" \
           "$BUILD_DIR/tools/dxgi-info.exe" "$BUILD_DIR/tools/audio-info.exe" \
           "$BUILD_DIR/tools/vddinstall.exe"; do
  if [[ -f "$exe" ]]; then
    strip -s "$exe" 2>/dev/null || true
  fi
done

echo "==> 安装全部组件（与原版安装包一致，不做精简）"
# application：sunshine.exe、sunshinesvc、HIDMaestro/USB-IP 助手、运行时 DLL
# assets：Windows 脚本与默认资源
# gamepad：ViGEmBus 安装器（虚拟 X360/DS4 手柄必需）
# autostart / firewall：开机自启与防火墙脚本
# virtual_display：SudoVDA 虚拟显示器驱动
# dxgi / audio：诊断工具
# Unspecified：通用资源与构建好的 Web UI（assets/web）
for component in application assets gamepad autostart firewall virtual_display dxgi audio Unspecified; do
  cmake --install "$BUILD_DIR" --prefix "$DIST_DIR" --component "$component"
done

find "$DIST_DIR" -name "*.pdb" -delete 2>/dev/null || true

echo "==> 完成：$DIST_DIR"
