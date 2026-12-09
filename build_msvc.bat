@echo off
setlocal
REM MSVC build. Kept separate from build.bat so the existing MinGW/g++ recipe
REM stays intact and can be restored once g++ is available again.
set "ROOT=%~dp0"
set "VCVARS="
if exist "%VS180COMNTOOLS%..\..\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%VS180COMNTOOLS%..\..\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS (
  for /f "delims=" %%I in ('where vcvars64.bat 2^>nul') do set "VCVARS=%%I"
)
if not defined VCVARS (
  for /f "usebackq tokens=* delims=" %%I in (`"C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe" -products * -format value -property installationPath 2^>nul`) do (
    if exist "%%I\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%%I\VC\Auxiliary\Build\vcvars64.bat"
  )
)
if not defined VCVARS (
  echo vcvars64.bat was not found. Install the Visual C++ build tools.
  exit /b 1
)
call "%VCVARS%" >nul
if errorlevel 1 (
  echo vcvars64.bat failed.
  exit /b 1
)
if not exist "%ROOT%build" mkdir "%ROOT%build"

REM /DNOMINMAX: windows.h defines min/max macros that break std::min/std::max.
REM /MT everywhere: static runtime, same as the MinGW recipe's -static. Mixing
REM /MT engines with an /MD main.cpp trips LNK2038.
set "CFLAGS=/nologo /EHsc /O2 /std:c++20 /DNOMINMAX /MT /DUNICODE /D_UNICODE /I"%ROOT%engine\include""

cl %CFLAGS% /c "%ROOT%engine\src\Process.cpp" /Fo:"%ROOT%build\Process.obj" || exit /b 1
cl %CFLAGS% /c "%ROOT%engine\src\Devices.cpp" /Fo:"%ROOT%build\Devices.obj" || exit /b 1
cl %CFLAGS% /c "%ROOT%engine\src\Engine.cpp" /Fo:"%ROOT%build\Engine.obj" || exit /b 1
cl %CFLAGS% /c "%ROOT%engine\src\VstHost.cpp" /Fo:"%ROOT%build\VstHost.obj" || exit /b 1

cl %CFLAGS% "%ROOT%app\src\selftest.cpp" "%ROOT%app\src\testsupport.cpp" "%ROOT%app\src\test_gain.cpp" "%ROOT%app\src\test_engine.cpp" "%ROOT%app\src\test_uimath.cpp" "%ROOT%app\src\test_meter.cpp" "%ROOT%app\src\test_startup.cpp" "%ROOT%app\src\startup_sync.cpp" "%ROOT%app\src\test_cable_watchdog.cpp" "%ROOT%build\Process.obj" "%ROOT%build\Devices.obj" "%ROOT%build\Engine.obj" "%ROOT%build\VstHost.obj" /Fe:"%ROOT%build\anymix_test.exe" ole32.lib uuid.lib winmm.lib avrt.lib user32.lib

REM The cable watchdog decision needs no audio device and no COM, so it gets its
REM own entry point as well: it must be runnable on its own.
cl %CFLAGS% "%ROOT%app\src\test_cable_watchdog.cpp" /Fe:"%ROOT%build\cable_watchdog_test.exe"
if errorlevel 1 exit /b 1

rc /nologo /fo "%ROOT%build\AnyMix.res" "%ROOT%app\AnyMix.rc" || exit /b 1
REM wWinMain + /subsystem:windows need the unicode CRT entry point.
cl %CFLAGS% "%ROOT%app\src\main.cpp" "%ROOT%app\src\startup_sync.cpp" "%ROOT%build\Process.obj" "%ROOT%build\Devices.obj" "%ROOT%build\Engine.obj" "%ROOT%build\VstHost.obj" "%ROOT%build\AnyMix.res" /Fe:"%ROOT%build\AnyMix.next.exe" /link /subsystem:windows /entry:wWinMainCRTStartup ole32.lib uuid.lib winmm.lib mfreadwrite.lib mfplat.lib mfuuid.lib avrt.lib comctl32.lib comdlg32.lib oleaut32.lib shell32.lib user32.lib gdi32.lib gdiplus.lib d2d1.lib dwrite.lib dwmapi.lib advapi32.lib
if errorlevel 1 exit /b 1
move /y "%ROOT%build\AnyMix.next.exe" "%ROOT%build\AnyMix.exe" >nul
if errorlevel 1 (
  if exist "%ROOT%build\AnyMix.old.exe" del /f /q "%ROOT%build\AnyMix.old.exe"
  ren "%ROOT%build\AnyMix.exe" AnyMix.old.exe
  move /y "%ROOT%build\AnyMix.next.exe" "%ROOT%build\AnyMix.exe" >nul || exit /b 1
  del /f /q "%ROOT%build\AnyMix.old.exe" 2>nul
)

cl %CFLAGS% /LD "%ROOT%asio\src\AsioInsert.cpp" /Fe:"%ROOT%build\AnyMixInsertASIO.next.dll" ole32.lib uuid.lib winmm.lib avrt.lib user32.lib advapi32.lib /link /DEF:"%ROOT%asio\src\AnyMixInsertASIO.def"
if errorlevel 1 exit /b 1
move /y "%ROOT%build\AnyMixInsertASIO.next.dll" "%ROOT%build\AnyMixInsertASIO.dll" >nul
if errorlevel 1 (
  del /f /q "%ROOT%build\AnyMixInsertASIO.next.dll" 2>nul
  echo ASIO DLL is in use. The previous DLL was left in place.
)
echo Build ok (MSVC)
exit /b 0