@echo off
chcp 65001 >nul
setlocal EnableExtensions

cd /d "%~dp0"

title 启用 Picotool / 生成 UF2

echo.
echo ============================================================
echo  为何之前没有 .uf2？
echo  若 CMake 使用了 -DPICO_NO_PICOTOOL=1，会关闭 picotool，
echo  SDK 将不会生成 UF2（仍可有 .elf / .hex / .bin）。
echo  本脚本会改为启用 picotool，并清理失败的 picotool 缓存后重新配置。
echo ============================================================
echo.

REM 合并系统与用户 PATH（新开终端后一般不需要）
for /f "tokens=2*" %%A in ('reg query "HKLM\SYSTEM\CurrentControlSet\Control\Session Manager\Environment" /v Path 2^>nul') do set "_SYS_PATH=%%B"
for /f "tokens=2*" %%A in ('reg query "HKCU\Environment" /v Path 2^>nul') do set "_USR_PATH=%%B"
set "PATH=%_SYS_PATH%;%_USR_PATH%;%PATH%"

where cmake >nul 2>&1
if errorlevel 1 (
    echo [错误] 找不到 cmake，请先运行 setup_build_env.bat 并重新打开终端。
    exit /b 1
)

if not exist "build\CMakeCache.txt" (
    echo [错误] 未找到 build\CMakeCache.txt，请先在本目录执行过一次 cmake 配置。
    echo 示例: cmake -S . -B build -G Ninja -DPICO_NO_PICOTOOL=1
    exit /b 1
)

echo [1/4] 清理旧的 picotool 下载/构建目录（若存在）...
if exist "build\_deps\picotool-src" rd /s /q "build\_deps\picotool-src"
if exist "build\_deps\picotool-build" rd /s /q "build\_deps\picotool-build"
if exist "build\_deps\picotool-subbuild" rd /s /q "build\_deps\picotool-subbuild"

echo [2/4] 使用「空 Git 全局配置」运行 cmake，避免 url.insteadOf 把 GitHub 重写到 ghproxy 导致超时...
set "GIT_CONFIG_GLOBAL=%TEMP%\pico2w_git_global_nil"
set "GIT_CONFIG_SYSTEM=%TEMP%\pico2w_git_system_nil"
type nul > "%GIT_CONFIG_GLOBAL%"
type nul > "%GIT_CONFIG_SYSTEM%"

echo [3/4] 重新配置：关闭 PICO_NO_PICOTOOL，从 GitHub 拉取并编译 picotool（首次较慢）...
cmake -S . -B build -G Ninja -DPICO_NO_PICOTOOL=OFF
set "CMAKE_RC=%ERRORLEVEL%"

REM 恢复 Git 环境变量，避免影响本终端后续命令
set "GIT_CONFIG_GLOBAL="
set "GIT_CONFIG_SYSTEM="

if not "%CMAKE_RC%"=="0" (
    echo.
    echo [错误] cmake 配置失败。若仍提示无法 clone picotool：
    echo   1. 检查网络/VPN，或用手机热点试一次
    echo   2. 执行: git config --global --list   查找 insteadOf / ghproxy
    echo   3. 按需删除错误的全局重写，例如:
    echo      git config --global --unset-all url.https://github.com.insteadof
    echo      （具体键名以 git config --list 为准）
    exit /b 1
)

echo [4/4] 编译工程（会编 picotool 再链接固件）...
cmake --build build
if errorlevel 1 exit /b 1

echo.
echo 完成。若成功，build 目录下应出现 pico2w_freertos.uf2
echo.
pause
exit /b 0
