@echo off
setlocal EnableExtensions EnableDelayedExpansion

rem -----------------------------------------------------------------------------
rem Interactive build script for this project (Windows .bat)
rem - Choose board pico2w or ws_rp2350b_plus_w
rem - For ws_rp2350b_plus_w choose single-core or dual-core
rem - Always use Ninja generator
rem - Uses separate build directories to avoid generator mismatch
rem -----------------------------------------------------------------------------

set "ROOT=%~dp0"
cd /d "%ROOT%"

echo.
echo ================================
echo   Pico Project Build (Ninja)
echo ================================
echo.
echo Select target board
echo   [1] pico2w
echo   [2] ws_rp2350b_plus_w
echo.

set "SEL="
set /p "SEL=Enter choice (1/2) "
for /f "tokens=1 delims= " %%A in ("%SEL%") do set "SEL=%%A"

if "%SEL%"=="1" (
  set "APP_BOARD=pico2w"
  set "BUILD_DIR=build-pico2w"
  set "WS_DUALCORE=OFF"
) else if "%SEL%"=="2" (
  set "APP_BOARD=ws_rp2350b_plus_w"
  echo.
  echo WS dual-core FreeRTOS SMP
  echo   [1] single-core  WS_DUALCORE=OFF
  echo   [2] dual-core    WS_DUALCORE=ON
  echo.
  set "DSEL="
  set /p "DSEL=Enter choice (1/2) "
  for /f "tokens=1 delims= " %%A in ("!DSEL!") do set "DSEL=%%A"
  set "DSEL1=!DSEL:~0,1!"
  if "!DSEL1!"=="2" (
    set "WS_DUALCORE=ON"
    set "BUILD_DIR=build-ws-dual"
  ) else if "!DSEL1!"=="1" (
    set "WS_DUALCORE=OFF"
    set "BUILD_DIR=build-ws"
  ) else (
    echo Invalid choice.
    exit /b 1
  )
) else (
  echo Invalid choice.
  exit /b 1
)

rem Optional allow override target via first argument
set "TARGET=pico2w_freertos"
if not "%~1"=="" (
  set "TARGET=%~1"
)

echo.
echo Board      %APP_BOARD%
echo Build dir  %BUILD_DIR%
echo Target     %TARGET%
if "%APP_BOARD%"=="ws_rp2350b_plus_w" (
  echo WS_DUALCORE  %WS_DUALCORE%
) else (
  echo WS_DUALCORE  n/a
)
echo.

rem Guard if existing cache is for a different generator, wipe the build dir.
if exist "%BUILD_DIR%\CMakeCache.txt" (
  findstr "CMAKE_GENERATOR" "%BUILD_DIR%\CMakeCache.txt" | findstr "NMake Makefiles" >nul 2>nul
  if "!ERRORLEVEL!"=="0" (
    echo Detected old NMake cache in "%BUILD_DIR%". Cleaning...
    rmdir /s /q "%BUILD_DIR%" >nul 2>nul
  )
)

rem Picotool: pre-clone with direct github.com if missing (avoids broken ghproxy url.insteadOf during CMake FetchContent)
if not exist "%ROOT%third_party\picotool-cache\picotool-src\.git" (
  echo.
  echo Picotool source missing or incomplete - running scripts\fetch_picotool.cmd ...
  call "%ROOT%scripts\fetch_picotool.cmd"
  if errorlevel 1 (
    echo.
    echo Picotool fetch failed. Fix git/network or run scripts\fetch_picotool.cmd manually.
    exit /b 1
  )
  echo.
)

echo Configuring...
cmake -S . -B "%BUILD_DIR%" -G Ninja -DAPP_BOARD=%APP_BOARD% -DCLI_BACKEND=LETTER_SHELL -DCLI_TRANSPORT=USB -DWS_DUALCORE=%WS_DUALCORE%
if not "%ERRORLEVEL%"=="0" (
  echo.
  echo CMake configure failed.
  exit /b 1
)

echo.
echo Building...
cmake --build "%BUILD_DIR%" --target "%TARGET%" -j
if not "%ERRORLEVEL%"=="0" (
  echo.
  echo Build failed.
  exit /b 1
)

echo.
echo Done.
echo Output should be under "%BUILD_DIR%".
endlocal
exit /b 0

