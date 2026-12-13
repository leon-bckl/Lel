#ifndef LEL_APP_H
#define LEL_APP_H

#include "global.h"

BEGIN_API

typedef struct OsInterface OsInterface;
typedef struct AppInterface AppInterface;
typedef struct InputState InputState;
typedef struct GfxInterface GfxInterface;

ENUM(AppType, u32){
	App_Console,
	App_GUI
};

typedef struct AppStartupInfo{
	AppType         appType;
	usize           memoryBudget; /* The amount of memory the applications takes from the given block (What remains is given to the renderer by the os layer) */
	/* The following are optional and may be ignored by the os layer */
	Str             renderer;
	Str             windowTitle;
	u32             windowWidth;
	u32             windowHeight;
} AppStartupInfo;

typedef struct AppOsInfo{
	const OsInterface* interface;
	char**             args;
	u32                argCount;
	void*              memory;
	usize              memorySize;
} AppOsInfo;

typedef struct AppDisplayInfo{
	u32 width;
	u32 height;
	f32 scaleFactor;
} AppDisplayInfo;

#define APP_STARTUP(name) b32 CALL name(AppInterface* app, const AppOsInfo* osInfo, AppStartupInfo* startupInfo, Str* error)
typedef APP_STARTUP(AppStartup);

#define APP_SHUTDOWN(name) void CALL name(AppInterface* app)
typedef APP_SHUTDOWN(AppShutdown);

#define APP_UPDATE_AND_RENDER(name) void CALL name(AppInterface* app, const InputState* input, const AppDisplayInfo* display, GfxInterface* gfx) /* gfx might be NULL */
typedef APP_UPDATE_AND_RENDER(AppUpdateAndRender);

ENUM(AppEvent, u32){
	AppEvent_GainedFocus,
	AppEvent_LostFocus,
	AppEvent_InputLanguageChanged
};

#define APP_ON_EVENT(name) void CALL name(AppInterface* app, AppEvent event)
typedef APP_ON_EVENT(AppOnEvent);

ENUM(AppState, u32){
	AppState_Running,
	AppState_ExitRequested, /* Exit was requested but state can be set back to running if it is not wanted */
	AppState_ExitForced     /* Not recoverable. App will exit after the current update is finished */
};

ENUM(AppWindowState, u32){
	AppWindow_Normal,
	AppWindow_Maximized,
	AppWindow_Minimized,
	AppWindow_Fullscreen
};

typedef struct AppInterface{
	void*               data;
	AppState            state;
	AppWindowState      windowState;
	b32                 waitEvents;
	b32                 captureCursor;
	b32                 hideCursor;
	i32                 exitCode;

	b32                 wasReloaded; /* Set by the os layer when the code was reloaded */

	Str                 name;    /* Used by the os layer to setup app specific directories */
	AppStartup*         startup;
	AppShutdown*        shutdown;
	/* The following functions are only called for GUI apps, console apps should do everything in startup */
	AppUpdateAndRender* updateAndRender;
	AppOnEvent*         onEvent;
} AppInterface;

#define APP_INTERFACE_INIT(displayName, funcPrefix) \
	EXPORT void CDECL app_interface_init(AppInterface* interface){ \
		interface->name            = STR(displayName); \
		interface->startup         = funcPrefix ## _startup; \
		interface->shutdown        = funcPrefix ## _shutdown; \
		interface->updateAndRender = funcPrefix ## _update_and_render; \
		interface->onEvent         = funcPrefix ## _on_event; \
	}

typedef void CDECL AppInterfaceInit(AppInterface* interface);

END_API

#endif /* LEL_APP_H */
