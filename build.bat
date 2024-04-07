@echo off

PUSHD %CD%

set LEL_DIR=%~dp0
set LEL_SRC_DIR=%LEL_DIR%src

rem Detect compiler

call "%LEL_DIR%\misc\detect_compiler.bat"
if not %ERRORLEVEL% == 0 goto cleanup

if not "%COMPILER%" == "cl" (
	echo ERROR: Unknown compiler "%COMPILER%"
	goto cleanup
)

echo Compiler: %COMPILER%

rem Get custom settings from the environment

if "%APP_NAME%" == "" set APP_NAME=Launcher
if "%ICON_NAME%" == "" set ICON_NAME="Lel.ico"

rem Setup build directory

if not exist build mkdir build
cd build

set BUILD_DIR=%CD%

if not %ERRORLEVEL% == 0 (
	echo ERROR: Failed to create build directory
	goto cleanup
)

del /S /Q %BUILD_DIR%\*.pdb > NUL 2> NUL

rem Set common compiler flags

set CL_FLAGS=/nologo /W4 /TC /GS- /Gs9999999 /Zl /DNO_CRT
set LINKER_FLAGS=/NOIMPLIB /INCREMENTAL:NO /STACK:0x100000,0x100000
set RC_FLAGS=/nologo /DICON_NAME=%ICON_NAME%

rem Check for release or debug build

if /I "%1" == "release" (
	set CL_FLAGS=%CL_FLAGS% /O2iy /DNDEBUG
) else (
	set CL_FLAGS=%CL_FLAGS% /Zi /Od /DDEBUG=1
	set LINKER_FLAGS=%LINKER_FLAGS% /DEBUG:FULL
)

if "%VSCMD_ARG_TGT_ARCH%" == "x64" (
	set LINKER_FLAGS=%LINKER_FLAGS% /SUBSYSTEM:CONSOLE

	if not exist "kernel32.lib" (
		call "%LEL_DIR%\misc\create_implib.bat" x64 "%LEL_DIR%\misc\kernel32.txt"
	)
) else (
	set CL_FLAGS=%CL_FLAGS% /arch:IA32
	set LINKER_FLAGS=%LINKER_FLAGS% /SUBSYSTEM:CONSOLE,5.01

	if not exist "kernel32.lib" (
		call "%LEL_DIR%\misc\create_implib.bat" x86 "%LEL_DIR%\misc\kernel32.txt"
	)
)

rem Create lock file

echo Waiting for PDB > tmp.lock

rem ==================================================================Launcher==================================================================

echo Building %APP_NAME%.exe

rc %RC_FLAGS% /fo "%BUILD_DIR%\Launcher.res.obj" "%LEL_DIR%\misc\launcher_res\launcher.rc"

cl %CL_FLAGS% /Fe:%APP_NAME%.exe "%LEL_SRC_DIR%\launcher_win32.c" /link %LINKER_FLAGS% Launcher.res.obj kernel32.lib

rem ==================================================================Modules==================================================================

if "%NO_TEST_APP%" == "" (
	echo Building app_test.dll

	if "%INIT_CFG_FILE%" == "" (
		set INIT_CFG_FILE="%LEL_DIR%\misc\init_win32.cfg"
	)

	cl %CL_FLAGS% "/Fe:app_test.dll"  "%LEL_SRC_DIR%\app_test.c" /link /DLL %LINKER_FLAGS% /PDB:app_%RANDOM%.pdb
)

if "%NO_RENDERER%" == "" (
	REM echo Building render_d3d11.dll

	REM cl %CL_FLAGS% "/Fe:render_d3d11.dll" "%LEL_SRC_DIR%\render_d3d11.c" /link /DLL %LINKER_FLAGS% kernel32.lib /PDB:render_d3d11_%RANDOM%.pdb

	REM echo Building render_opengl.dll

	REM cl %CL_FLAGS% "/Fe:render_opengl.dll" "%LEL_SRC_DIR%\render_opengl.c" /link /DLL %LINKER_FLAGS% kernel32.lib /PDB:render_opengl_%RANDOM%.pdb

	echo Building render_opengl_1.5.dll

	cl %CL_FLAGS% "/Fe:render_opengl_1.5.dll" "%LEL_SRC_DIR%\render_opengl_1.5_win32.c" /link /DLL %LINKER_FLAGS% kernel32.lib /PDB:render_opengl_%RANDOM%.pdb
)

if not "%INIT_CFG_FILE%" == "" (
	copy %INIT_CFG_FILE% %BUILD_DIR%\init.cfg
)

:cleanup

del /S /Q tmp.lock > NUL 2> NUL
del /S /Q *.obj > NUL 2> NUL
del /S /Q *.ilk > NUL 2> NUL
del /S /Q *.exp > NUL 2> NUL
del /S /Q vc140.pdb > NUL 2> NUL

POPD

exit /B
