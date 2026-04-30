#ifndef LEL_APPLICATION_H
#define LEL_APPLICATION_H

#include "global.h"

BEGIN_API

typedef struct OsInterface OsInterface;
typedef struct ApplicationInterface ApplicationInterface;
typedef struct InputState InputState;
typedef struct RenderInterface RenderInterface;

ENUM(ApplicationType, u32){
	App_Console,
	App_GUI
};

typedef struct AppStartupInfo{
	ApplicationType appType;
	usize           memoryBudget; /* The amount of memory the applications takes from the given block (What remains is given to the renderer by the os layer) */
	/* The following are optional and may be ignored by the os layer */
	String          renderer;
	String          windowTitle;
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

#define APPLICATION_STARTUP(name) b32 CALL name(ApplicationInterface* app, const AppOsInfo* osInfo, AppStartupInfo* startupInfo, String* error)
typedef APPLICATION_STARTUP(ApplicationStartup);

#define APPLICATION_SHUTDOWN(name) void CALL name(ApplicationInterface* app)
typedef APPLICATION_SHUTDOWN(ApplicationShutdown);

#define APPLICATION_UPDATE_AND_RENDER(name) void CALL name(ApplicationInterface* app, const InputState* input, const AppDisplayInfo* display, RenderInterface* renderer) /* Renderer might be NULL */
typedef APPLICATION_UPDATE_AND_RENDER(ApplicationUpdateAndRender);

ENUM(ApplicationEvent, u32){
	AppEvent_GainedFocus,
	AppEvent_LostFocus,
	AppEvent_InputLanguageChanged
};

#define APPLICATION_ON_EVENT(name) void CALL name(ApplicationInterface* app, ApplicationEvent event)
typedef APPLICATION_ON_EVENT(ApplicationOnEvent);

ENUM(ApplicationState, u32){
	AppState_Running,
	AppState_ExitRequested, /* Exit was requested but state can be set back to running if it is not wanted */
	AppState_ExitForced     /* Not recoverable. App will exit after the current update is finished */
};

ENUM(ApplicationWindowState, u32){
	AppWindow_Normal,
	AppWindow_Maximized,
	AppWindow_Minimized,
	AppWindow_Fullscreen
};

typedef struct ApplicationInterface{
	void*                    data;
	ApplicationState         state;
	ApplicationWindowState   windowState;
	b32                      waitEvents;
	b32                      captureCursor;
	b32                      hideCursor;
	i32                      exitCode;

	b32                      wasReloaded; /* Set by the os layer when the code was reloaded */

	String                   appName; /* Used by the os layer to setup app specific directories */
	ApplicationStartup*      startup;
	ApplicationShutdown*     shutdown;
	/* The following functions are only called for GUI apps, console apps should do everything in startup */
	ApplicationUpdateAndRender* updateAndRender;
	ApplicationOnEvent*      onEvent;
} ApplicationInterface;

#define INITIALIZE_APPLICATION_INTERFACE(name, funcPrefix) \
	EXPORT void CDECL InitializeApplicationInterface(ApplicationInterface* interface){ \
		interface->appName         = STR(name); \
		interface->startup         = funcPrefix ## Startup; \
		interface->shutdown        = funcPrefix ## Shutdown; \
		interface->updateAndRender = funcPrefix ## UpdateAndRender; \
		interface->onEvent         = funcPrefix ## OnEvent; \
	}

typedef void CDECL InitializeApplicationInterfaceFn(ApplicationInterface* interface);

END_API

#endif /* LEL_APPLICATION_H */
