@echo off
setlocal EnableExtensions
rem Builds PatternSeeker and installs it into the active Geode profile.
if defined VSINSTALL goto have_vs
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto no_vs
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -prerelease -products * -property installationPath`) do set "VSINSTALL=%%i"
goto have_vs

:no_vs
echo Visual Studio C++ build tools were not found. Install the Desktop development with C++ workload,
echo or set VSINSTALL to your Visual Studio installation directory.
exit /b 1

:have_vs
if not defined VSINSTALL (
    echo Visual Studio C++ build tools were not found. Install the Desktop development with C++ workload.
    exit /b 1
)
if not exist "%VSINSTALL%\VC\Auxiliary\Build\vcvars64.bat" (
    echo Could not find the Visual Studio C++ build environment.
    exit /b 1
)
call "%VSINSTALL%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
cd /d "%~dp0.."
rem Use the already-fetched bindings checkout so a build does not need network access.
if not defined GEODE_BINDINGS_REPO_PATH if exist "build\_deps\bindings-src\.git" (
    for %%i in ("build\_deps\bindings-src") do set "GEODE_BINDINGS_REPO_PATH=%%~fi"
)
geode build --ninja %*
exit /b %errorlevel%
