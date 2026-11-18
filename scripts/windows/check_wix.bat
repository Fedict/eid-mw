@echo off
rem check-wix.bat - checks that WiX and its extensions are installed
rem Usage:  check-wix.bat            (check only)
rem         check-wix.bat /install   (also install anything missing)
setlocal EnableDelayedExpansion

rem === Settings ===
set "WIX_VERSION=6.0.2"
set "EXTENSIONS=WixToolset.UI.wixext WixToolset.Util.wixext"

set "AUTO_INSTALL=0"
if /i "%~1"=="/install" set "AUTO_INSTALL=1"
set "PROBLEMS=0"

rem Global .NET tools are installed here; make sure it's on the PATH
set "PATH=%PATH%;%USERPROFILE%\.dotnet\tools"

rem === .NET ===
where dotnet >nul 2>&1 || (
    echo [MISSING] .NET SDK - get it from https://dot.net
    exit /b 1
)

rem === wix ===
set "WIX_FOUND="
for /f "tokens=1 delims=+" %%v in ('wix --version 2^>nul') do set "WIX_FOUND=%%v"

if "!WIX_FOUND!"=="%WIX_VERSION%" (
    echo [OK]      wix %WIX_VERSION%
) else (
    if defined WIX_FOUND (
        echo [WRONG]   wix !WIX_FOUND! found, need %WIX_VERSION%
    ) else (
        echo [MISSING] wix %WIX_VERSION%
    )
    if "%AUTO_INSTALL%"=="1" (
        dotnet tool uninstall --global wix >nul 2>&1
        dotnet tool install --global wix --version %WIX_VERSION% || set "PROBLEMS=1"
    ) else (
        set "PROBLEMS=1"
    )
)

rem === Extensions ===
for %%E in (%EXTENSIONS%) do (
    wix extension list -g 2>nul | findstr /i /l /c:"%%E" | findstr /l /c:"%WIX_VERSION%" | findstr /v /i "damaged" >nul
    if errorlevel 1 (
        echo [MISSING] %%E %WIX_VERSION%
        if "%AUTO_INSTALL%"=="1" (
            wix extension add -g %%E/%WIX_VERSION% || set "PROBLEMS=1"
        ) else (
            set "PROBLEMS=1"
        )
    ) else (
        echo [OK]      %%E %WIX_VERSION%
    )
)

echo.
if "%PROBLEMS%"=="1" (
    echo Something is missing. Run "%~nx0 /install" to fix it.
    exit /b 1
)
echo WiX %WIX_VERSION% and all extensions are installed.
exit /b 0
