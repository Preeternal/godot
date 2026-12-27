/**************************************************************************/
/*  rendering_native_surface_android.cpp                                  */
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

#include "rendering_native_surface_android.h"

#include "core/object/class_db.h"

#if defined(ANDROID_ENABLED) && defined(LIBGODOT_ENABLED)
#include <android/native_window.h>
#endif

void RenderingNativeSurfaceAndroid::_bind_methods() {
	ClassDB::bind_static_method("RenderingNativeSurfaceAndroid", D_METHOD("create", "window", "width", "height"), &RenderingNativeSurfaceAndroid::create);
	ClassDB::bind_method(D_METHOD("get_window"), &RenderingNativeSurfaceAndroid::get_window);
	ClassDB::bind_method(D_METHOD("get_width"), &RenderingNativeSurfaceAndroid::get_width);
	ClassDB::bind_method(D_METHOD("get_height"), &RenderingNativeSurfaceAndroid::get_height);
}

Ref<RenderingNativeSurfaceAndroid> RenderingNativeSurfaceAndroid::create(uint64_t p_window, uint32_t p_width, uint32_t p_height) {
#if defined(ANDROID_ENABLED) && defined(LIBGODOT_ENABLED)
	if (!p_window || uint64_t(uintptr_t(p_window)) != p_window || !p_width || !p_height) {
		return Ref<RenderingNativeSurfaceAndroid>();
	}

	// The host must keep the window valid through this call. Detach may fail,
	// so the engine needs its own reference until the last surface user exits.
	Ref<RenderingNativeSurfaceAndroid> surface;
	surface.instantiate();
	surface->window = reinterpret_cast<ANativeWindow *>(uintptr_t(p_window));
	ANativeWindow_acquire(surface->window);
	surface->width = p_width;
	surface->height = p_height;
	return surface;
#else
	return Ref<RenderingNativeSurfaceAndroid>();
#endif
}

RenderingNativeSurfaceAndroid::~RenderingNativeSurfaceAndroid() {
#if defined(ANDROID_ENABLED) && defined(LIBGODOT_ENABLED)
	if (window) {
		ANativeWindow_release(window);
	}
#endif
}
