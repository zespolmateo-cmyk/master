@echo off
setlocal EnableDelayedExpansion
title Mateo Mastering Procesor - build
cd /d "%~dp0"

rem ==== ustawienia ====
set JUCE_TAG=8.0.4
set PLUGIN_NAME=Mateo Mastering Procesor

echo.
echo  ===== MATEO MASTERING PROCESOR - build VST3 (Windows x64) =====
echo.

rem ---- git ----
where git >nul 2>nul
if errorlevel 1 (
    echo [BLAD] Nie znaleziono git. Zainstaluj: https://git-scm.com/download/win
    goto :fail
)

rem ---- cmake (z PATH albo z Visual Studio) ----
set "CMAKE=cmake"
where cmake >nul 2>nul
if errorlevel 1 (
    set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
    if not exist "!VSWHERE!" (
        echo [BLAD] Nie znaleziono Visual Studio. Zainstaluj Visual Studio z "Desktop development with C++".
        goto :fail
    )
    for /f "usebackq tokens=*" %%i in (`"!VSWHERE!" -latest -products * -property installationPath`) do set "VSPATH=%%i"
    set "CMAKE=!VSPATH!\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
    if not exist "!CMAKE!" (
        echo [BLAD] Nie znaleziono CMake. Doinstaluj w Visual Studio Installer skladnik "C++ CMake tools for Windows".
        goto :fail
    )
)
echo CMake: !CMAKE!

rem ---- JUCE ----
if not exist "JUCE\CMakeLists.txt" (
    echo Pobieranie JUCE %JUCE_TAG% ...
    git clone --depth 1 --branch %JUCE_TAG% https://github.com/juce-framework/JUCE.git JUCE
    if errorlevel 1 goto :fail
)

rem ---- konfiguracja i kompilacja ----
"!CMAKE!" -S . -B build -A x64
if errorlevel 1 goto :fail

"!CMAKE!" --build build --config Release --parallel
if errorlevel 1 goto :fail

rem ---- kopiowanie wyniku ----
set "OUT=build\MateoMastering_artefacts\Release\VST3\%PLUGIN_NAME%.vst3"
if not exist "%OUT%" (
    echo [BLAD] Nie znaleziono "%OUT%"
    goto :fail
)
if exist "dist\%PLUGIN_NAME%.vst3" rmdir /s /q "dist\%PLUGIN_NAME%.vst3"
xcopy /E /I /Y /Q "%OUT%" "dist\%PLUGIN_NAME%.vst3" >nul

echo.
echo  GOTOWE:  %CD%\dist\%PLUGIN_NAME%.vst3
echo.

rem ---- opcjonalna instalacja:  build.bat install  (uruchom jako administrator) ----
if /i "%~1"=="install" (
    set "DEST=%CommonProgramFiles%\VST3"
    if exist "!DEST!\%PLUGIN_NAME%.vst3" rmdir /s /q "!DEST!\%PLUGIN_NAME%.vst3"
    xcopy /E /I /Y /Q "dist\%PLUGIN_NAME%.vst3" "!DEST!\%PLUGIN_NAME%.vst3" >nul
    if errorlevel 1 (
        echo [UWAGA] Nie udalo sie skopiowac do !DEST! - uruchom build.bat jako administrator.
    ) else (
        echo  Zainstalowano w: !DEST!\%PLUGIN_NAME%.vst3
    )
) else (
    echo  Skopiuj folder do: C:\Program Files\Common Files\VST3
    echo  albo uruchom jako administrator:  build.bat install
)
echo.
pause
exit /b 0

:fail
echo.
echo  Kompilacja nie powiodla sie - sprawdz komunikaty powyzej.
pause
exit /b 1
