/**************************************************************************/
/*  display_server_embedded_ios.mm                                        */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             GODOT ENGINE                               */
/*                        https://godotengine.org                         */
/**************************************************************************/
/* Copyright (c) 2014-present Godot Engine contributors (see AUTHORS.md). */
/* Copyright (c) 2007-2014 Juan Linietsky, Ariel Manzur.                  */
/*                                                                        */
/* Permission is hereby granted, free of charge, to any person obtaining  */
/* a copy of this software and associated documentation files (the        */
/* "Software"), to deal in the Software without restriction, including    */
/* without limitation the rights to use, copy, modify, merge, publish,    */
/* distribute, sublicense, and/or sell copies of the Software, and to     */
/* permit persons to whom the Software is furnished to do so, subject to  */
/* the following conditions:                                              */
/*                                                                        */
/* The above copyright notice and this permission notice shall be         */
/* included in all copies or substantial portions of the Software.        */
/*                                                                        */
/* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,        */
/* EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF     */
/* MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. */
/* IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY   */
/* CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,   */
/* TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE      */
/* SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.                 */
/**************************************************************************/

#include "display_server_embedded_ios.h"

#include "api/rendering_native_surface_apple.h"

#include "servers/display/display_server_embedded.h"

#ifdef METAL_ENABLED
#include "drivers/metal/rendering_context_driver_metal.h"
#include "servers/rendering/renderer_rd/renderer_compositor_rd.h"
#include "servers/rendering/rendering_device.h"
#endif

#ifdef GLES3_ENABLED
#include "drivers/gles3/rasterizer_gles3.h"
#include "drivers/gles3/storage/texture_storage.h"

#import <OpenGLES/EAGL.h>
#endif

#import <QuartzCore/QuartzCore.h>

#ifdef ANGLE_ENABLED
#define KHRONOS_STATIC 1
#include <EGL/egl.h>
#include <EGL/eglext.h>
#undef KHRONOS_STATIC
#include <dlfcn.h>

class DisplayServerEmbeddedIOSANGLE : public DisplayServerEmbedded {
	GDSOFTCLASS(DisplayServerEmbeddedIOSANGLE, DisplayServerEmbedded);

	EGLDisplay display = EGL_NO_DISPLAY;
	EGLConfig config = nullptr;
	EGLContext context = EGL_NO_CONTEXT;
	EGLSurface offscreen = EGL_NO_SURFACE;
	HashMap<int, EGLSurface> surfaces;
	EGLSurface current = EGL_NO_SURFACE;

	bool _initialize_egl();
	bool _make_current(EGLSurface p_surface);
	bool _attach_window(int p_id, const Ref<RenderingNativeSurface> &p_surface, Size2i &r_size) override;
	bool _detach_window(int p_id) override;

public:
	static DisplayServer *create(Error &r_error);
	void gl_window_make_current(int p_window_id) override;
	void release_rendering_thread() override;
	void swap_buffers() override;
	~DisplayServerEmbeddedIOSANGLE() override;
};

DisplayServer *DisplayServerEmbeddedIOSANGLE::create(Error &r_error) {
	DisplayServerEmbeddedIOSANGLE *server = memnew(DisplayServerEmbeddedIOSANGLE);
	r_error = server->initialize();
	if (r_error == OK) {
		RasterizerGLES3::make_current(false);
	} else {
		ERR_PRINT(vformat("Cannot initialize embedded ANGLE on Metal (EGL error 0x%04x).", eglGetError()));
	}
	return server;
}

bool DisplayServerEmbeddedIOSANGLE::_initialize_egl() {
	// Without runtime sampler comparison, ANGLE Metal on the iOS Simulator
	// returns zero even for lit texels in a sampler2DShadow.
	static const char *const features[] = { "allowRuntimeSamplerCompareMode", nullptr };
	const EGLAttrib attributes[] = {
		EGL_PLATFORM_ANGLE_TYPE_ANGLE, EGL_PLATFORM_ANGLE_TYPE_METAL_ANGLE,
		EGL_FEATURE_OVERRIDES_ENABLED_ANGLE, reinterpret_cast<EGLAttrib>(features),
		EGL_NONE
	};
	EGLDisplay candidate = eglGetPlatformDisplay(EGL_PLATFORM_ANGLE_ANGLE, nullptr, attributes);
	ERR_FAIL_COND_V(candidate == EGL_NO_DISPLAY || !eglInitialize(candidate, nullptr, nullptr), false);
	display = candidate;
	ERR_FAIL_COND_V(!eglBindAPI(EGL_OPENGL_ES_API), false);
	const EGLint config_attributes[] = {
		EGL_SURFACE_TYPE, EGL_WINDOW_BIT | EGL_PBUFFER_BIT,
		EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
		EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
		EGL_DEPTH_SIZE, 16, EGL_NONE
	};
	EGLint count = 0;
	ERR_FAIL_COND_V(!eglChooseConfig(display, config_attributes, &config, 1, &count) || !count, false);
	const EGLint context_attributes[] = { EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE };
	context = eglCreateContext(display, config, EGL_NO_CONTEXT, context_attributes);
	ERR_FAIL_COND_V(context == EGL_NO_CONTEXT, false);
	// Renderer cleanup still needs the context after the last host layer is detached.
	const EGLint size[] = { EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE };
	offscreen = eglCreatePbufferSurface(display, config, size);
	ERR_FAIL_COND_V(offscreen == EGL_NO_SURFACE || !_make_current(offscreen), false);
	ERR_FAIL_COND_V_MSG(gladLoadGLES2(eglGetProcAddress) < GLAD_MAKE_VERSION(3, 0), false, "Cannot load GLES 3 from ANGLE.");
	const char *vendor = eglQueryString(display, EGL_VENDOR);
	const char *renderer = reinterpret_cast<const char *>(glGetString(GL_RENDERER));
	ERR_FAIL_NULL_V(vendor, false);
	ERR_FAIL_NULL_V(renderer, false);
	print_line(vformat("Embedded ANGLE: EGL vendor=%s, GL renderer=%s, backend=Metal", vendor, renderer));
	return true;
}

bool DisplayServerEmbeddedIOSANGLE::_make_current(EGLSurface p_surface) {
	if (current != p_surface) {
		// A failed switch must never present the previous window.
		current = EGL_NO_SURFACE;
		ERR_FAIL_COND_V_MSG(!eglMakeCurrent(display, p_surface, p_surface, context), false, vformat("ANGLE make current failed (EGL error 0x%04x).", eglGetError()));
		current = p_surface;
	}
	GLES3::TextureStorage::system_fbo = 0;
	return true;
}

bool DisplayServerEmbeddedIOSANGLE::_attach_window(int p_id, const Ref<RenderingNativeSurface> &p_surface, Size2i &r_size) {
	Ref<RenderingNativeSurfaceApple> surface = p_surface;
	ERR_FAIL_COND_V(surface.is_null(), false);
	CALayer *layer = (__bridge CALayer *)surface->get_native_id();
	ERR_FAIL_COND_V(![layer isKindOfClass:[CAMetalLayer class]], false);
	if (p_id == DisplayServerEnums::MAIN_WINDOW_ID && !_initialize_egl()) {
		return false;
	}
	EGLSurface target = eglCreateWindowSurface(display, config, surface->get_native_id(), nullptr);
	ERR_FAIL_COND_V_MSG(target == EGL_NO_SURFACE, false, vformat("ANGLE attach failed (EGL error 0x%04x).", eglGetError()));
	// ANGLE derives drawableSize from bounds and contentsScale. Subsequent host resizes are already in pixels.
	EGLint width = 0;
	EGLint height = 0;
	if (!eglQuerySurface(display, target, EGL_WIDTH, &width) || !eglQuerySurface(display, target, EGL_HEIGHT, &height) ||
			width <= 0 || height <= 0 || !_make_current(target)) {
		eglDestroySurface(display, target);
		ERR_FAIL_V_MSG(false, "Cannot bind a nonempty ANGLE drawable.");
	}
	surfaces.insert(p_id, target);
	r_size = Size2i(width, height);
	return true;
}

bool DisplayServerEmbeddedIOSANGLE::_detach_window(int p_id) {
	const EGLSurface target = surfaces[p_id];
	glFinish();
	if (eglGetCurrentSurface(EGL_DRAW) == target && !_make_current(offscreen)) {
		return false;
	}
	ERR_FAIL_COND_V_MSG(!eglDestroySurface(display, target), false, vformat("ANGLE detach failed (EGL error 0x%04x).", eglGetError()));
	surfaces.erase(p_id);
	return true;
}

void DisplayServerEmbeddedIOSANGLE::gl_window_make_current(int p_window_id) {
	if (p_window_id != DisplayServerEnums::INVALID_WINDOW_ID) {
		_make_current(window_can_draw(p_window_id) ? surfaces[p_window_id] : offscreen);
	}
}

void DisplayServerEmbeddedIOSANGLE::swap_buffers() {
	if (current != EGL_NO_SURFACE && current != offscreen) {
		ERR_FAIL_COND_MSG(!eglSwapBuffers(display, current), vformat("ANGLE swap failed (EGL error 0x%04x).", eglGetError()));
	}
}

void DisplayServerEmbeddedIOSANGLE::release_rendering_thread() {
	if (context != EGL_NO_CONTEXT && eglGetCurrentContext() == context) {
		ERR_FAIL_COND(!eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT));
		current = EGL_NO_SURFACE;
	}
}

DisplayServerEmbeddedIOSANGLE::~DisplayServerEmbeddedIOSANGLE() {
	if (display != EGL_NO_DISPLAY) {
		release_rendering_thread();
		for (const KeyValue<int, EGLSurface> &entry : surfaces) {
			eglDestroySurface(display, entry.value);
		}
		if (offscreen != EGL_NO_SURFACE) {
			eglDestroySurface(display, offscreen);
		}
		if (context != EGL_NO_CONTEXT) {
			eglDestroyContext(display, context);
		}
		eglTerminate(display);
	}
}
#endif // ANGLE_ENABLED

class DisplayServerEmbeddedIOS : public DisplayServerEmbedded {
	GDSOFTCLASS(DisplayServerEmbeddedIOS, DisplayServerEmbedded);

#ifdef METAL_ENABLED
	RenderingContextDriverMetal *metal = nullptr;
	RenderingDevice *device = nullptr;
	DisplayServerEnums::VSyncMode vsync = DisplayServerEnums::VSYNC_ENABLED;
#endif

#ifdef GLES3_ENABLED
	struct Framebuffer {
		// Borrowed from the surface retained by DisplayServerEmbedded until detach.
		void *layer = nullptr;
		GLuint framebuffer = 0;
		GLuint color = 0;
		GLuint depth = 0;

		void clear() {
			glDeleteFramebuffers(1, &framebuffer);
			glDeleteRenderbuffers(1, &color);
			glDeleteRenderbuffers(1, &depth);
		}
	};

	EAGLContext *context = nil;
	HashMap<int, Framebuffer> buffers;
	int current = DisplayServerEnums::INVALID_WINDOW_ID;

	Size2i _allocate_framebuffer(int p_id, Framebuffer &r_buffer);
#endif

	bool _attach_window(int p_id, const Ref<RenderingNativeSurface> &p_surface, Size2i &r_size) override;
	Size2i _resize_window(int p_id, const Size2i &p_size) override;
	bool _detach_window(int p_id) override;

public:
	static DisplayServer *create(const String &p_driver, DisplayServerEnums::WindowMode p_mode, DisplayServerEnums::VSyncMode p_vsync_mode, uint32_t p_flags, const Point2i *p_position, const Size2i &p_size, int p_screen, DisplayServerEnums::Context p_context, int64_t p_parent, Error &r_error);
	static Vector<String> get_drivers();
#ifdef GLES3_ENABLED
	void gl_window_make_current(int p_window_id) override;
	void release_rendering_thread() override;
	void swap_buffers() override;
#endif
	~DisplayServerEmbeddedIOS() override;
};

void register_embedded_ios_driver() {
	DisplayServer::register_create_function("embedded", DisplayServerEmbeddedIOS::create, DisplayServerEmbeddedIOS::get_drivers);
}

Vector<String> DisplayServerEmbeddedIOS::get_drivers() {
	Vector<String> drivers;
#ifdef METAL_ENABLED
	drivers.push_back("metal");
#endif
#ifdef GLES3_ENABLED
	drivers.push_back("opengl3");
#endif
#ifdef ANGLE_ENABLED
	drivers.push_back("opengl3_angle");
#endif
	return drivers;
}

DisplayServer *DisplayServerEmbeddedIOS::create(const String &p_driver, DisplayServerEnums::WindowMode p_mode, DisplayServerEnums::VSyncMode p_vsync_mode, uint32_t p_flags, const Point2i *p_position, const Size2i &p_size, int p_screen, DisplayServerEnums::Context p_context, int64_t p_parent, Error &r_error) {
#ifdef ANGLE_ENABLED
	if (p_driver == "opengl3_angle") {
		return DisplayServerEmbeddedIOSANGLE::create(r_error);
	}
#endif
	DisplayServerEmbeddedIOS *server = memnew(DisplayServerEmbeddedIOS);
	r_error = ERR_UNAVAILABLE;
#ifdef METAL_ENABLED
	if (p_driver == "metal") {
		server->vsync = p_vsync_mode;
		server->metal = memnew(RenderingContextDriverMetal);
		r_error = server->metal->initialize();
		if (r_error == OK) {
			r_error = server->initialize();
		}
		if (r_error == OK) {
			RendererCompositorRD::make_current();
		}
	}
#endif
#ifdef GLES3_ENABLED
	if (p_driver == "opengl3") {
		server->context = [[EAGLContext alloc] initWithAPI:kEAGLRenderingAPIOpenGLES3];
		if (server->context) {
			r_error = server->initialize();
		}
		if (r_error == OK) {
			RasterizerGLES3::make_current(false);
		}
	}
#endif
	return server;
}

bool DisplayServerEmbeddedIOS::_attach_window(int p_id, const Ref<RenderingNativeSurface> &p_surface, Size2i &r_size) {
	Ref<RenderingNativeSurfaceApple> surface = p_surface;
	if (surface.is_null()) {
		return false;
	}
	CALayer *layer = (__bridge CALayer *)surface->get_native_id();
#ifdef METAL_ENABLED
	if (metal) {
		if (![layer isKindOfClass:[CAMetalLayer class]]) {
			return false;
		}
		const CGSize points = layer.bounds.size;
		r_size = Size2i(Math::round(points.width * layer.contentsScale), Math::round(points.height * layer.contentsScale));
		if (r_size.x <= 0 || r_size.y <= 0) {
			return false;
		}
		RenderingContextDriverMetal::WindowPlatformData data = { (__bridge CA::MetalLayer *)layer };
		if (metal->window_create(p_id, &data) != OK) {
			return false;
		}
		metal->window_set_size(p_id, r_size.x, r_size.y);
		metal->window_set_vsync_mode(p_id, vsync);
		if (p_id == DisplayServerEnums::MAIN_WINDOW_ID) {
			device = memnew(RenderingDevice);
			if (device->initialize(metal, p_id) != OK) {
				metal->window_destroy(p_id);
				return false;
			}
		}
		if (device->screen_create(p_id) != OK) {
			metal->window_destroy(p_id);
			return false;
		}
		return true;
	}
#endif
#ifdef GLES3_ENABLED
	if ([layer isKindOfClass:[CAEAGLLayer class]]) {
		Framebuffer buffer;
		buffer.layer = surface->get_native_id();
		r_size = _allocate_framebuffer(p_id, buffer);
		if (r_size == Size2i()) {
			if (buffer.color) {
				buffer.clear();
			}
			return false;
		}
		buffers.insert(p_id, buffer);
		return true;
	}
#endif
	return false;
}

Size2i DisplayServerEmbeddedIOS::_resize_window(int p_id, const Size2i &p_size) {
#ifdef METAL_ENABLED
	if (metal) {
		// The host has already converted its view size to pixels.
		metal->window_set_size(p_id, p_size.x, p_size.y);
		return p_size;
	}
#endif
#ifdef GLES3_ENABLED
	return _allocate_framebuffer(p_id, buffers[p_id]);
#else
	return Size2i();
#endif
}

bool DisplayServerEmbeddedIOS::_detach_window(int p_id) {
#ifdef METAL_ENABLED
	if (metal) {
		// screen_free waits for in-flight frames before releasing the swap chain.
		if (device->screen_free(p_id) != OK) {
			return false;
		}
		metal->window_destroy(p_id);
		return true;
	}
#endif
#ifdef GLES3_ENABLED
	if (![EAGLContext setCurrentContext:context]) {
		return false;
	}
	glFinish();
	buffers[p_id].clear();
	buffers.erase(p_id);
	if (current == p_id) {
		current = DisplayServerEnums::INVALID_WINDOW_ID;
		GLES3::TextureStorage::system_fbo = 0;
	}
	return true;
#else
	return false;
#endif
}

#ifdef GLES3_ENABLED
Size2i DisplayServerEmbeddedIOS::_allocate_framebuffer(int p_id, Framebuffer &r_buffer) {
	ERR_FAIL_COND_V(![EAGLContext setCurrentContext:context], Size2i());
#ifdef ANGLE_ENABLED
	if (p_id == DisplayServerEnums::MAIN_WINDOW_ID && !buffers.has(p_id)) {
		// Both libraries define gl* symbols. Only resolve EAGL calls in the linked Apple framework.
		void *gles = dlopen("/System/Library/Frameworks/OpenGLES.framework/OpenGLES", RTLD_NOW | RTLD_LOCAL | RTLD_FIRST);
		ERR_FAIL_NULL_V(gles, Size2i());
		const int version = gladLoadGLES2UserPtr([](void *p_handle, const char *p_name) {
			return reinterpret_cast<GLADapiproc>(dlsym(p_handle, p_name));
		},
				gles);
		dlclose(gles);
		ERR_FAIL_COND_V_MSG(version < GLAD_MAKE_VERSION(3, 0), Size2i(), "Cannot load system GLES 3 for EAGL.");
	}
#endif
	// A CAEAGLLayer already backed by a color renderbuffer rejects a second one on Simulator.
	// Resize the existing attachments in place and keep their names until detach.
	if (!r_buffer.color) {
		glGenRenderbuffers(1, &r_buffer.color);
		glGenRenderbuffers(1, &r_buffer.depth);
		glGenFramebuffers(1, &r_buffer.framebuffer);
	}
	glBindRenderbuffer(GL_RENDERBUFFER, r_buffer.color);
	[CATransaction begin];
	const BOOL allocated = [context renderbufferStorage:GL_RENDERBUFFER fromDrawable:(__bridge CAEAGLLayer *)r_buffer.layer];
	[CATransaction commit];
	ERR_FAIL_COND_V_MSG(!allocated, Size2i(), "Cannot allocate the embedded OpenGL ES drawable.");

	// Read pixels from the allocated storage. CALayer bounds are in points.
	GLint width = 0;
	GLint height = 0;
	glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_WIDTH, &width);
	glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_HEIGHT, &height);
	glBindRenderbuffer(GL_RENDERBUFFER, r_buffer.depth);
	glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, width, height);
	glBindFramebuffer(GL_FRAMEBUFFER, r_buffer.framebuffer);
	glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, r_buffer.color);
	glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, r_buffer.depth);
	if (width <= 0 || height <= 0 || glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
		glBindFramebuffer(GL_FRAMEBUFFER, GLES3::TextureStorage::system_fbo);
		ERR_FAIL_V_MSG(Size2i(), "Incomplete embedded OpenGL ES framebuffer.");
	}

	current = p_id;
	GLES3::TextureStorage::system_fbo = r_buffer.framebuffer;
	return Size2i(width, height);
}

void DisplayServerEmbeddedIOS::gl_window_make_current(int p_window_id) {
	if (!context || p_window_id == DisplayServerEnums::INVALID_WINDOW_ID) {
		return;
	}
	if ([EAGLContext currentContext] != context) {
		// A failed switch must not present the previous window on the next swap.
		current = DisplayServerEnums::INVALID_WINDOW_ID;
		GLES3::TextureStorage::system_fbo = 0;
		ERR_FAIL_COND(![EAGLContext setCurrentContext:context]);
	}
	current = window_can_draw(p_window_id) ? p_window_id : DisplayServerEnums::INVALID_WINDOW_ID;
	GLES3::TextureStorage::system_fbo = current == DisplayServerEnums::INVALID_WINDOW_ID ? 0 : buffers[current].framebuffer;
}

void DisplayServerEmbeddedIOS::swap_buffers() {
	if (current != DisplayServerEnums::INVALID_WINDOW_ID && window_can_draw(current)) {
		glBindRenderbuffer(GL_RENDERBUFFER, buffers[current].color);
		ERR_FAIL_COND(![context presentRenderbuffer:GL_RENDERBUFFER]);
	}
}

void DisplayServerEmbeddedIOS::release_rendering_thread() {
	if (context && [EAGLContext currentContext] == context) {
		[EAGLContext setCurrentContext:nil];
	}
}
#endif

DisplayServerEmbeddedIOS::~DisplayServerEmbeddedIOS() {
#ifdef METAL_ENABLED
	if (device) {
		// The render thread has stopped. Reclaim the device before freeing screens and finalizing it.
		device->make_current();
	}
#endif
	for (int id : get_window_list()) {
		_detach_window(id);
	}
#ifdef METAL_ENABLED
	if (device) {
		memdelete(device);
	}
	if (metal) {
		memdelete(metal);
	}
#endif
#ifdef GLES3_ENABLED
	release_rendering_thread();
#endif
}
