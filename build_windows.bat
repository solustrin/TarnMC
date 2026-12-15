@echo off
setlocal
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"
if errorlevel 1 exit /b 1

powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\embed_ui.ps1"
if errorlevel 1 exit /b 1

if not exist "%~dp0build" mkdir "%~dp0build"

rc /nologo /fo "%~dp0build\tarn.res" "%~dp0icons\tarn.rc"
if errorlevel 1 exit /b 1

cl /nologo /O2 /MT /c /Fo"%~dp0build\miniz.obj" "%~dp0third_party\miniz.c"
if errorlevel 1 exit /b 1

cl /nologo /std:c++20 /EHsc /O2 /MT /DUNICODE /D_UNICODE /DNOMINMAX /DWIN32_LEAN_AND_MEAN ^
  /I"%~dp0third_party" /I"%~dp0third_party\webview" /I"%~dp0third_party\webview2\include" ^
  /Fo"%~dp0build\\" /Fe"%~dp0build\tarn.exe" ^
  "%~dp0src\main.cpp" ^
  "%~dp0src\platform.cpp" ^
  "%~dp0src\storage.cpp" ^
  "%~dp0src\tunnel.cpp" ^
  "%~dp0src\java.cpp" ^
  "%~dp0src\loaders.cpp" ^
  "%~dp0src\accounts.cpp" ^
  "%~dp0src\skins.cpp" ^
  "%~dp0src\minecraft.cpp" ^
  "%~dp0src\modrinth.cpp" ^
  "%~dp0src\servers.cpp" ^
  "%~dp0build\miniz.obj" ^
  "%~dp0build\tarn.res" ^
  "%~dp0third_party\webview2\lib\x64\WebView2LoaderStatic.lib" ^
  winhttp.lib ws2_32.lib bcrypt.lib comdlg32.lib shell32.lib ole32.lib oleaut32.lib dwmapi.lib gdiplus.lib advapi32.lib user32.lib gdi32.lib shlwapi.lib version.lib ^
  /link /SUBSYSTEM:WINDOWS

if errorlevel 1 exit /b 1
echo Build succeeded: %~dp0build\tarn.exe
