@echo off

PUSHD %CD%

set LEL_DIR=%~dp0
set CODE_DIR=%LEL_DIR%\code

rem Detect compiler

call "%~dp0\misc\detect_compiler.bat"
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
set MODULE_DIR=%BUILD_DIR%\Modules

if not exist %MODULE_DIR% mkdir %MODULE_DIR%

if not %ERRORLEVEL% == 0 (
	echo ERROR: Failed to create build directory
	goto cleanup
)

del /S /Q %BUILD_DIR%\*.pdb > NUL 2> NUL
del /S /Q %MODULE_DIR%\*.pdb > NUL 2> NUL

rem Set common compiler flags

set CL_FLAGS=/nologo /W4 /TC
set LINKER_FLAGS=/NOIMPLIB /INCREMENTAL:NO /SUBSYSTEM:CONSOLE
set RC_FLAGS=/nologo /DICON_NAME=%ICON_NAME%

rem Check for release or debug build

if /I "%1" == "release" (
	set CL_FLAGS=%CL_FLAGS% /O2iy /DNDEBUG
) else (
	set CL_FLAGS=%CL_FLAGS% /Zi /Od /DDEBUG=1
	set LINKER_FLAGS=%LINKER_FLAGS% /DEBUG:FULL
)

if "%VSCMD_ARG_TGT_ARCH%" == "x64" (
	set CL_FLAGS=%CL_FLAGS% /GS- /Gs9999999 /DNO_CRT
	set LINKER_FLAGS=%LINKER_FLAGS% /NODEFAULTLIB /STACK:0x100000,0x100000

	rem Create import library for kernel32

	if not exist "kernel32.lib" lib "/DEF:%LEL_DIR%\misc\kernel32.def" "/OUT:%BUILD_DIR%\kernel32.lib" /MACHINE:x64
) else (
	set CL_FLAGS=%CL_FLAGS% /MT
)

rem Create lock file

echo Waiting for PDB > tmp.lock

rem ==================================================================Launcher==================================================================

echo Building %APP_NAME%.exe

rc %RC_FLAGS% /fo "%BUILD_DIR%\Launcher.res.obj" "%LEL_DIR%\misc\launcher_res\launcher.rc"

cl %CL_FLAGS% /Fe:%APP_NAME%.exe "%CODE_DIR%\launcher_win32.c" /link %LINKER_FLAGS% Launcher.res.obj kernel32.lib

rem ==================================================================Modules==================================================================

if "%NO_TEST_APP%" == "" (
	echo Building app.dll

	cl %CL_FLAGS% "/Fe:%MODULE_DIR%\app.dll"  "%CODE_DIR%\app_test.c" /link /DLL %LINKER_FLAGS% /PDB:%MODULE_DIR%\app_%RANDOM%.pdb
)

if "%NO_RENDERER%" == "" (
	echo Building LelGfx.dll

	cl %CL_FLAGS% "/Fe:%MODULE_DIR%\render_lelgfx.dll" "%CODE_DIR%\render_lelgfx_win32.c" /link /DLL %LINKER_FLAGS% /PDB:%MODULE_DIR%\render_lelgfx_%RANDOM%.pdb

	echo Building render_d3d11.dll

	cl %CL_FLAGS% "/Fe:%MODULE_DIR%\render_d3d11.dll" "%CODE_DIR%\render_d3d11.c" /link /DLL %LINKER_FLAGS% kernel32.lib /PDB:%MODULE_DIR%\render_d3d11_%RANDOM%.pdb

	echo Building render_opengl.dll

	cl %CL_FLAGS% "/Fe:%MODULE_DIR%\render_opengl.dll" "%CODE_DIR%\render_opengl.c" /link /DLL %LINKER_FLAGS% kernel32.lib /PDB:%MODULE_DIR%\render_opengl_%RANDOM%.pdb
)

:cleanup

del /S /Q tmp.lock > NUL 2> NUL
del /S /Q *.obj > NUL 2> NUL
del /S /Q *.ilk > NUL 2> NUL
del /S /Q *.exp > NUL 2> NUL
del /S /Q vc140.pdb > NUL 2> NUL

POPD

exit /B
