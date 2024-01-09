set wildignore+=**/build/**

if has('win32')
	map <F3> :wa \| :set makeprg=build.bat \| :make! \| :cwindow <CR><CR>
	map <F4> :botright terminal build\\Launcher.exe <CR>
elseif has('macunix')
	map <F3> :wa \| make! -s BUILD_TESTAPP=yes \| :cwindow <CR>
	map <F4> :botright terminal build/Lel.app/Contents/MacOS/Lel --app=test --renderer=opengl_1.5 --console-log<CR>
endif
