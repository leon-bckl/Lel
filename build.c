#include "build/build.h"

#define INSTALL_DIR "bin"

#ifdef OS_MACOS
	#define MODULE_INSTALL_DIR INSTALL_DIR "/Modules"
#else
	#define MODULE_INSTALL_DIR INSTALL_DIR
#endif

begin_project(Lel) {
	Target launcher;
	Target appTest;
	Target opengl15;

	include_paths("src");
	install_directory(INSTALL_DIR);

	#ifdef COMPILER_MSVC
		compile_flags("/W4, /GS-, /Gs9999999, /Zl");
		defines("NO_CRT");
		link_flags("/INCREMENTAL:NO, /STACK:0x100000,0x100000");
		link_libraries("kernel32.lib");

		#ifdef ARCH_X86
			compile_flags("/arch:IA32");
			link_flags("/SUBSYSTEM:CONSOLE,5.01");
		#else
			link_flags("/SUBSYSTEM:CONSOLE");
		#endif
	#else
		compile_flags(
			"-Wall, -Wextra, -pedantic,"
			"-Wfloat-conversion, -Wimplicit-float-conversion,"
			"-Wint-conversion, -Wimplicit-int-conversion, -Wsign-conversion,"
			"-fvisibility=hidden"
		);

		if(config() == Debug)
		{
			compile_flags("-fno-omit-frame-pointer, -fsanitize=undefined, -fsanitize=address");
			link_flags("-fsanitize=undefined, -fsanitize=address");
		}
	#endif

	#ifdef OS_MACOS
		compile_flags("-fobjc-arc");

		if(config() != Debug)
		{
			/* Universal binary */
			compile_flags("-arch x86_64, -arch arm64");
			link_flags("-arch x86_64, -arch arm64");
		}
	#endif

	/*
	 * Launcher
	 */

	#ifdef OS_MACOS
	{
		Target lel = static_library("lel_lib");

		target_sources(lel, "src/lel", "mem.c, str.c, os.c, input.c");

		launcher = executable("Lel");
		target_sources(launcher, "src", "main_macos.m");
		target_link_libraries(launcher, lel);
		target_link_flags(launcher, "-framework Cocoa, -framework Carbon, -framework GameController");

		copy_file("misc/init_macos.cfg", INSTALL_DIR "/init.cfg");
	}
	#elif defined(OS_WINDOWS)
		/* main_win32.c includes the lel sources it needs */
		launcher = executable("Launcher");
		target_sources(launcher, NONE, "src/main_win32.c, misc/launcher_res/launcher.rc");

		copy_file("misc/init_win32.cfg", INSTALL_DIR "/init.cfg");
	#else
		#error "Unsupported platform"
	#endif

	(void)launcher;

	/*
	 * Modules
	 */

	appTest = shared_library("app_test");
	target_sources(appTest, "src", "app_test.c");
	target_install_directory(appTest, MODULE_INSTALL_DIR);

	opengl15 = shared_library("render_opengl_1.5");
	target_install_directory(opengl15, MODULE_INSTALL_DIR);

	#ifdef OS_MACOS
	{
		Target metal = shared_library("render_metal");

		target_sources(metal, "src", "render_metal.m");
		target_link_flags(metal, "-framework AppKit, -framework Metal, -framework QuartzCore");
		target_install_directory(metal, MODULE_INSTALL_DIR);

		target_sources(opengl15, "src", "render_opengl_1.5_macos.m");
		target_link_flags(opengl15, "-framework AppKit");
	}
	#else
		target_sources(opengl15, "src", "render_opengl_1.5_win32.c");
	#endif
} end_project
