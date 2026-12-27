/**************************************************************************/
/*  test_rendering_native_surface.cpp                                     */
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

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_rendering_native_surface)

#include "core/object/class_db.h"

#include "platform/android/api/rendering_native_surface_android.h"

TEST_CASE("[RenderingNativeSurface] Android host bindings") {
	const StringName android_surface = "RenderingNativeSurfaceAndroid";
	CHECK(ClassDB::is_parent_class(android_surface, "RenderingNativeSurface"));
	CHECK(ClassDB::is_parent_class("RenderingNativeSurface", "RefCounted"));
	CHECK(ClassDB::is_abstract(android_surface));

	const MethodBind *create = ClassDB::get_method(android_surface, "create");
	REQUIRE(create != nullptr);
	CHECK(create->is_static());
	REQUIRE(create->get_argument_count() == 3);
	for (int i = 0; i < 3; i++) {
		CHECK(create->get_argument_type(i) == Variant::INT);
	}
	CHECK(create->get_return_info().class_name == android_surface);
	CHECK(ClassDB::get_method(android_surface, "get_window") != nullptr);
	CHECK(ClassDB::get_method(android_surface, "get_width") != nullptr);
	CHECK(ClassDB::get_method(android_surface, "get_height") != nullptr);

	CHECK(RenderingNativeSurfaceAndroid::create(0, 640, 480).is_null());
#if !defined(ANDROID_ENABLED) || !defined(LIBGODOT_ENABLED)
	// Other builds expose the same bindings without using the handle.
	CHECK(RenderingNativeSurfaceAndroid::create(1, 640, 480).is_null());
#endif
}
