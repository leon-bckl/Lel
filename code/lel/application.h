#ifndef LEL_APPLICATION_INCLUDED
#define LEL_APPLICATION_INCLUDED

#include "global.h"

BEGIN_API

struct platform_interface;
struct application_interface;
struct render_interface;
struct input_state;

struct app_platform_info{
	struct platform_interface* Interface;
	u32                        ArgCount;
	char**                     Args;
	u32                        RendererCount;
	struct string              Renderers[8];
};

ENUM(application_type, u32){
	App_Console,
	App_GUI
};

struct app_startup_info{
	enum_application_type AppType;
	// The following values are optional and might be ignored by the platform layer
	struct string         WindowTitle;
	u32                   WindowWidth;
	u32                   WindowHeight;
	b32                   MaximizeWindow;
	u32                   RendererIndex; // Index into app_platform_info::renderers
};

#define APPLICATION_STARTUP(name) b32 CALL name(struct application_interface* App, const struct app_platform_info* Platform, struct app_startup_info* StartupInfo)
typedef APPLICATION_STARTUP(application_startup);

#define APPLICATION_SHUTDOWN(name) void CALL name(struct application_interface* App)
typedef APPLICATION_SHUTDOWN(application_shutdown);

#define APPLICATION_UPDATE_AND_RENDER(name) void CALL name(struct application_interface* App, struct render_interface* Renderer)
typedef APPLICATION_UPDATE_AND_RENDER(application_update_and_render);

#define APPLICATION_FOCUS_CHANGE(name) void CALL name(struct application_interface* App, b32 Focus)
typedef APPLICATION_FOCUS_CHANGE(application_focus_change);

#define INITIALIZE_APPLICATION_INTERFACE(name) void CDECL name(struct application_interface* Interface)
typedef INITIALIZE_APPLICATION_INTERFACE(initialize_application_interface);

ENUM(application_state, u32){
	AppState_Running,
	AppState_ExitRequested,
	AppState_ExitForced
};

struct application_interface{
	void*                          Data;
	struct input_state*            Input; // The input state the app wants the platform layer to use. Can be NULL
	enum_application_state         State;
	b32                            WaitEvents;
	i32                            ExitCode;
	application_startup*           Startup;
	application_shutdown*          Shutdown;
	// The following functions are only called for GUI apps, console apps should do everything in Startup
	application_update_and_render* UpdateAndRender;
	application_focus_change*      FocusChange;
};

END_API

#endif // LEL_APPLICATION_INCLUDED
