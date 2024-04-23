#ifndef LEL_APPLICATION_INCLUDED
#define LEL_APPLICATION_INCLUDED

#include "global.h"

BEGIN_API

struct os_interface;
struct application_interface;
struct input_state;
struct render_interface;

ENUM(application_type, u32){
	App_Console,
	App_GUI
};

struct app_startup_info{
	enum_application_type AppType;
	usize                 MemoryBudget; /* The amount of memory the applications takes from the given block (What remains is given to the renderer by the os layer) */
	/* The following are optional and may be ignored by the os layer */
	struct string         Renderer;
	struct string         WindowTitle;
	u32                   WindowWidth;
	u32                   WindowHeight;
};

struct app_os_info{
	const struct os_interface* Interface;
	char**                     Args;
	u32                        ArgCount;
	void*                      Memory;
	usize                      MemorySize;
};

struct app_display_info{
	u32 Width;
	u32 Height;
	f32 ScaleFactor;
};

#define APPLICATION_STARTUP(name) b32 CALL name(struct application_interface* App, const struct app_os_info* OsInfo, struct app_startup_info* StartupInfo, struct string* Error)
typedef APPLICATION_STARTUP(application_startup);

#define APPLICATION_SHUTDOWN(name) void CALL name(struct application_interface* App)
typedef APPLICATION_SHUTDOWN(application_shutdown);

#define APPLICATION_UPDATE_AND_RENDER(name) void CALL name(struct application_interface* App, const struct input_state* Input, const struct app_display_info* Display, struct render_interface* Renderer) /* Renderer might be NULL */
typedef APPLICATION_UPDATE_AND_RENDER(application_update_and_render);

ENUM(application_event, u32){
	AppEvent_GainedFocus,
	AppEvent_LostFocus,
	AppEvent_InputLanguageChanged
};

#define APPLICATION_ON_EVENT(name) void CALL name(struct application_interface* App, enum_application_event Event)
typedef APPLICATION_ON_EVENT(application_on_event);

ENUM(application_state, u32){
	AppState_Running,
	AppState_ExitRequested, /* Exit was requested but state can be set back to running if it is not wanted */
	AppState_ExitForced     /* Not recoverable. App will exit after the current update is finished */
};

ENUM(application_window_state, u32){
	AppWindow_Normal,
	AppWindow_Maximized,
	AppWindow_Minimized,
	AppWindow_Fullscreen
};

struct application_interface{
	void*                          Data;
	enum_application_state         State;
	enum_application_window_state  WindowState;
	b32                            WaitEvents;
	b32                            CaptureCursor;
	b32                            HideCursor;
	i32                            ExitCode;

	b32                            WasReloaded; /* Set by the os layer when the code was reloaded */

	struct string                  AppName; /* Used by the os layer to setup app specific directories */
	application_startup*           Startup;
	application_shutdown*          Shutdown;
	/* The following functions are only called for GUI apps, console apps should do everything in Startup */
	application_update_and_render* UpdateAndRender;
	application_on_event*          OnEvent;
};

#define INITIALIZE_APPLICATION_INTERFACE(name, funcPrefix) \
	EXPORT void CDECL InitializeApplicationInterface(struct application_interface* Interface){ \
		Interface->AppName         = STR(name); \
		Interface->Startup         = funcPrefix ## Startup; \
		Interface->Shutdown        = funcPrefix ## Shutdown; \
		Interface->UpdateAndRender = funcPrefix ## UpdateAndRender; \
		Interface->OnEvent         = funcPrefix ## OnEvent; \
	}

typedef void CDECL initialize_application_interface(struct application_interface* Interface);

END_API

#endif /* LEL_APPLICATION_INCLUDED */
