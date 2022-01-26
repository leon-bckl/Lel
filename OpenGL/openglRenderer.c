#include "../platform.h"
#include "../memory.h"
#include "../render.h"
#include "opengl.h"

struct ALIGN_TYPE(8) opengl_handle{
	u32 Id;
	u32 Revision;
};

STATIC_ASSERT(sizeof(struct opengl_handle) == sizeof(render_handle), OpenGLHandleSize);
STATIC_ASSERT(ALIGNOF(struct opengl_handle) == ALIGNOF(render_handle), RenderHandleAlignment);

#define OPENGL_HANDLE(renderHandle) ((struct opengl_handle*)&(renderHandle))
#define RENDER_HANDLE(oglhandle) (*(render_handle*)&(oglhandle))

static void IncrementHandleRevision(struct opengl_handle* Handle){
	++Handle->Revision;

	if(Handle->Revision == 0) // Revision must not be zero since that is the default value for invalid handles
		++Handle->Revision;
}

// Index buffer

struct opengl_index_buffer{
	struct opengl_handle Handle;
	u32                     Revision;
	GLuint                  EBO;
	GLsizeiptr              Size;
	GLenum                  Type;
};


// Vertex buffer

struct opengl_vertex_buffer{
	struct opengl_handle Handle;
	u32                     Revision;
	GLuint                  VBO;
	GLsizeiptr              Size;
	GLsizei                 Stride;
};

// VAO

struct opengl_vertex_array{
	struct opengl_handle Handle;
	GLuint                  VAO;
};

// OpenGL

#undef USER32_FUNCS
#define USER32_FUNCS \
	WIN32_FUNC(GetDC, HDC, (HWND hWnd)) \
	WIN32_FUNC(GetWindowRect, BOOL, (HWND, RECT*))

#undef GDI32_FUNCS
#define GDI32_FUNCS \
	WIN32_FUNC(ChoosePixelFormat, int, (HDC hdc, const PIXELFORMATDESCRIPTOR* ppfd)) \
	WIN32_FUNC(SetPixelFormat, BOOL, (HDC hdc, int format, const PIXELFORMATDESCRIPTOR* ppfd)) \
	WIN32_FUNC(SwapBuffers, BOOL, (HDC hdc))

#define MAX_CACHED_INDEX_BUFFERS 256
#define MAX_CACHED_VERTEX_BUFFERS 256
#define MAX_CACHED_VERTEX_ARRAYS 32

struct opengl{
	const struct platform_interface* Platform;
	HWND                             Window;
	HDC                              DeviceContext;
	HGLRC                            OpenGLContext;

	struct opengl_index_buffer       IndexBuffers[MAX_CACHED_INDEX_BUFFERS];
	u32                              FreeIndexBuffers[MAX_CACHED_INDEX_BUFFERS];
	u32                              FirstFreeIndexBuffer;
	u32                              NextFreeIndexBuffer;
	struct opengl_index_buffer*      CurrentIndexBuffer;

	struct opengl_vertex_buffer      VertexBuffers[MAX_CACHED_VERTEX_BUFFERS];
	u32                              FreeVertexBuffers[MAX_CACHED_VERTEX_BUFFERS];
	u32                              FirstFreeVertexBuffer;
	u32                              NextFreeVertexBuffer;

	struct opengl_vertex_array       VertexArrays[MAX_CACHED_VERTEX_ARRAYS];
	u32                              FreeVertexArrays[MAX_CACHED_VERTEX_ARRAYS];
	u32                              FirstFreeVertexArray;
	u32                              NextFreeVertexArray;
	struct opengl_vertex_array*      CurrentVertexArray;

	// user32

#define WIN32_FUNC(name, ret, args) ret(WINAPI*name)args;
	USER32_FUNCS
#undef WIN32_FUNC

	// gdi32

	HMODULE                          Gdi32Dll;

#define WIN32_FUNC(name, ret, args) ret(WINAPI*name)args;
	GDI32_FUNCS
#undef WIN32_FUNC

	// opengl32

	HMODULE                          OpenGL32Dll;
#define WGL_FUNC(name, ret, args) ret(OPENGL_CALL*wgl ## name)args;
	WGL_BASE_FUNCS
#undef WGL_FUNC

#define GL_FUNC(name, ret, args) ret(OPENGL_CALL*gl ## name)args;
	GL_BASE_FUNCS
	GL_FUNCS
#undef GL_FUNC
};

/*
 * Index buffer implementation
 */

static void FreeCachedIndexBuffer(struct opengl* OpenGL, struct opengl_index_buffer* IndexBuffer){
	ASSERT(OpenGL->FirstFreeIndexBuffer > 0);

	// Free OpenGL index buffer
	OpenGL->glDeleteBuffers(1, &IndexBuffer->EBO);
	// Add id to free list
	OpenGL->FreeIndexBuffers[--OpenGL->FirstFreeIndexBuffer] = IndexBuffer->Handle.Id;

	struct opengl_handle Handle = IndexBuffer->Handle;

	// Invalidate handle by incrementing the revision
	IncrementHandleRevision(&Handle);
	// Zero everything except handle
	memset(IndexBuffer, 0, sizeof(struct opengl_index_buffer));
	IndexBuffer->Handle = Handle;
}

static struct opengl_index_buffer* GetCachedIndexBuffer(struct opengl* OpenGL, struct index_buffer* IndexBuffer){
	struct opengl_handle* Handle = OPENGL_HANDLE(IndexBuffer->Handle);
	struct opengl_index_buffer* OpenGLIndexBuffer = &OpenGL->IndexBuffers[Handle->Id];

	if(OpenGLIndexBuffer->Handle.Revision != Handle->Revision || OpenGLIndexBuffer->Revision != IndexBuffer->Revision){
		if(OpenGLIndexBuffer->Handle.Revision != Handle->Revision){ // The existing handle is not valid, so get a new index buffer
			if(OpenGL->FirstFreeIndexBuffer == MAX_CACHED_INDEX_BUFFERS){
				if(OpenGL->NextFreeIndexBuffer >= MAX_CACHED_INDEX_BUFFERS)
					OpenGL->NextFreeIndexBuffer = 0;

				FreeCachedIndexBuffer(OpenGL, &OpenGL->IndexBuffers[OpenGL->NextFreeIndexBuffer++]);
			}

			ASSERT(OpenGL->FirstFreeIndexBuffer < MAX_CACHED_INDEX_BUFFERS);

			OpenGLIndexBuffer = &OpenGL->IndexBuffers[OpenGL->FreeIndexBuffers[OpenGL->FirstFreeIndexBuffer++]];
			IncrementHandleRevision(&OpenGLIndexBuffer->Handle);
			*Handle = OpenGLIndexBuffer->Handle;
		}

		// Only free old buffer and allocate new one if the old one is not big enough
		if(!OpenGLIndexBuffer->EBO || IndexBuffer->Size > (mem_size)OpenGLIndexBuffer->Size){
			if(OpenGLIndexBuffer->EBO){
				OpenGL->glDeleteBuffers(1, &OpenGLIndexBuffer->EBO);
				OpenGLIndexBuffer->EBO = GL_NONE;
			}

			OpenGL->glCreateBuffers(1, &OpenGLIndexBuffer->EBO);
			OpenGL->glNamedBufferStorage(OpenGLIndexBuffer->EBO, IndexBuffer->Size, NULL, GL_MAP_WRITE_BIT | (IndexBuffer->Storage == RenderStorage_Dynamic ? GL_DYNAMIC_STORAGE_BIT : 0));

			void* BufferDest = OpenGL->glMapNamedBufferRange(OpenGLIndexBuffer->EBO, 0, IndexBuffer->Size, GL_MAP_WRITE_BIT);

			ASSERT(BufferDest);

			IndexBuffer->GetData(IndexBuffer, BufferDest);
			OpenGL->glUnmapNamedBuffer(OpenGLIndexBuffer->EBO);
		}

		// Update buffer description

		OpenGLIndexBuffer->Size = IndexBuffer->Size;

		switch(IndexBuffer->Type){
		case IndexBuffer_U16:
			OpenGLIndexBuffer->Type = GL_UNSIGNED_SHORT;
			break;
		case IndexBuffer_U32:
			OpenGLIndexBuffer->Type = GL_UNSIGNED_INT;
			break;
		default:
			ASSERT(!"Invalid index buffer type");
		}

		OpenGLIndexBuffer->Revision = IndexBuffer->Revision;
	}

	return OpenGLIndexBuffer;
}

/*
 * Vertex buffer implementation
 */

static void FreeCachedVertexBuffer(struct opengl* OpenGL, struct opengl_vertex_buffer* VertexBuffer){
	ASSERT(OpenGL->FirstFreeVertexBuffer > 0);

	// Free OpenGL vertex buffer
	OpenGL->glDeleteBuffers(1, &VertexBuffer->VBO);
	// Add id to free list
	OpenGL->FreeVertexBuffers[--OpenGL->FirstFreeVertexBuffer] = VertexBuffer->Handle.Id;

	struct opengl_handle Handle = VertexBuffer->Handle;

	// Invalidate handle by incrementing the revision
	IncrementHandleRevision(&Handle);
	// Zero everything except handle
	memset(VertexBuffer, 0, sizeof(struct opengl_vertex_buffer));
	VertexBuffer->Handle = Handle;
}

static struct opengl_vertex_buffer* GetCachedVertexBuffer(struct opengl* OpenGL, struct vertex_buffer* VertexBuffer){
	struct opengl_handle* Handle = OPENGL_HANDLE(VertexBuffer->Handle);
	struct opengl_vertex_buffer* OpenGLVertexBuffer = &OpenGL->VertexBuffers[Handle->Id];

	if(OpenGLVertexBuffer->Handle.Revision != Handle->Revision || OpenGLVertexBuffer->Revision != VertexBuffer->Revision){
		if(OpenGLVertexBuffer->Handle.Revision != Handle->Revision){ // The existing handle is not valid, so get a new vertex buffer
			if(OpenGL->FirstFreeVertexBuffer == MAX_CACHED_VERTEX_BUFFERS){
				if(OpenGL->NextFreeVertexBuffer >= MAX_CACHED_VERTEX_BUFFERS)
					OpenGL->NextFreeVertexBuffer = 0;

				FreeCachedVertexBuffer(OpenGL, &OpenGL->VertexBuffers[OpenGL->NextFreeVertexBuffer++]);
			}

			ASSERT(OpenGL->FirstFreeVertexBuffer < MAX_CACHED_VERTEX_BUFFERS);

			OpenGLVertexBuffer = &OpenGL->VertexBuffers[OpenGL->FreeVertexBuffers[OpenGL->FirstFreeVertexBuffer++]];
			IncrementHandleRevision(&OpenGLVertexBuffer->Handle);
			*Handle = OpenGLVertexBuffer->Handle;
		}

		// Only free old buffer and allocate new one if the old one is not big enough
		if(!OpenGLVertexBuffer->VBO || VertexBuffer->Size > (mem_size)OpenGLVertexBuffer->Size){
			if(OpenGLVertexBuffer->VBO){
				OpenGL->glDeleteBuffers(1, &OpenGLVertexBuffer->VBO);
				OpenGLVertexBuffer->VBO = GL_NONE;
			}

			OpenGL->glCreateBuffers(1, &OpenGLVertexBuffer->VBO);
			OpenGL->glNamedBufferStorage(OpenGLVertexBuffer->VBO, VertexBuffer->Size, NULL, GL_MAP_WRITE_BIT | (VertexBuffer->Storage == RenderStorage_Dynamic ? GL_DYNAMIC_STORAGE_BIT : 0));

			void* BufferDest = OpenGL->glMapNamedBufferRange(OpenGLVertexBuffer->VBO, 0, VertexBuffer->Size, GL_MAP_WRITE_BIT);

			ASSERT(BufferDest);

			VertexBuffer->GetData(VertexBuffer, BufferDest);
			OpenGL->glUnmapNamedBuffer(OpenGLVertexBuffer->VBO);
		}

		// Update buffer description

		OpenGLVertexBuffer->Size = VertexBuffer->Size;
		OpenGLVertexBuffer->Stride = VertexBuffer->Stride;
		OpenGLVertexBuffer->Revision = VertexBuffer->Revision;
	}

	return OpenGLVertexBuffer;
}

/*
 * VAO implementation
 */

static void FreeCachedVertexArray(struct opengl* OpenGL, struct opengl_vertex_array* VertexArray){
	ASSERT(OpenGL->FirstFreeVertexArray > 0);

	// Free OpenGL VAO
	OpenGL->glDeleteVertexArrays(1, &VertexArray->VAO);
	// Add id to free list
	OpenGL->FreeVertexArrays[--OpenGL->FirstFreeVertexArray] = VertexArray->Handle.Id;

	struct opengl_handle Handle = VertexArray->Handle;

	// Invalidate handle by incrementing revision
	IncrementHandleRevision(&Handle);
	// Zero everything except handle
	ZeroMemory(VertexArray, sizeof(struct opengl_vertex_array));
}

static struct opengl_vertex_array* GetCachedVertexArray(struct opengl* OpenGL, struct vertex_buffer_desc* VertexBufferDesc){
	struct opengl_handle* Handle = OPENGL_HANDLE(VertexBufferDesc->Handle);
	struct opengl_vertex_array* VertexArray = &OpenGL->VertexArrays[Handle->Id];

	ASSERT(VertexBufferDesc->BufferCount <= MAX_VERTEX_BUFFERS);
	ASSERT(VertexBufferDesc->ComponentCount <= MAX_VERTEX_COMPONENTS);
	ASSERT(VertexBufferDesc->ComponentCount > 0);

	if(VertexArray->Handle.Revision != Handle->Revision){
		if(OpenGL->FirstFreeVertexArray == MAX_CACHED_VERTEX_ARRAYS){
			if(OpenGL->NextFreeVertexArray >= MAX_CACHED_VERTEX_ARRAYS)
				OpenGL->NextFreeVertexArray = 0;

			FreeCachedVertexArray(OpenGL, &OpenGL->VertexArrays[OpenGL->NextFreeVertexArray++]);
		}

		ASSERT(OpenGL->FirstFreeVertexArray < MAX_CACHED_VERTEX_ARRAYS);

		VertexArray = &OpenGL->VertexArrays[OpenGL->FreeVertexArrays[OpenGL->FirstFreeVertexArray++]];
		IncrementHandleRevision(&VertexArray->Handle);
		*Handle = VertexArray->Handle;

		// Initialize VAO

		OpenGL->glCreateVertexArrays(1, &VertexArray->VAO);

		for(u32 i = 0; i < VertexBufferDesc->ComponentCount; ++i){
			GLenum Type = GL_NONE;
			GLint Size = 0;
			GLboolean Normalized = GL_FALSE;
			const struct vertex_component* Component = &VertexBufferDesc->Components[i];

			switch(Component->Type){
			case VertexComponent_Position:
			case VertexComponent_Normal:
				Type = GL_FLOAT;
				Size = 3;
				break;
			case VertexComponent_Color:
				Type = GL_UNSIGNED_BYTE;
				Size = GL_BGRA; // TODO: Maybe convert colors if they're in bgra format instead of relying on extension being present?
				Normalized = GL_TRUE;
				break;
			case VertexComponent_TexCoord2D_0:
			case VertexComponent_TexCoord2D_1:
			case VertexComponent_TexCoord2D_2:
			case VertexComponent_TexCoord2D_3:
				Type = GL_FLOAT;
				Size = 2;
				break;
			case VertexComponent_TexCoord3D_0:
			case VertexComponent_TexCoord3D_1:
			case VertexComponent_TexCoord3D_2:
			case VertexComponent_TexCoord3D_3:
				Type = GL_FLOAT;
				Size = 3;
				break;
			default:
				ASSERT(!"Invalid vertex component type");
			}

			OpenGL->glVertexArrayAttribFormat(VertexArray->VAO, Component->Type, Size, Type, Normalized, Component->Offset);
			OpenGL->glEnableVertexArrayAttrib(VertexArray->VAO, Component->Type);
			OpenGL->glVertexArrayAttribBinding(VertexArray->VAO, Component->Type, Component->BufferIndex);
		}
	}

	return VertexArray;
}

/*
 * Render interface implementation
 */

static RENDERER_INITIALIZE(OpenGLInitialize){
	ASSERT(!Renderer->Data); // Already initialized

	if(!PlatformWindow)
		return false;

	struct opengl* OpenGL = Platform->ReserveMemory(sizeof(struct opengl));

	if(!OpenGL)
		return false;

	Platform->CommitMemory(OpenGL, sizeof(struct opengl));

	OpenGL->Platform = Platform;
	OpenGL->Window = PlatformWindow;
	Renderer->Data = OpenGL;

	// Initialize resource handles

	OpenGL->IndexBuffers[0].Handle.Revision = U32_MAX; // Set initial revision to U32_MAX to invalidate all zero handles

	for(u32 i = 0; i < MAX_CACHED_INDEX_BUFFERS; ++i){
		OpenGL->IndexBuffers[i].Handle.Id = i;
		OpenGL->FreeIndexBuffers[i] = i;
	}

	OpenGL->VertexBuffers[0].Handle.Revision = U32_MAX; // Set initial revision to U32_MAX to invalidate all zero handles

	for(u32 i = 0; i < MAX_CACHED_VERTEX_BUFFERS; ++i){
		OpenGL->VertexBuffers[i].Handle.Id = i;
		OpenGL->FreeVertexBuffers[i] = i;
	}

	OpenGL->VertexArrays[0].Handle.Revision = U32_MAX; // Set initial revision to U32_MAX to invalidate all zero handles

	for(u32 i = 0; i < MAX_CACHED_VERTEX_ARRAYS; ++i){
		OpenGL->VertexArrays[i].Handle.Id = i;
		OpenGL->FreeVertexArrays[i] = i;
	}

	// Initialize user32 functions

	HMODULE User32Dll = GetModuleHandleW(L"user32.dll");
	ASSERT(User32Dll); // User32 should always be loaded at this point

#define WIN32_FUNC(name, ret, args) \
	OpenGL->name = (ret(WINAPI*)args)GetProcAddress(User32Dll, #name); \
	ASSERT(OpenGL->name);
	USER32_FUNCS
#undef WIN32_FUNC

	OpenGL->Gdi32Dll = LoadLibraryW(L"gdi32.dll");

	if(!OpenGL->Gdi32Dll){
		Platform->UserMessage(PlatformUserMessage_FatalError, STR_LIT("Unable to load gdi32.dll"));
		goto error_cleanup;
	}

#define WIN32_FUNC(name, ret, args) \
	OpenGL->name = (ret(WINAPI*)args)GetProcAddress(OpenGL->Gdi32Dll, #name); \
	if(!OpenGL->name){ \
		Platform->UserMessage(PlatformUserMessage_FatalError, STR_LIT("Unable to find function '" #name "' in gdi32.dll")); \
		goto error_cleanup; \
	}

	GDI32_FUNCS
#undef WIN32_FUNC

	OpenGL->OpenGL32Dll = LoadLibraryW(L"opengl32.dll");

	if(!OpenGL->OpenGL32Dll){
		Platform->UserMessage(PlatformUserMessage_FatalError, STR_LIT("Unable to load opengl32.dll"));
		goto error_cleanup;
	}

#define WGL_FUNC(name, ret, args) \
	OpenGL->wgl ## name = (ret(OPENGL_CALL*)args)GetProcAddress(OpenGL->OpenGL32Dll, "wgl" # name); \
	if(!OpenGL->wgl ## name){ \
		Platform->UserMessage(PlatformUserMessage_FatalError, STR_LIT("Unable to find function 'wgl" #name "' in opengl32.dll")); \
		goto error_cleanup; \
	}

	WGL_BASE_FUNCS
#undef WGL_FUNC

#define GL_FUNC(name, ret, args) \
	OpenGL->gl ## name = (ret(OPENGL_CALL*)args)GetProcAddress(OpenGL->OpenGL32Dll, "gl" # name); \
	if(!OpenGL->gl ## name){ \
		Platform->UserMessage(PlatformUserMessage_FatalError, STR_LIT("Unable to find function 'gl" #name "' in opengl32.dll")); \
		goto error_cleanup; \
	}

	GL_BASE_FUNCS
#undef GL_FUNC

	OpenGL->DeviceContext = OpenGL->GetDC(OpenGL->Window);

	if(!OpenGL->DeviceContext)
		goto error_cleanup;

	PIXELFORMATDESCRIPTOR Pfd = {
		sizeof(PIXELFORMATDESCRIPTOR), // size
		1,                             // version
		PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER | PFD_DEPTH_DONTCARE, // flags
		PFD_TYPE_RGBA,                 // color type
		32,                            // preferred color depth
		0, 0, 0, 0, 0, 0,              // color bits (ignored)
		0,                             // alpha buffer
		0,                             // alpha bits (ignored)
		0,                             // accumulation buffer
		0, 0, 0, 0,                    // accum bits (ignored)
		24,                            // depth buffer
		8,                             // stencil buffer
		0,                             // auxiliary buffers
		0,                             // main layer (ignored)
		0,                             // reserved
		0, 0, 0,                       // layer, visible, damage masks
	};

	int PixelFormat = OpenGL->ChoosePixelFormat(OpenGL->DeviceContext, &Pfd);

	if(PixelFormat == 0){
		Platform->UserMessage(PlatformUserMessage_FatalError, STR_LIT("Unable to find matching pixel format"));
		goto error_cleanup;
	}

	if(!OpenGL->SetPixelFormat(OpenGL->DeviceContext, PixelFormat, &Pfd)){
		Platform->UserMessage(PlatformUserMessage_FatalError, STR_LIT("Unable to set pixel format"));
		goto error_cleanup;
	}

	HGLRC TempContext = OpenGL->wglCreateContext(OpenGL->DeviceContext);

	if(!TempContext){
		Platform->UserMessage(PlatformUserMessage_FatalError, STR_LIT("Unable to create OpenGL context"));
		goto error_cleanup;
	}

	OpenGL->OpenGLContext = TempContext;

	if(!OpenGL->wglMakeCurrent(OpenGL->DeviceContext, TempContext)){
		Platform->UserMessage(PlatformUserMessage_FatalError, STR_LIT("Unable to make OpenGL context current"));
		goto error_cleanup;
	}

	// Load required opengl functions with wglGetProcAddress

#define GL_FUNC(name, ret, args) \
	OpenGL->gl ## name = (ret(OPENGL_CALL*)args)OpenGL->wglGetProcAddress("gl" # name); \
	if(!OpenGL->gl ## name){ \
		Platform->UserMessage(PlatformUserMessage_FatalError, STR_LIT("Unable to load required OpenGL function 'gl" #name "'")); \
		goto error_cleanup; \
	}

	GL_FUNCS
#undef GL_FUNC

	// Create default shader for testing

	const char* VertexShaderText =
		"#version 450 core\n"
		"layout(location = 0)  in vec3 InPosition;\n"
		"layout(location = 1)  in vec3 InNormal;\n"
		"layout(location = 2)  in vec4 InColor;\n"
		"layout(location = 3)  in vec2 InTexCoord2D_0;\n"
		"layout(location = 4)  in vec2 InTexCoord2D_1;\n"
		"layout(location = 5)  in vec2 InTexCoord2D_2;\n"
		"layout(location = 6)  in vec2 InTexCoord2D_3;\n"
		"layout(location = 7)  in vec3 InTexCoord3D_0;\n"
		"layout(location = 8)  in vec3 InTexCoord3D_1;\n"
		"layout(location = 9)  in vec3 InTexCoord3D_2;\n"
		"layout(location = 10) in vec3 InTexCoord3D_3;\n"
		"out vec4 Color;\n"
		"void main(void){\n"
		"\tgl_Position = vec4(InPosition, 1.0);\n"
		"\tColor = InColor;\n"
		"}\n";
	const char* FragmentShaderText =
		"#version 450 core\n"
		"in vec4 Color;\n"
		"out vec4 FragColor;\n"
		"void main(void){\n"
		"\tFragColor = Color;\n"
		"}\n";

	GLuint Program = OpenGL->glCreateProgram();
	GLuint VertexShader = OpenGL->glCreateShader(GL_VERTEX_SHADER);
	GLuint FragmentShader = OpenGL->glCreateShader(GL_FRAGMENT_SHADER);

	const char* ShaderSource[] = {VertexShaderText};
	GLint Status;

	OpenGL->glShaderSource(VertexShader, 1, ShaderSource, NULL);
	OpenGL->glCompileShader(VertexShader);
	OpenGL->glGetShaderiv(VertexShader, GL_COMPILE_STATUS, &Status);
	ASSERT(Status || !"Vertex shader compilation failed");
	ShaderSource[0] = FragmentShaderText;
	OpenGL->glShaderSource(FragmentShader, 1, ShaderSource, NULL);
	OpenGL->glCompileShader(FragmentShader);
	OpenGL->glGetShaderiv(FragmentShader, GL_COMPILE_STATUS, &Status);
	ASSERT(Status || !"Fragment shader compilation failed");
	OpenGL->glAttachShader(Program, VertexShader);
	OpenGL->glAttachShader(Program, FragmentShader);
	OpenGL->glLinkProgram(Program);
	OpenGL->glGetProgramiv(Program, GL_LINK_STATUS, &Status);
	ASSERT(Status || !"Shader program linking failed");
	OpenGL->glUseProgram(Program);

	return true;

error_cleanup:
	Renderer->Impl.Shutdown(Renderer);

	return false;
}

static RENDERER_SHUTDOWN(OpenGLShutdown){
	struct opengl* OpenGL = Renderer->Data;

	Renderer->Impl.FlushResources(Renderer);

	if(OpenGL->Gdi32Dll)
		FreeLibrary(OpenGL->Gdi32Dll);

	if(OpenGL->OpenGL32Dll)
		FreeLibrary(OpenGL->OpenGL32Dll);

	OpenGL->Platform->FreeMemory(OpenGL, sizeof(struct opengl));

	Renderer->Data = NULL;
}

static RENDERER_BEGIN_FRAME(OpenGLBeginFrame){
	struct opengl* OpenGL = Renderer->Data;

	if(OpenGL->wglGetCurrentContext() != OpenGL->OpenGLContext){
		if(!OpenGL->wglMakeCurrent(OpenGL->DeviceContext, OpenGL->OpenGLContext))
			return false;
	}

	RECT Rect;

	OpenGL->GetWindowRect(OpenGL->Window, &Rect);
	OpenGL->glViewport(0, 0, Rect.right - Rect.left, Rect.bottom - Rect.top);

	return true;
}

static RENDERER_END_FRAME(OpenGLEndFrame){
	struct opengl* OpenGL = Renderer->Data;
	UNUSED(OpenGL);
	ASSERT(OpenGL->glGetError() == GL_NO_ERROR);
}

static RENDERER_PRESENT(OpenGLPresent){
	struct opengl* OpenGL = Renderer->Data;

	OpenGL->SwapBuffers(OpenGL->DeviceContext);
}

static RENDERER_GET_FULLSCREEN_MODE(OpenGLGetFullscreenMode){
	UNUSED(Renderer);
	return Fullscreen_None;
}

static RENDERER_SET_FULLSCREEN_MODE(OpenGLSetFullscreenMode){
	UNUSED(Renderer);
	UNUSED(Mode);
}

static RENDERER_RESOLUTION(OpenGLResolution){
	UNUSED(Renderer);
	UNUSED(Width);
	UNUSED(Height);
}

static RENDERER_FLUSH_RESOURCES(OpenGLFlushResources){
	UNUSED(Renderer);
}

static RENDERER_CLEAR(OpenGLClear){
	UNUSED(ClearDepth);
	UNUSED(Depth);
	UNUSED(ClearStencil);
	UNUSED(Stencil);

	struct opengl* OpenGL = Renderer->Data;
	GLbitfield ClearFlags = 0;

	if(ClearColor){
		OpenGL->glClearColor(Color.R / 255.0f, Color.G / 255.0f, Color.B / 255.0f, Color.A / 255.0f);
		ClearFlags |= GL_COLOR_BUFFER_BIT;
	}

	if(ClearFlags)
		OpenGL->glClear(GL_COLOR_BUFFER_BIT);
}

static RENDERER_SET_INDEX_BUFFER(OpenGLSetIndexBuffer){
	struct opengl* OpenGL = Renderer->Data;

	OpenGL->CurrentIndexBuffer = GetCachedIndexBuffer(OpenGL, IndexBuffer);
}

static RENDERER_SET_VERTEX_BUFFERS(OpenGLSetVertexBuffers){
	struct opengl* OpenGL = Renderer->Data;
	struct opengl_vertex_array* VertexArray = GetCachedVertexArray(OpenGL, Desc);

	OpenGL->CurrentVertexArray = VertexArray;
	OpenGL->glBindVertexArray(VertexArray->VAO);

	for(u32 i = 0; i < Desc->BufferCount; ++i){
		struct opengl_vertex_buffer* Buffer = GetCachedVertexBuffer(OpenGL, VertexBuffers[i]);

		OpenGL->glVertexArrayVertexBuffer(VertexArray->VAO, i, Buffer->VBO, 0, Buffer->Stride);
	}
}

INLINE GLenum GetOpenGLPrimitive(render_primitive Primitive){
	switch(Primitive){
	case Render_Points:
		return GL_POINTS;
	case Render_Lines:
		return GL_LINES;
	case Render_LineStrip:
		return GL_LINE_STRIP;
	case Render_Triangles:
		return GL_TRIANGLES;
	case Render_TriangleStrip:
		return GL_TRIANGLE_STRIP;
	default:
		ASSERT(!"Invalid render primitive");
		return GL_NONE;
	}
}

static RENDERER_DRAW(OpenGLDraw){
	struct opengl* OpenGL = Renderer->Data;

	OpenGL->glDrawArrays(GetOpenGLPrimitive(Primitive), 0, VertexCount);
}

static RENDERER_DRAW_INDEXED(OpenGLDrawIndexed){
	struct opengl* OpenGL = Renderer->Data;

	OpenGL->glVertexArrayElementBuffer(OpenGL->CurrentVertexArray->VAO, OpenGL->CurrentIndexBuffer->EBO);
	OpenGL->glDrawElements(GetOpenGLPrimitive(Primitive), IndexCount, OpenGL->CurrentIndexBuffer->Type, (const void*)(uint_ptr)0);
}

EXPORT INITIALIZE_RENDER_INTERFACE(InitializeRenderInterface){
	Interface->Initialize        = OpenGLInitialize;
	Interface->Shutdown          = OpenGLShutdown;
	Interface->BeginFrame        = OpenGLBeginFrame;
	Interface->EndFrame          = OpenGLEndFrame;
	Interface->Present           = OpenGLPresent;
	Interface->FullscreenMode    = OpenGLGetFullscreenMode;
	Interface->SetFullscreenMode = OpenGLSetFullscreenMode;
	Interface->Resolution        = OpenGLResolution;
	Interface->FlushResources    = OpenGLFlushResources;
	Interface->Clear             = OpenGLClear;
	Interface->SetIndexBuffer    = OpenGLSetIndexBuffer;
	Interface->SetVertexBuffers  = OpenGLSetVertexBuffers;
	Interface->Draw              = OpenGLDraw;
	Interface->DrawIndexed       = OpenGLDrawIndexed;
}

#ifndef STATIC_BUILD
#ifdef NO_CRT
#include "../crt.c"
#endif
#endif
