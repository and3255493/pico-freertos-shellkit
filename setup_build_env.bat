@echo off
chcp 65001 >nul
setlocal EnableExtensions

title Pico2W 编译环境安装

echo.
echo ========================================
echo  Pico2W / Pico SDK  Windows 编译依赖安装
echo  使用 winget 安装: CMake, Ninja, ARM GCC, MinGW (主机 g++)
echo ========================================
echo.

where winget >nul 2>&1
if errorlevel 1 (
    echo [错误] 未找到 winget。请先安装「应用安装程序」或更新 Windows 10/11。
    echo 详见: https://learn.microsoft.com/windows/package-manager/winget/
    exit /b 1
)

echo [信息] 将依次安装/升级下列组件（已安装则跳过或升级）:
echo   - Kitware.CMake
echo   - Ninja-build.Ninja
echo   - Arm.GnuArmEmbeddedToolchain
echo   - BrechtSanders.WinLibs.POSIX.UCRT  ^(本机 g++/gcc，用于 pioasm 等^)
echo.
echo 若弹出 UAC 或安装向导，请按提示完成。
echo.

set "WINGET_OPTS=--accept-package-agreements --accept-source-agreements"

call :InstallOne "Kitware.CMake"
call :InstallOne "Ninja-build.Ninja"
call :InstallOne "Arm.GnuArmEmbeddedToolchain"
call :InstallOne "BrechtSanders.WinLibs.POSIX.UCRT"

echo.
echo ========================================
echo  依赖安装步骤已执行完毕
echo ========================================
echo.
echo 请【关闭并重新打开】终端（或注销/重启），以便 PATH 生效。
echo 验证命令:
echo   cmake --version
echo   ninja --version
echo   arm-none-eabi-gcc --version
echo   g++ --version
echo.
echo 若 arm-none-eabi-gcc 仍找不到，请检查:
echo   "C:\Program Files (x86)\Arm GNU Toolchain arm-none-eabi\...\bin"
echo 是否已加入用户或系统 PATH。
echo.
echo 项目配置与编译示例 ^(在项目根目录执行^):
echo   cmake -S . -B build -G Ninja -DPICO_NO_PICOTOOL=1
echo   cmake --build build
echo.
echo 说明: 若 Git 访问 GitHub 超时，可暂时使用 -DPICO_NO_PICOTOOL=1 ^(无 .uf2，仍有 .elf/.hex^)。
echo.
pause
goto :EOF

:InstallOne
set "PKG=%~1"
echo ----------------------------------------
echo 正在处理: %PKG%
echo ----------------------------------------
winget install -e --id "%PKG%" %WINGET_OPTS%
if errorlevel 1 (
    echo [警告] winget 返回非零，可能已安装、需管理员或网络问题。请查看上方输出。
)
exit /b 0
