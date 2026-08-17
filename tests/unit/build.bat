@echo off
rem Host unit-test build script (Windows + MSVC, VS2022 BuildTools required)
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
if errorlevel 1 exit /b 1
cd /d "%~dp0"
set REPO=%~dp0..\..
if not exist build\obj mkdir build\obj
cl /nologo /TC /W3 /utf-8 ^
  test_main.c test_auth.c test_url.c test_json.c test_error.c ^
  shims\esp_random.c mbedtls\md5.c cjson\cJSON.c ^
  "%REPO%\components\subsonic_client\subsonic_auth.c" ^
  "%REPO%\components\subsonic_client\subsonic_json.c" ^
  "%REPO%\components\subsonic_client\subsonic_url.c" ^
  /Ishims /I. /Icjson ^
  /I"%REPO%\components\subsonic_client" ^
  /I"%REPO%\components\subsonic_client\include" ^
  /Fobuild\obj\ /Febuild\unit_tests.exe
if errorlevel 1 exit /b 1
echo Built: %~dp0build\unit_tests.exe
endlocal