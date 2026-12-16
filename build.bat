@echo off
setlocal

if not defined BUILD_DIR set BUILD_DIR=.build

cd /D "%~dp0"

if /I "%~1" == "clean" (
	if exist "%BUILD_DIR%\" (
		echo Removing %BUILD_DIR% directory...
		rmdir /S /Q "%BUILD_DIR%" || exit /B 1
	)

	exit /B 0
)

if not exist build\build.h (
	echo build\build.h not found. Make sure the submodule is checked out: git submodule update --init
	exit /B 1
)

where /Q cl || (
	echo Failed to detect the Visual Studio environment. Please run this inside of a developer command prompt!
	exit /B 1
)

if not exist "%BUILD_DIR%\build.exe" (
	if not exist "%BUILD_DIR%\" mkdir "%BUILD_DIR%" || exit /B 1
	cl /nologo build.c /Fe"%BUILD_DIR%\build.exe" /Fo"%BUILD_DIR%\build.obj" || exit /B 1
)

"%BUILD_DIR%\build.exe" -b "%BUILD_DIR%" %*
exit /B %ERRORLEVEL%
