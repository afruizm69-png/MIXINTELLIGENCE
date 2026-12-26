@echo off
REM ============================================================
REM  MIX INTELLIGENCE - compilacion solo para Windows x64
REM  Genera: dist\MIX INTELLIGENCE.exe  +  dist\MIX INTELLIGENCE.vst3
REM  (y el instalador si tienes Inno Setup 6 instalado)
REM  Ejecutar desde la carpeta del proyecto (donde esta CMakeLists.txt)
REM ============================================================
setlocal
cd /d "%~dp0"

where cmake >nul 2>nul
if errorlevel 1 (
  echo [ERROR] No se encuentra CMake. Instalalo desde https://cmake.org o con Visual Studio 2022.
  pause & exit /b 1
)

echo == Configurando (Visual Studio 2022, x64) ==
cmake -B build-win -G "Visual Studio 17 2022" -A x64 -DMI_BUILD_TESTS=OFF
if errorlevel 1 ( pause & exit /b 1 )

echo == Compilando Release ==
cmake --build build-win --config Release --target MixIntelligence_Standalone MixIntelligence_VST3 -- /m
if errorlevel 1 ( pause & exit /b 1 )

set ART=build-win\MixIntelligence_artefacts\Release
if exist dist rmdir /s /q dist
mkdir dist
copy /Y "%ART%\Standalone\MIX INTELLIGENCE.exe" dist\ >nul
xcopy /E /I /Y /Q "%ART%\VST3\MIX INTELLIGENCE.vst3" "dist\MIX INTELLIGENCE.vst3" >nul

set ISCC="%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe"
if exist %ISCC% (
  echo == Creando instalador ==
  %ISCC% installer\MixIntelligence.iss
) else (
  echo (Inno Setup 6 no encontrado: se omite el instalador)
)

echo.
echo Listo. Archivos en la carpeta dist\
pause
