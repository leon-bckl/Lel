set wildignore+=**/build/**

if has('win32')
	map <silent> <F4> :wa \| :set makeprg=build.bat \| :make! \| :cwindow <CR><CR>
	map <F5> :!build\\Launcher.exe <CR>
elseif has('macunix')
	map <silent> <F4> :wa \| :make! \| :cwindow <CR>
	map <F5> :!build/Lel.app/Contents/MacOS/Lel <CR>
endif
