set wildignore+=**/build/**

if has('win32')
	set makeprg=build.bat
	map <leader>m :wa \| :make! \| :cwindow <CR><CR>
	map <F4> :!.\\build\\Launcher.exe <CR>
elseif has('macunix')
	set makeprg=./build.sh
	map <leader>m :wa \| make! \| :cwindow <CR>
	map <F4> :!./bin/Lel<CR>
endif
