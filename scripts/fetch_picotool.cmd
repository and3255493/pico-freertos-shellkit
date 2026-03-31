@echo off
setlocal EnableExtensions
rem Populate third_party/picotool-cache/picotool-src: curl zip (progress bar) + tar + git init.
rem PICOTOOL ref 2.2.0 is a Git TAG on upstream, not a branch — refs/heads/2.2.0 returns 404.
rem Use short-form .../archive/2.2.0.zip (GitHub resolves the tag).
rem Uses: git -c url.https://github.com.insteadOf= to bypass global ghproxy url.insteadOf
rem Requires: curl.exe, tar (Windows 10+), git in PATH

set "ROOT=%~dp0.."
set "CACHE=%ROOT%\third_party\picotool-cache"
set "SRC=%CACHE%\picotool-src"
set "ZIP=%CACHE%\picotool-2.2.0-download.zip"
rem Must match SDK Findpicotool PICOTOOL_GIT_BRANCH / PICO_SDK_VERSION_STRING
set "REF=2.2.0"

if not exist "%CACHE%" mkdir "%CACHE%"

if exist "%SRC%\.git" (
  echo [fetch_picotool] OK: "%SRC%" already exists.
  exit /b 0
)

if exist "%SRC%" (
  echo [fetch_picotool] Removing incomplete "%SRC%" ...
  rmdir /s /q "%SRC%"
)

cd /d "%CACHE%"

where curl.exe >nul 2>&1
if errorlevel 1 (
  echo [fetch_picotool] ERROR: curl.exe not found. Use Windows 10+ or add curl to PATH.
  exit /b 1
)

echo [fetch_picotool] Downloading picotool %REF% as zip (HTTP progress below^) ...
echo.

rem 1) Short-form archive URL (works for tag 2.2.0)
set "ZIPURL=https://github.com/raspberrypi/picotool/archive/%REF%.zip"
curl.exe -L -f --progress-bar -o "%ZIP%" "%ZIPURL%"
if not errorlevel 1 goto :gotzip

echo.
echo [fetch_picotool] Trying codeload.github.com ...
rem 2) Explicit tag ref on codeload
set "ZIPURL=https://codeload.github.com/raspberrypi/picotool/zip/refs/tags/%REF%"
curl.exe -L -f --progress-bar -o "%ZIP%" "%ZIPURL%"
if not errorlevel 1 goto :gotzip

echo.
echo [fetch_picotool] Trying archive/refs/tags/ ...
rem 3) Long-form tag path
set "ZIPURL=https://github.com/raspberrypi/picotool/archive/refs/tags/%REF%.zip"
curl.exe -L -f --progress-bar -o "%ZIP%" "%ZIPURL%"
if not errorlevel 1 goto :gotzip

echo [fetch_picotool] ERROR: could not download picotool zip. Check network and GitHub access.
exit /b 1

:gotzip
echo.
echo [fetch_picotool] Extracting archive ...
tar -xf "%ZIP%"
if errorlevel 1 (
  echo [fetch_picotool] ERROR: tar extract failed.
  del /f /q "%ZIP%" 2>nul
  exit /b 1
)
del /f /q "%ZIP%"

if not exist "picotool-%REF%" (
  echo [fetch_picotool] ERROR: expected folder picotool-%REF% not found after extract.
  exit /b 1
)
if exist "%SRC%" rmdir /s /q "%SRC%"
move "picotool-%REF%" "picotool-src"
if errorlevel 1 (
  echo [fetch_picotool] ERROR: could not move extracted folder to picotool-src.
  exit /b 1
)

cd /d "%SRC%"
echo [fetch_picotool] Creating local git repo (for SDK / CMake^) ...

git init
if errorlevel 1 goto :fail

git config user.email build@local
git config user.name build

git add -A
git commit -m "picotool bootstrap from GitHub zip %REF%"
if errorlevel 1 (
  echo [fetch_picotool] ERROR: git commit failed.
  exit /b 1
)

git branch -M %REF%
git -c url.https://github.com.insteadOf= remote add origin https://github.com/raspberrypi/picotool.git
if errorlevel 1 (
  echo [fetch_picotool] ERROR: git remote add failed.
  exit /b 1
)

git -c url.https://github.com.insteadOf= submodule update --init --recursive
if errorlevel 1 (
  echo [fetch_picotool] WARNING: submodule update reported an error; you may need to run it manually if build fails.
)

echo [fetch_picotool] Done.
exit /b 0

:fail
echo [fetch_picotool] FAILED. Fix git/network or remove git global url.insteadOf for ghproxy:
echo   git config --global --list ^| findstr ghproxy
echo   git config --global --unset-all url.https://ghproxy.com/https://github.com.insteadOf
exit /b 1
