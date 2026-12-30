/**************************************************************************/
/*  display_server_embedded_android.cpp                                   */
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

#include "display_server_embedded_android.h"

#if defined(LIBGODOT_ENABLED) && (defined(GLES3_ENABLED) || defined(VULKAN_ENABLED))

#include "api/rendering_native_surface_android.h"

#ifdef VULKAN_ENABLED
#include "rendering_context_driver_vulkan_android.h"

#include "servers/rendering/renderer_rd/renderer_compositor_rd.h"
#include "servers/rendering/rendering_device.h"
#endif

#ifdef GLES3_ENABLED
#include "drivers/gles3/rasterizer_gles3.h"

#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#endif

#ifdef VULKAN_ENABLED
class RenderingContextDriverVulkanEmbeddedAndroid final : public RenderingContextDriverVulkanAndroid {
public:
	void surface_set_size(SurfaceID p_surface, uint32_t p_width, uint32_t p_height) override {
		RenderingContextDriverVulkanAndroid::surface_set_size(p_surface, p_width, p_height);
		Surface *surface = (Surface *)p_surface;
		surface->host_extent = { p_width, p_height };
	}
};
#endif

void DisplayServerEmbeddedAndroid::register_driver() {
	DisplayServer::register_create_function("embedded", _create, _get_drivers);
}

Vector<String> DisplayServerEmbeddedAndroid::_get_drivers() {
	Vector<String> drivers;
#ifdef GLES3_ENABLED
	drivers.push_back("opengl3");
#endif
#ifdef VULKAN_ENABLED
	drivers.push_back("vulkan");
#endif
	return drivers;
}

DisplayServer *DisplayServerEmbeddedAndroid::_create(const String &p_driver, DisplayServerEnums::WindowMode p_mode, DisplayServerEnums::VSyncMode p_vsync_mode, uint32_t p_flags, const Point2i *p_position, const Size2i &p_size, int p_screen, DisplayServerEnums::Context p_context, int64_t p_parent, Error &r_error) {
	DisplayServerEmbeddedAndroid *server = memnew(DisplayServerEmbeddedAndroid);
	r_error = ERR_UNAVAILABLE;
#ifdef GLES3_ENABLED
	if (p_driver == "opengl3") {
		r_error = server->initialize();
		if (r_error == OK) {
			RasterizerGLES3::make_current(false);
		}
	}
#endif
#ifdef VULKAN_ENABLED
	if (p_driver == "vulkan") {
		server->vsync = p_vsync_mode;
		server->vulkan = memnew(RenderingContextDriverVulkanEmbeddedAndroid);
		r_error = server->vulkan->initialize();
		if (r_error == OK) {
			r_error = server->initialize();
		}
		if (r_error == OK) {
			RendererCompositorRD::make_current();
		} else {
			ERR_PRINT("Failed to initialize Vulkan for the embedded Android window.");
		}
	}
#endif
	return server;
}

#ifdef GLES3_ENABLED
bool DisplayServerEmbeddedAndroid::_initialize_egl() {
	EGLDisplay candidate = eglGetDisplay(EGL_DEFAULT_DISPLAY);
	ERR_FAIL_COND_V(candidate == EGL_NO_DISPLAY || !eglInitialize(candidate, nullptr, nullptr), false);
	display = candidate;
	ERR_FAIL_COND_V(!eglBindAPI(EGL_OPENGL_ES_API), false);

	const EGLint attributes[] = {
		EGL_SURFACE_TYPE, EGL_WINDOW_BIT | EGL_PBUFFER_BIT,
		EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT_KHR,
		EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
		EGL_NONE
	};
	EGLint count = 0;
	ERR_FAIL_COND_V(!eglChooseConfig(display, attributes, &config, 1, &count) || !count, false);
	const EGLint context_attributes[] = { EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE };
	context = eglCreateContext(display, config, EGL_NO_CONTEXT, context_attributes);
	ERR_FAIL_COND_V(context == EGL_NO_CONTEXT, false);
	// Keep the context usable for renderer cleanup after the last host window goes away.
	const EGLint size[] = { EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE };
	offscreen = eglCreatePbufferSurface(display, config, size);
	return offscreen != EGL_NO_SURFACE;
}

bool DisplayServerEmbeddedAndroid::_make_current(EGLSurface p_surface) {
	if (current == p_surface) {
		return true;
	}
	if (!eglMakeCurrent(display, p_surface, p_surface, context)) {
		current = EGL_NO_SURFACE;
		ERR_FAIL_V_MSG(false, vformat("Failed to make the embedded surface current (EGL error %d).", eglGetError()));
	}
	current = p_surface;
	return true;
}

Size2i DisplayServerEmbeddedAndroid::_get_surface_size(EGLSurface p_surface) const {
	EGLint width = 0;
	EGLint height = 0;
	if (!eglQuerySurface(display, p_surface, EGL_WIDTH, &width) ||
			!eglQuerySurface(display, p_surface, EGL_HEIGHT, &height)) {
		ERR_FAIL_V_MSG(Size2i(), vformat("Cannot query embedded surface size (EGL error %d).", eglGetError()));
	}
	return Size2i(width, height);
}
#endif

Size2i DisplayServerEmbeddedAndroid::window_get_size(int p_window) const {
	if (!window_can_draw(p_window)) {
		return Size2i();
	}
#ifdef GLES3_ENABLED
	if (context != EGL_NO_CONTEXT) {
		// The host's resize notification may arrive before EGL switches buffers.
		return _get_surface_size(surfaces[p_window]);
	}
#endif
	return DisplayServerEmbedded::window_get_size(p_window);
}

bool DisplayServerEmbeddedAndroid::_attach_window(int p_id, const Ref<RenderingNativeSurface> &p_surface, Size2i &r_size) {
	Ref<RenderingNativeSurfaceAndroid> surface = p_surface;
	if (surface.is_null() || surface->get_width() > INT32_MAX || surface->get_height() > INT32_MAX) {
		return false;
	}
#ifdef VULKAN_ENABLED
	if (vulkan) {
		RenderingContextDriverVulkanAndroid::WindowPlatformData data = { static_cast<ANativeWindow *>(surface->get_native_id()) };
		if (vulkan->window_create(p_id, &data) != OK) {
			return false;
		}
		r_size = Size2i(surface->get_width(), surface->get_height());
		vulkan->window_set_size(p_id, r_size.x, r_size.y);
		vulkan->window_set_vsync_mode(p_id, vsync);
		if (p_id == DisplayServerEnums::MAIN_WINDOW_ID) {
			device = memnew(RenderingDevice);
			if (device->initialize(vulkan, p_id) != OK) {
				vulkan->window_destroy(p_id);
				return false;
			}
		}
		if (device->screen_create(p_id) != OK) {
			vulkan->window_destroy(p_id);
			return false;
		}
		return true;
	}
#endif
#ifdef GLES3_ENABLED
	if (p_id == DisplayServerEnums::MAIN_WINDOW_ID && !_initialize_egl()) {
		return false;
	}
	EGLSurface target = eglCreateWindowSurface(display, config, static_cast<ANativeWindow *>(surface->get_native_id()), nullptr);
	ERR_FAIL_COND_V_MSG(target == EGL_NO_SURFACE, false, vformat("Cannot attach embedded window %d (EGL error %d).", p_id, eglGetError()));
	// Do not discard the first host resize if the drawable still has its old size.
	r_size = _get_surface_size(target);
	if (r_size.x <= 0 || r_size.y <= 0 || !_make_current(target)) {
		eglDestroySurface(display, target);
		return false;
	}
	surfaces.insert(p_id, target);
	return true;
#else
	return false;
#endif
}

#ifdef VULKAN_ENABLED
Size2i DisplayServerEmbeddedAndroid::_resize_window(int p_id, const Size2i &p_size) {
	if (vulkan) {
		// RD recreates the swap chain on the next frame that uses this window.
		vulkan->window_set_size(p_id, p_size.x, p_size.y);
	}
	return p_size;
}
#endif

bool DisplayServerEmbeddedAndroid::_detach_window(int p_id) {
#ifdef VULKAN_ENABLED
	if (vulkan) {
		// Keep the surface and its native window until RD has drained all frames.
		if (device->screen_free(p_id) != OK) {
			return false;
		}
		vulkan->window_destroy(p_id);
		return true;
	}
#endif
#ifdef GLES3_ENABLED
	EGLSurface target = surfaces[p_id];
	glFinish();
	if (eglGetCurrentSurface(EGL_DRAW) == target && !_make_current(offscreen)) {
		return false;
	}
	ERR_FAIL_COND_V_MSG(!eglDestroySurface(display, target), false, vformat("Cannot detach embedded window %d (EGL error %d).", p_id, eglGetError()));
	surfaces.erase(p_id);
	return true;
#else
	return false;
#endif
}

#ifdef GLES3_ENABLED
void DisplayServerEmbeddedAndroid::gl_window_make_current(int p_window_id) {
	if (context == EGL_NO_CONTEXT || p_window_id == DisplayServerEnums::INVALID_WINDOW_ID) {
		return;
	}
	_make_current(window_can_draw(p_window_id) ? surfaces[p_window_id] : offscreen);
}

void DisplayServerEmbeddedAndroid::swap_buffers() {
	if (current != EGL_NO_SURFACE && current != offscreen) {
		ERR_FAIL_COND_MSG(!eglSwapBuffers(display, current), vformat("Embedded swap failed (EGL error %d).", eglGetError()));
	}
}
#endif

void DisplayServerEmbeddedAndroid::release_rendering_thread() {
#ifdef GLES3_ENABLED
	if (context != EGL_NO_CONTEXT && eglGetCurrentContext() == context) {
		ERR_FAIL_COND(!eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT));
	}
	current = EGL_NO_SURFACE;
#endif
}

DisplayServerEmbeddedAndroid::~DisplayServerEmbeddedAndroid() {
#ifdef VULKAN_ENABLED
	if (vulkan) {
		if (device) {
			// The render thread has stopped. Finalize all remaining swap chains here.
			device->make_current();
			memdelete(device);
		}
		for (int id : get_window_list()) {
			vulkan->window_destroy(id);
		}
		memdelete(vulkan);
	}
#endif
#ifdef GLES3_ENABLED
	if (display == EGL_NO_DISPLAY) {
		return;
	}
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
#endif
}

#endif // LIBGODOT_ENABLED && (GLES3_ENABLED || VULKAN_ENABLED)
