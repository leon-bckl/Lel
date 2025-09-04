set wildignore+=**/build/**

if has('win32')
	set makeprg=build.bat
	map <leader>m :wa \| :make! \| :cwindow <CR><CR>
	map <F3> :wa \| :make! \| :cwindow <CR><CR>
	map <F4> :!.\\build\\Launcher.exe <CR>
elseif has('macunix')
	map <leader>m :wa \| make! -s BUILD_TESTAPP=yes \| :cwindow <CR>
	map <F3> :wa \| make! -s BUILD_TESTAPP=yes \| :cwindow <CR>
	map <F4> :!./build/Lel.app/Contents/MacOS/Lel --app=test --renderer=opengl_1.5<CR>
endif
