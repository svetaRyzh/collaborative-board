@echo off
setlocal
rem Run in an x64 Visual Studio Developer Command Prompt or use the installed VS.
if not defined OPENSSL_ROOT set "OPENSSL_ROOT=C:\Program Files\PostgreSQL\17"
if not exist "%OPENSSL_ROOT%\include\openssl\evp.h" (
  echo OpenSSL 3 headers missing. Set OPENSSL_ROOT to the x64 SDK.
  exit /b 1
)
where cl >nul 2>&1
if errorlevel 1 (
  call "%ProgramFiles%\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat" -arch=x64
  if errorlevel 1 exit /b 1
)
pushd "%~dp0.."
if not exist build mkdir build
cl /nologo /std:c++17 /EHsc /utf-8 /O2 /I"%OPENSSL_ROOT%\include" client\main.cpp /Fo:build\client.obj /Fe:build\client.exe ws2_32.lib /link /LIBPATH:"%OPENSSL_ROOT%\lib" libcrypto.lib
if errorlevel 1 goto fail
cl /nologo /std:c++17 /EHsc /utf-8 /O2 /I"%OPENSSL_ROOT%\include" server\main.cpp /Fo:build\server.obj /Fe:build\server.exe ws2_32.lib /link /LIBPATH:"%OPENSSL_ROOT%\lib" libcrypto.lib
if errorlevel 1 goto fail
cl /nologo /std:c++17 /EHsc /utf-8 /O2 /I"%OPENSSL_ROOT%\include" tests\test_secure_channel.cpp /Fo:build\test_secure_channel.obj /Fe:build\test_secure_channel.exe ws2_32.lib /link /LIBPATH:"%OPENSSL_ROOT%\lib" libcrypto.lib
if errorlevel 1 goto fail
copy /Y "%OPENSSL_ROOT%\bin\libcrypto-3-x64.dll" build\ >nul
if errorlevel 1 goto fail
build\test_secure_channel.exe
if errorlevel 1 goto fail
popd
exit /b 0
:fail
popd
exit /b 1
