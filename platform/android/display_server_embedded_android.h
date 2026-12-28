/**************************************************************************/
/*  display_server_embedded_android.h                                     */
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

#pragma once

#if defined(LIBGODOT_ENABLED) && (defined(GLES3_ENABLED) || defined(VULKAN_ENABLED))

#include "servers/display/display_server_embedded.h"

#ifdef GLES3_ENABLED
#include <EGL/egl.h>
#endif

#ifdef VULKAN_ENABLED
class RenderingContextDriverVulkanAndroid;
class RenderingDevice;
#endif

class DisplayServerEmbeddedAndroid : public DisplayServerEmbedded {
	GDSOFTCLASS(DisplayServerEmbeddedAndroid, DisplayServerEmbedded);

#ifdef VULKAN_ENABLED
	RenderingContextDriverVulkanAndroid *vulkan = nullptr;
	RenderingDevice *device = nullptr;
	DisplayServerEnums::VSyncMode vsync = DisplayServerEnums::VSYNC_ENABLED;

	Size2i _resize_window(int p_id, const Size2i &p_size) override;
#endif

#ifdef GLES3_ENABLED
	EGLDisplay display = EGL_NO_DISPLAY;
	EGLConfig config = nullptr;
	EGLContext context = EGL_NO_CONTEXT;
	EGLSurface offscreen = EGL_NO_SURFACE;
	EGLSurface current = EGL_NO_SURFACE;
	HashMap<int, EGLSurface> surfaces;

	bool _initialize_egl();
	bool _make_current(EGLSurface p_surface);
	Size2i _get_surface_size(EGLSurface p_surface) const;
#endif

	bool _attach_window(int p_id, const Ref<RenderingNativeSurface> &p_surface, Size2i &r_size) override;
	bool _detach_window(int p_id) override;
	static DisplayServer *_create(const String &p_driver, DisplayServerEnums::WindowMode p_mode, DisplayServerEnums::VSyncMode p_vsync_mode, uint32_t p_flags, const Point2i *p_position, const Size2i &p_size, int p_screen, DisplayServerEnums::Context p_context, int64_t p_parent, Error &r_error);
	static Vector<String> _get_drivers();

public:
	static void register_driver();
	Size2i window_get_size(int p_window = DisplayServerEnums::MAIN_WINDOW_ID) const override;
	void release_rendering_thread() override;
#ifdef GLES3_ENABLED
	void gl_window_make_current(int p_window_id) override;
	void swap_buffers() override;
#endif
	~DisplayServerEmbeddedAndroid() override;
};

#endif // LIBGODOT_ENABLED && (GLES3_ENABLED || VULKAN_ENABLED)
