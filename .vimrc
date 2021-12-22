if has('win32')
	map <silent> <F4> :wa \| :set makeprg=build.bat \| :make! \| :cwindow <CR>
	map <F5> :!build\\Launcher.exe --lel-debug-output <CR>
elseif has('macunix')
	map <silent> <F4> :wa \| :set makeprg=./build.sh \| :make! --testapp \| :cwindow <CR>
	map <F5> :!build/LelTest.app/Contents/MacOS/LelTest --lel-debug-output <CR>
	map <silent> <F6> :wa \| :set makeprg=./build.sh \| :make! --testapp --modules-only \| :cwindow <CR>
endif
