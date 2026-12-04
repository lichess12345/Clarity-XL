@echo off
setlocal EnableExtensions
title Clarity-XL bauen und installieren

:: ---- Als Administrator neu starten (noetig fuer Build Tools + VST3-Ordner) ----
net session >nul 2>&1
if %errorlevel% neq 0 (
  echo Fordere Administrator-Rechte an ...
  powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
  exit /b
)

cd /d "%~dp0"
set "SRC=%~dp0"
set "LOG=%USERPROFILE%\Documents\clarity-build-log.txt"
echo === Clarity-XL Build %date% %time% === > "%LOG%"
echo Protokoll: %LOG%
echo.

:: ---- 1) Visual Studio 2022 Build Tools (C++) ----
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
set "HAVEVS="
if exist "%VSWHERE%" for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "HAVEVS=%%i"
if not defined HAVEVS (
  echo [1/5] Installiere Visual Studio 2022 Build Tools ^(C++^) - mehrere GB, bitte warten ...
  winget install -e --id Microsoft.VisualStudio.2022.BuildTools --accept-source-agreements --accept-package-agreements --override "--quiet --wait --norestart --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended" >> "%LOG%" 2>&1
  if exist "%VSWHERE%" for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "HAVEVS=%%i"
)
if not defined HAVEVS (
  echo FEHLER: Visual Studio Build Tools nicht gefunden. Siehe clarity-build-log.txt
  echo FEHLER: kein VS >> "%LOG%" & pause & exit /b 1
)
echo [1/5] Visual Studio Build Tools: %HAVEVS%
echo VS: %HAVEVS% >> "%LOG%"

:: ---- 2) CMake ----
set "CMAKE="
call :findcmake
if not defined CMAKE (
  echo [2/5] Installiere CMake ...
  winget install -e --id Kitware.CMake --accept-source-agreements --accept-package-agreements >> "%LOG%" 2>&1
  call :findcmake
)
if not defined CMAKE (
  echo FEHLER: CMake fehlt. Siehe Protokoll. & echo FEHLER: kein cmake >> "%LOG%" & pause & exit /b 1
)
echo [2/5] CMake: %CMAKE%
echo CMAKE: %CMAKE% >> "%LOG%"

:: ---- 3) JUCE ----
where git >nul 2>&1 || set "PATH=%PATH%;%ProgramFiles%\Git\cmd"
if not exist "%SRC%JUCE\CMakeLists.txt" (
  echo [3/5] Lade JUCE 8.0.4 ...
  git clone --depth 1 --branch 8.0.4 https://github.com/juce-framework/JUCE.git "%SRC%JUCE" >> "%LOG%" 2>&1
)
if not exist "%SRC%JUCE\CMakeLists.txt" (
  echo FEHLER: JUCE-Download fehlgeschlagen. & echo FEHLER: JUCE >> "%LOG%" & pause & exit /b 1
)
echo [3/5] JUCE ok

:: ---- 4) Bauen ----
echo [4/5] Kompiliere Clarity-XL ^(einige Minuten^) ...
"%CMAKE%" -S "%SRC%." -B "%SRC%build" -G "Visual Studio 17 2022" -A x64 >> "%LOG%" 2>&1
if errorlevel 1 ( echo FEHLER beim Konfigurieren - siehe Protokoll & pause & exit /b 1 )
:: schonend: max. 2 Compiler-Prozesse gleichzeitig (wenig RAM-Last), VST3 zuerst
set "CL=/MP2"
"%CMAKE%" --build "%SRC%build" --config Release --target ClarityXL_VST3 -- /m:1 /v:minimal >> "%LOG%" 2>&1
if errorlevel 1 ( echo FEHLER beim Kompilieren - siehe Protokoll & echo BUILD FAILED >> "%LOG%" & pause & exit /b 1 )
"%CMAKE%" --build "%SRC%build" --config Release --target ClarityXL_Standalone -- /m:1 /v:minimal >> "%LOG%" 2>&1
if errorlevel 1 echo STANDALONE FAILED - VST3 wird trotzdem installiert >> "%LOG%"
echo BUILD OK >> "%LOG%"

:: ---- 5) Installieren ----
:: Bitwig beenden, damit die alte Clarity-XL.vst3 nicht mehr geladen/gesperrt ist
:: (ungespeicherte Aenderungen in Bitwig gehen dabei verloren)
tasklist /FI "IMAGENAME eq Bitwig*" 2>nul | find /I "Bitwig" >nul
if not errorlevel 1 (
  choice /C JN /T 8 /D J /M "Bitwig laeuft - jetzt beenden (ungespeichertes geht verloren)? Automatisch J in 8 s"
  if not errorlevel 2 ( taskkill /F /T /IM "Bitwig*" >> "%LOG%" 2>&1 & timeout /t 2 /nobreak >nul )
)
timeout /t 2 /nobreak >nul
set "VST3SRC=%SRC%build\ClarityXL_artefacts\Release\VST3\Clarity-XL.vst3"
set "VST3DST=%CommonProgramFiles%\VST3\Clarity-XL.vst3"
if not exist "%CommonProgramFiles%\VST3" mkdir "%CommonProgramFiles%\VST3"
if exist "%VST3DST%" rmdir /s /q "%VST3DST%"
xcopy /e /i /y "%VST3SRC%" "%VST3DST%" >> "%LOG%" 2>&1
if exist "%SRC%build\ClarityXL_artefacts\Release\Standalone\Clarity-XL.exe" copy /y "%SRC%build\ClarityXL_artefacts\Release\Standalone\Clarity-XL.exe" "%USERPROFILE%\Desktop\Clarity-XL (Standalone).exe" >> "%LOG%" 2>&1
echo INSTALLED %VST3DST% >> "%LOG%"

echo.
echo [5/5] Fertig!
echo   VST3:       %VST3DST%
echo   Standalone: Desktop\Clarity-XL (Standalone).exe
echo In Bitwig bzw. FL Studio einmal nach neuen Plugins scannen.
echo.
pause
exit /b 0

:findcmake
if exist "%ProgramFiles%\CMake\bin\cmake.exe" set "CMAKE=%ProgramFiles%\CMake\bin\cmake.exe" & goto :eof
if defined HAVEVS if exist "%HAVEVS%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" set "CMAKE=%HAVEVS%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" & goto :eof
for /d %%d in ("%LOCALAPPDATA%\Microsoft\WinGet\Packages\Kitware.CMake*") do for /d %%e in ("%%~d\cmake-*") do if exist "%%~e\bin\cmake.exe" set "CMAKE=%%~e\bin\cmake.exe"
if defined CMAKE goto :eof
for /d %%d in ("%ProgramFiles%\WinGet\Packages\Kitware.CMake*") do for /d %%e in ("%%~d\cmake-*") do if exist "%%~e\bin\cmake.exe" set "CMAKE=%%~e\bin\cmake.exe"
if defined CMAKE goto :eof
for %%x in (cmake.exe) do if not "%%~$PATH:x"=="" set "CMAKE=%%~$PATH:x"
goto :eof
