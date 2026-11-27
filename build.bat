@echo off
rem ---------------------------------------------------------------------
rem  build.bat - Build imgproc.exe and test_runner.exe with MSVC (cl.exe)
rem  Usage:  build.bat          build both programs
rem          build.bat test     build and run the unit tests
rem          build.bat clean    remove build outputs
rem  If cl.exe is not on PATH, the Visual Studio C++ build tools are
rem  located automatically with vswhere.
rem ---------------------------------------------------------------------
setlocal
set "PROJECT=%~dp0"
cd /d "%PROJECT%"
if /i "%~1"=="clean" goto clean
rem vcvars64.bat fails when the current folder contains non-ASCII characters,
rem so the Visual Studio environment is set up from %TEMP% first.
cd /d "%TEMP%"

where cl >nul 2>nul
if not errorlevel 1 goto have_cl

set "IMGPROC_VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%IMGPROC_VSWHERE%" goto no_cl
for /f "usebackq tokens=*" %%i in (`call "%IMGPROC_VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "IMGPROC_VS=%%i"
if not defined IMGPROC_VS goto no_cl
set "PATH=%PATH%;%ProgramFiles(x86)%\Microsoft Visual Studio\Installer"
call "%IMGPROC_VS%\VC\Auxiliary\Build\vcvars64.bat" >nul
where cl >nul 2>nul
if errorlevel 1 goto no_cl

:have_cl
cd /d "%PROJECT%"
set MODULES=src\util.c src\image.c src\image_io.c src\transform.c src\intensity.c src\filter.c src\edge.c src\lbp.c src\noise.c src\metrics.c src\history.c src\ops.c src\session.c src\script.c src\samples.c src\experiment.c src\viewer.c src\ui.c
set CFLAGS=/nologo /std:c11 /W4 /WX /O2 /D_CRT_SECURE_NO_WARNINGS /Isrc

if not exist build\app mkdir build\app
if not exist build\test mkdir build\test

echo Building imgproc.exe ...
cl %CFLAGS% %MODULES% src\main.c /Fobuild\app\ /Fe:imgproc.exe user32.lib gdi32.lib
if errorlevel 1 exit /b 1

echo Building test_runner.exe ...
cl %CFLAGS% %MODULES% tests\test_main.c /Fobuild\test\ /Fe:test_runner.exe user32.lib gdi32.lib
if errorlevel 1 exit /b 1

echo Build OK.
if /i "%~1"=="test" (
    .\test_runner.exe --md docs\TEST_RESULTS.md
    exit /b %errorlevel%
)
exit /b 0

:clean
if exist build rmdir /s /q build
if exist imgproc.exe del imgproc.exe
if exist test_runner.exe del test_runner.exe
echo Cleaned.
exit /b 0

:no_cl
echo error: cl.exe (MSVC) was not found. Install "Visual Studio Build Tools" with the
echo        C++ workload, run this from a "Developer Command Prompt", or build with
echo        MinGW/gcc using the Makefile (make).
exit /b 1
