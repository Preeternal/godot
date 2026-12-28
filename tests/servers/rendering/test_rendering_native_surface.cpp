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

#include "core/input/input.h"
#include "core/input/input_event.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
#include "servers/display/display_server_embedded.h"
#include "servers/rendering/rendering_server.h"

#include "platform/android/api/rendering_native_surface_android.h"
#include "platform/ios/api/rendering_native_surface_apple.h"

TEST_CASE("[RenderingNativeSurface] Apple host bindings") {
	const StringName apple_surface = "RenderingNativeSurfaceApple";
	CHECK(ClassDB::is_parent_class(apple_surface, "RenderingNativeSurface"));
	CHECK(ClassDB::is_abstract(apple_surface));
	const MethodBind *create = ClassDB::get_method(apple_surface, "create");
	REQUIRE(create != nullptr);
	CHECK(create->is_static());
	REQUIRE(create->get_argument_count() == 1);
	CHECK(create->get_argument_type(0) == Variant::INT);
	CHECK(create->get_return_info().class_name == apple_surface);
	CHECK(ClassDB::get_method(apple_surface, "get_layer") != nullptr);
#if !defined(IOS_ENABLED) || !defined(LIBGODOT_ENABLED)
	CHECK(RenderingNativeSurfaceApple::create(0).is_null());
	CHECK(RenderingNativeSurfaceApple::create(1).is_null());
#endif
}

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

namespace TestEmbeddedDisplay {

class Surface : public RenderingNativeSurface {
	int handle = 0;

public:
	void *get_native_id() const override { return const_cast<int *>(&handle); }
};

class Server : public DisplayServerEmbedded {
public:
	bool fail_attach = false;
	bool fail_resize = false;
	Size2i backing_size;
	bool fail_detach = false;
	int detach_count = 0;
	int completed = 0;
	bool stopped = false;
	int resize_count = 0;
	int touches = 0;

	Error start() { return initialize(); }
	bool _attach_window(int p_id, const Ref<RenderingNativeSurface> &p_surface, Size2i &r_size) override {
		r_size = Size2i(640, 480);
		return !fail_attach;
	}
	Size2i _resize_window(int p_id, const Size2i &p_size) override {
		CHECK(RS::get_singleton()->is_on_render_thread());
		if (fail_resize) {
			return Size2i();
		}
		return backing_size == Size2i() ? p_size : backing_size;
	}
	bool _detach_window(int p_id) override {
		CHECK(RS::get_singleton()->is_on_render_thread());
		detach_count++;
		return !fail_detach;
	}
	void on_detach(bool p_complete) {
		if (p_complete) {
			completed++;
		} else {
			stopped = true;
		}
	}
	void on_resize(Rect2i p_rect) {
		CHECK(p_rect.size == window_get_size(1));
		resize_count++;
	}
	void on_input(const Ref<InputEvent> &p_event) {
		if (Object::cast_to<InputEventScreenTouch>(p_event.ptr())) {
			touches++;
		}
	}
};

TEST_CASE("[DisplayServerEmbedded] Startup consumes the host surface even on failure") {
	CHECK(ClassDB::is_parent_class("DisplayServerEmbedded", "DisplayServer"));
	REQUIRE(ClassDB::get_method("DisplayServerEmbedded", "set_native_surface") != nullptr);
	CHECK(ClassDB::get_method("DisplayServerEmbedded", "set_native_surface")->is_static());
	CHECK(ClassDB::get_method("Window", "set_native_surface") != nullptr);
	CHECK(ClassDB::get_method("Window", "get_native_surface") != nullptr);
	Ref<Surface> surface;
	surface.instantiate();
	DisplayServerEmbedded::set_native_surface(surface);
	CHECK(surface->get_reference_count() == 2);
	Server *server = memnew(Server);
	server->fail_attach = true;
	CHECK(server->start() == ERR_CANT_CREATE);
	CHECK(surface->get_reference_count() == 1);
	CHECK(server->get_window_list().is_empty());
	memdelete(server);
	server = memnew(Server);
	CHECK(server->start() == ERR_CANT_CREATE);
	memdelete(server);
}

TEST_CASE("[DisplayServerEmbedded] Resize, failed detach, retry and stale window ID") {
	memnew(Input);
	Ref<Surface> main_surface;
	main_surface.instantiate();
	DisplayServerEmbedded::set_native_surface(main_surface);
	Server *server = memnew(Server);
	REQUIRE(server->start() == OK);
	CHECK(DisplayServerEmbedded::get_singleton() == server);
	CHECK(server->window_get_size() == Size2i(640, 480));
	CHECK(server->create_native_window(main_surface) == DisplayServerEnums::INVALID_WINDOW_ID);
	Ref<Surface> child;
	child.instantiate();
	REQUIRE(server->create_native_window(child) == 1);
	server->window_set_rect_changed_callback(callable_mp(server, &Server::on_resize), 1);
	server->set_detach_callback(1, callable_mp(server, &Server::on_detach));
	server->resize_window(Size2i(0, 1), 1);
	server->resize_window(Size2i(720, 1280), 1);
	server->resize_window(Size2i(720, 1280), 1);
	CHECK(server->resize_count == 1);
	CHECK(server->window_get_size() == Size2i(640, 480));
	server->fail_detach = true;
	CHECK_FALSE(server->detach_native_surface(1));
	CHECK(server->stopped);
	CHECK_FALSE(server->window_can_draw(1));
	CHECK(server->can_any_window_draw());
	CHECK(child->get_reference_count() == 2);
	CHECK(server->completed == 0);
	server->resize_window(Size2i(1, 1), 1);
	CHECK(server->resize_count == 1);
	server->fail_detach = false;
	CHECK(server->detach_native_surface(1));
	CHECK(child->get_reference_count() == 1);
	CHECK(server->completed == 1);
	CHECK(server->create_native_window(child) == 2);
	CHECK(server->detach_native_surface(1));
	CHECK_FALSE(server->detach_native_surface(int64_t(1) << 32));
	CHECK(server->detach_count == 2);
	server->resize_window(Size2i(1, 1), 1);
	CHECK(server->window_get_size(2) == Size2i(640, 480));
	server->fail_resize = true;
	server->resize_window(Size2i(966, 1806), 2);
	CHECK(server->window_get_size(2) == Size2i(640, 480));
	server->fail_resize = false;
	server->backing_size = Size2i(966, 1805);
	server->resize_window(Size2i(966, 1806), 2);
	CHECK(server->window_get_size(2) == server->backing_size);
	CHECK(server->get_window_list().size() == 2);
	memdelete(server);
	CHECK(main_surface->get_reference_count() == 1);
	CHECK(child->get_reference_count() == 1);
}

TEST_CASE("[SceneTree][DisplayServerEmbedded] Child attachment never resizes the parent on failure") {
	// Replace the fixture's headless server while keeping its scene and dummy renderer.
	CHECK(DisplayServerEmbedded::get_singleton() == nullptr);
	memdelete(DisplayServer::get_singleton());
	Ref<Surface> main_surface;
	main_surface.instantiate();
	DisplayServerEmbedded::set_native_surface(main_surface);
	Server *server = memnew(Server);
	REQUIRE(server->start() == OK);
	Window *root = SceneTree::get_singleton()->get_root();
	Window *window = memnew(Window);
	root->add_child(window);
	window->set_visible(true);
	CHECK(window->is_embedded());
	Ref<Surface> child;
	child.instantiate();
	server->fail_attach = true;
	ERR_PRINT_OFF;
	window->set_native_surface(child);
	ERR_PRINT_ON;
	CHECK(window->get_window_id() == DisplayServerEnums::INVALID_WINDOW_ID);
	CHECK(window->get_native_surface().is_null());
	server->fail_attach = false;
	window->set_native_surface(child);
	CHECK(window->get_window_id() == 1);
	CHECK_FALSE(window->is_embedded());
	CHECK(RS::get_singleton()->viewport_get_update_mode(window->get_viewport_rid()) == RSE::VIEWPORT_UPDATE_WHEN_VISIBLE);
	server->resize_window(Size2i(320, 240), window->get_window_id());
	CHECK(window->get_size() == Size2i(320, 240));
	server->backing_size = Size2i(966, 1805);
	server->resize_window(Size2i(966, 1806), window->get_window_id());
	CHECK(window->get_size() == server->backing_size);
	CHECK(server->window_get_size() == Size2i(640, 480));
	server->window_set_input_event_callback(callable_mp(server, &Server::on_input), 1);
	Ref<InputEventScreenTouch> touch;
	touch.instantiate();
	touch->set_window_id(1);
	touch->set_pressed(true);
	Input::get_singleton()->parse_input_event(touch);
	server->process_events();
	CHECK(server->touches == 1);
	server->fail_detach = true;
	ERR_PRINT_OFF;
	window->set_native_surface(Ref<RenderingNativeSurface>());
	ERR_PRINT_ON;
	CHECK(window->get_native_surface().ptr() == child.ptr());
	CHECK(window->get_window_id() == 1);
	CHECK_FALSE(server->window_can_draw(1));
	CHECK(RS::get_singleton()->viewport_get_update_mode(window->get_viewport_rid()) == RSE::VIEWPORT_UPDATE_DISABLED);
	touch->set_pressed(false);
	Input::get_singleton()->parse_input_event(touch);
	server->process_events();
	CHECK(server->touches == 1);
	server->fail_detach = false;
	window->set_native_surface(Ref<RenderingNativeSurface>());
	CHECK(window->get_native_surface().is_null());
	CHECK(window->is_embedded());
	CHECK(RS::get_singleton()->viewport_get_update_mode(window->get_viewport_rid()) == RSE::VIEWPORT_UPDATE_WHEN_PARENT_VISIBLE);
	CHECK(child->get_reference_count() == 1);
	memdelete(window);
}

} // namespace TestEmbeddedDisplay
