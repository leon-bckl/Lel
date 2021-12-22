@echo off

if "%COMPILER%" == "" (
	where /Q cl
	if not !ERRORLEVEL! == 0 call %~dp0locate_cl.bat

	if not !ERRORLEVEL! == 0 (
		set COMPILER=cl
	) else (
		set COMPILER=gcc
	)
)

where /Q "%COMPILER%"
if not %ERRORLEVEL% == 0 (
	echo ERROR: Unable to detect compatible compiler
	exit /B 1
)

if %COMPILER% == cl (
	set RC=rc
) else (
	set RC=windres
)

where /Q %RC%
if not %ERRORLEVEL% == 0 (
	echo ERROR: Unable to detect resource compiler "%RC%"
	exit /B 1
)
