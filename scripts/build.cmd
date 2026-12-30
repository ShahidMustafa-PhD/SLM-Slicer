@echo off
rem Usage: scripts\build.cmd [core-tests|debug|release] [clean]
rem   core-tests : core library + unit tests only (no Qt/VTK) - seconds
rem   debug/release : full application
setlocal
set PRESET=%~1
if "%PRESET%"=="" set PRESET=core-tests
set ROOT=%~dp0..
set VCVARS=
for %%E in (Community Professional Enterprise BuildTools) do (
  for %%V in (18 2022 2019) do (
    if exist "C:\Program Files\Microsoft Visual Studio\%%V\%%E\VC\Auxiliary\Build\vcvars64.bat" if not defined VCVARS set "VCVARS=C:\Program Files\Microsoft Visual Studio\%%V\%%E\VC\Auxiliary\Build\vcvars64.bat"
  )
)
if not defined VCVARS ( echo MSVC vcvars64.bat not found. Install the VS C++ workload. & exit /b 1 )
call "%VCVARS%" >nul || exit /b 1
cd /d "%ROOT%"
if /i "%~2"=="clean" rmdir /s /q "build\%PRESET%" 2>nul
if /i "%PRESET%"=="release-install" (
  cmake --preset release
  if errorlevel 1 exit /b 1
  cmake --build --preset release-install
  exit /b
)
cmake --preset %PRESET% || exit /b 1
cmake --build --preset %PRESET% || exit /b 1
if /i "%PRESET%"=="core-tests" ctest --preset core-tests
exit /b %ERRORLEVEL%
