@echo off
rem Baut Vocaluxe-Tools.exe (Visual Studio 2019 C++). "build.bat test" = nur Simulationstest.
call "C:\Program Files (x86)\Microsoft Visual Studio\2019\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "%~dp0"
if not exist "%TEMP%\vmbuild" mkdir "%TEMP%\vmbuild"
if "%1"=="test" (
  cl /nologo /O2 /EHsc /MT /W3 /utf-8 dsp_test.cpp "/Fe%TEMP%\vmbuild\dsp_test.exe" "/Fo%TEMP%\vmbuild\\" && "%TEMP%\vmbuild\dsp_test.exe"
) else (
  cl /nologo /O2 /EHsc /MT /W3 /utf-8 /DUNICODE /D_UNICODE main.cpp "/Fe..\Vocaluxe-Tools\Vocaluxe-Tools.exe" "/Fo%TEMP%\vmbuild\\" /link /SUBSYSTEM:WINDOWS /MANIFEST:EMBED
)
