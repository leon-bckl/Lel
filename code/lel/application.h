#ifndef LEL_APPLICATION_INCLUDED
#define LEL_APPLICATION_INCLUDED

#include "global.h"

BEGIN_API

struct memory_arena;
struct platform_interface;
struct application_interface;
struct render_interface;
struct input_state;

struct app_platform_info{
	const struct platform_interface* Interface;
	u32                              ArgCount;
	char**                           Args;
	u32                              RendererCount;
	struct string                    Renderers[8]; /* Avilable renderers to let the app chose one if there are multiple */
};

ENUM(application_type, u32){
	App_Console,
	App_GUI
};

struct app_startup_info{
	enum_application_type AppType;
	struct memory_arena*  RendererMemory; /* The app owns this arena but only the renderer should allocate from it */
	/* The following values are optional and might be ignored by the platform layer */
	struct string         WindowTitle;
	u32                   WindowWidth;
	u32                   WindowHeight;
	b32                   MaximizeWindow;
	u32                   RendererIndex; /* Index into app_platform_info::renderers */
};

#define APPLICATION_STARTUP(name) b32 CALL name(struct application_interface* App, const struct app_platform_info* Platform, struct app_startup_info* StartupInfo, struct string* Error)
typedef APPLICATION_STARTUP(application_startup);

#define APPLICATION_SHUTDOWN(name) void CALL name(struct application_interface* App)
typedef APPLICATION_SHUTDOWN(application_shutdown);

#define APPLICATION_UPDATE_AND_RENDER(name) void CALL name(struct application_interface* App, const struct input_state* Input, struct render_interface* Renderer, b32 WasReloaded)
typedef APPLICATION_UPDATE_AND_RENDER(application_update_and_render);

ENUM(application_event, u32){
	AppEvent_GainedFocus,
	AppEvent_LostFocus,
	AppEvent_InputLanguageChanged
};

#define APPLICATION_ON_EVENT(name) void CALL name(struct application_interface* App, enum_application_event Event)
typedef APPLICATION_ON_EVENT(application_on_event);

/* Function that is exported from a dll and initializes all fields of a application_interface struct */

#define INITIALIZE_APPLICATION_INTERFACE(name) void CDECL name(struct application_interface* Interface)
typedef INITIALIZE_APPLICATION_INTERFACE(initialize_application_interface);

ENUM(application_state, u32){
	AppState_Running,
	AppState_ExitRequested,
	AppState_ExitForced
};

struct application_interface{
	void*                          Data;
	enum_application_state         State;
	b32                            WaitEvents;
	i32                            ExitCode;
	application_startup*           Startup;
	application_shutdown*          Shutdown;
	/* The following functions are only called for GUI apps, console apps should do everything in Startup and Shutdown */
	application_update_and_render* UpdateAndRender;
	application_on_event*          OnEvent;
};

END_API

#endif /* LEL_APPLICATION_INCLUDED */
