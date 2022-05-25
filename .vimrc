if has('win32')
	set errorformat+=%f\ :\ error\ %m
	map <silent> <F4> :wa \| :set makeprg=build.bat \| :make! \| :cwindow <CR><CR>
	map <F5> :!build\\Launcher.exe <CR>
elseif has('macunix')
	set errorformat+=%f:l:c:\ error:\ %m
	map <silent> <F4> :wa \| :set makeprg=./build.sh \| :make! --testapp \| :cwindow <CR>
	map <F5> :!build/LelTest.app/Contents/MacOS/LelTest <CR>
	map <silent> <F6> :wa \| :set makeprg=./build.sh \| :make! --testapp --modules-only \| :cwindow <CR>
endif
