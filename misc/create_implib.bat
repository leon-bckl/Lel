rem This is used to create import libraries for dlls based on a txt file containing the symbols
rem For x64 only a list of the symbol names is needed. For x86 there must be the stack size of the parameters as part of the symbol name (e.g. ExitProcess@4)
rem It is assumed that all functions use __stdcall on x86 as the intended use is to create import libraries for windows system libraries.
rem The first argument is either x64 or x86 and the second one is the text file containing the symbols.

@echo off

if "%2" == "" (
	echo ERROR: Expected symbol list file as the second argument
	exit 1
)

set INPUT_FILE=%2
set BASE_NAME=%2

for %%F in ("%BASE_NAME%") do (
  set BASE_NAME=%%~nF
)

if "%1" == "x64" (
	echo EXPORTS>%BASE_NAME%.def

	setlocal enabledelayedexpansion
	for /f "usebackq delims=" %%a in (%INPUT_FILE%) do (
		set "line=%%a"
		for /f "tokens=1 delims=@" %%b in ("!line!") do (
			echo %%b>>%BASE_NAME%.def
		)
	)
	endlocal

	lib "/DEF:%BASE_NAME%.def" "/OUT:%BASE_NAME%.lib" /MACHINE:x64
) else if "%1" == "x86" (
	echo .686>%BASE_NAME%.asm
	echo .model flat>>%BASE_NAME%.asm
	echo .code>>%BASE_NAME%.asm

	echo EXPORTS>%BASE_NAME%.def

	setlocal enabledelayedexpansion
	for /f "usebackq delims=" %%a in (%INPUT_FILE%) do (
		echo _%%a proc>>%BASE_NAME%.asm
		echo _%%a endp>>%BASE_NAME%.asm

		set "line=%%a"
		for /f "tokens=1 delims=@" %%b in ("!line!") do (
			echo %%b>>%BASE_NAME%.def
		)
	)
	endlocal

	echo end flat>>%BASE_NAME%.asm

	ml /c /Cp %BASE_NAME%.asm
	link /DLL /NOENTRY /MACHINE:x86 /DEF:%BASE_NAME%.def %BASE_NAME%.obj
	del %BASE_NAME%.def
	del %BASE_NAME%.asm
	del %BASE_NAME%.obj
	del %BASE_NAME%.exp
	del %BASE_NAME%.dll
) else (
	echo ERROR: Expected "x64" or "x86" as the first argument
	exit 1
)
