/**************************************************************************/
/*  rendering_layer_ios.mm                                                */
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

#include "api/rendering_native_surface_apple.h"

#include "core/os/os.h"

#import <QuartzCore/QuartzCore.h>

Ref<RenderingNativeSurfaceApple> RenderingNativeSurfaceApple::create(uint64_t p_layer) {
	const String driver = OS::get_singleton()->get_current_rendering_driver_name();
	Class layer_class = Nil;
#ifdef METAL_ENABLED
	if (driver == "metal") {
		layer_class = [CAMetalLayer class];
	}
#endif
#ifdef ANGLE_ENABLED
	if (driver == "opengl3_angle") {
		layer_class = [CAMetalLayer class];
	}
#endif
#ifdef GLES3_ENABLED
	if (driver == "opengl3") {
		layer_class = [CAEAGLLayer class];
	}
#endif
	if (!layer_class) {
		return Ref<RenderingNativeSurfaceApple>();
	}

	CALayer *native_layer = (__bridge CALayer *)reinterpret_cast<void *>(uintptr_t(p_layer));
	if (!native_layer) {
		native_layer = [[layer_class alloc] init];
	}
	if (![native_layer isKindOfClass:layer_class]) {
		return Ref<RenderingNativeSurfaceApple>();
	}

	Ref<RenderingNativeSurfaceApple> surface;
	surface.instantiate();
	surface->layer = (void *)CFBridgingRetain(native_layer);
	return surface;
}

RenderingNativeSurfaceApple::~RenderingNativeSurfaceApple() {
	if (layer) {
		CFBridgingRelease(layer);
	}
}
