@echo off

where /Q cl
if %ERRORLEVEL% == 0 exit /B

if "%ARCH%" == "" (
	set ARCH=x64
)
set VC_DIR=C:\Program Files\Microsoft Visual Studio\2022\Professional\VC
if exist "%VC_DIR%" (
	call "%VC_DIR%\Auxiliary\Build\vcvarsall.bat" %ARCH%
	goto end_vs_setup
)
set VC_DIR=C:\Program Files\Microsoft Visual Studio\2022\Community\VC
if exist "%VC_DIR%" (
	call "%VC_DIR%\Auxiliary\Build\vcvarsall.bat" %ARCH%
	goto end_vs_setup
)
set VC_DIR=C:\Program Files (x86)\Microsoft Visual Studio\2019\Professional\VC
if exist "%VC_DIR%" (
	call "%VC_DIR%\Auxiliary\Build\vcvarsall.bat" %ARCH%
	goto end_vs_setup
)
set VC_DIR=C:\Program Files (x86)\Microsoft Visual Studio\2019\Community\VC
if exist "%VC_DIR%" (
	call "%VC_DIR%\Auxiliary\Build\vcvarsall.bat" %ARCH%
	goto end_vs_setup
)
set VC_DIR=C:\Program Files (x86)\Microsoft Visual Studio\2017\Professional\VC
if exist "%VC_DIR%" (
	call "%VC_DIR%\Auxiliary\Build\vcvarsall.bat" %ARCH%
	goto end_vs_setup
)
set VC_DIR=C:\Program Files (x86)\Microsoft Visual Studio\2017\Community\VC
if exist "%VC_DIR%" (
	call "%VC_DIR%\Auxiliary\Build\vcvarsall.bat" %ARCH%
	goto end_vs_setup
)
set VC_DIR=C:\Program Files (x86)\Microsoft Visual Studio 14.0\VC
if exist "%VC_DIR%" (
	call "%VC_DIR%\vcvarsall.bat" %ARCH%
	goto end_vs_setup
)

echo ERROR: Could not locate vcvarsall.bat
exit /B 1

:end_vs_setup
