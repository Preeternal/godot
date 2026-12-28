/**************************************************************************/
/*  display_server_embedded.cpp                                           */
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

#include "display_server_embedded.h"

#include "core/input/input.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "servers/display/native_menu.h"
#include "servers/rendering/rendering_server.h"

Ref<RenderingNativeSurface> DisplayServerEmbedded::pending_surface;

// Finish any frame reading the window table before changing its entries.
static void sync_embedded_windows() {
	RenderingServer *rs = RenderingServer::get_singleton();
	if (rs && !rs->is_on_render_thread()) {
		rs->sync();
	}
}

void DisplayServerEmbedded::_bind_methods() {
	ClassDB::bind_static_method("DisplayServerEmbedded", D_METHOD("set_native_surface", "native_surface"), &DisplayServerEmbedded::set_native_surface);
	ClassDB::bind_static_method("DisplayServerEmbedded", D_METHOD("get_singleton"), &DisplayServerEmbedded::get_singleton);
	ClassDB::bind_method(D_METHOD("resize_window", "size", "id"), &DisplayServerEmbedded::resize_window);
	ClassDB::bind_method(D_METHOD("detach_native_surface", "window_id"), &DisplayServerEmbedded::detach_native_surface);
}

DisplayServerEmbedded *DisplayServerEmbedded::get_singleton() {
	return Object::cast_to<DisplayServerEmbedded>(DisplayServer::get_singleton());
}

void DisplayServerEmbedded::set_native_surface(const Ref<RenderingNativeSurface> &p_surface) {
	ERR_FAIL_COND(p_surface.is_valid() && DisplayServer::get_singleton());
	pending_surface = p_surface;
}

Error DisplayServerEmbedded::initialize() {
	// A failed start must not supply the window for a later instance.
	Ref<RenderingNativeSurface> surface = pending_surface;
	pending_surface.unref();
	if (surface.is_null() || create_native_window(surface) != DisplayServerEnums::MAIN_WINDOW_ID) {
		return ERR_CANT_CREATE;
	}
	native_menu = memnew(NativeMenu);
	Input::get_singleton()->set_event_dispatch_function(_dispatch_input_events);
	return OK;
}

DisplayServerEmbedded::~DisplayServerEmbedded() {
	if (native_menu) {
		memdelete(native_menu);
	}
}

void DisplayServerEmbedded::_run_on_render_thread(const Callable &p_operation) {
	RenderingServer *rs = RenderingServer::get_singleton();
	if (!rs) {
		// The main surface is needed before the renderer starts.
		p_operation.call();
		return;
	}
	rs->call_on_render_thread(p_operation);
	sync_embedded_windows();
}

void DisplayServerEmbedded::_attach_on_render_thread(int p_id) {
	WindowData &window = windows[p_id];
	if (_attach_window(p_id, window.surface, window.size)) {
		window.state = WindowData::ACTIVE;
	}
}

DisplayServerEnums::WindowID DisplayServerEmbedded::create_native_window(const Ref<RenderingNativeSurface> &p_surface) {
	ERR_FAIL_COND_V(!Thread::is_main_thread(), DisplayServerEnums::INVALID_WINDOW_ID);
	if (p_surface.is_null() || !p_surface->get_native_id()) {
		return DisplayServerEnums::INVALID_WINDOW_ID;
	}
	for (const KeyValue<int, WindowData> &entry : windows) {
		if (entry.value.surface->get_native_id() == p_surface->get_native_id()) {
			return DisplayServerEnums::INVALID_WINDOW_ID;
		}
	}
	sync_embedded_windows();
	WindowData &window = windows[next_id];
	window.surface = p_surface;
	_run_on_render_thread(callable_mp(this, &DisplayServerEmbedded::_attach_on_render_thread).bind(next_id));
	if (window.state != WindowData::ACTIVE) {
		windows.erase(next_id);
		return DisplayServerEnums::INVALID_WINDOW_ID;
	}
	return next_id++;
}

void DisplayServerEmbedded::set_detach_callback(int p_id, const Callable &p_callback) {
	ERR_FAIL_COND(!windows.has(p_id));
	windows[p_id].detach = p_callback;
}

void DisplayServerEmbedded::_detach_on_render_thread(int p_id) {
	windows[p_id].state = _detach_window(p_id) ? WindowData::DETACHED : WindowData::STOPPED;
}

bool DisplayServerEmbedded::detach_native_surface(int64_t p_window_id) {
	ERR_FAIL_COND_V(!Thread::is_main_thread(), false);
	if (p_window_id < 0 || p_window_id >= next_id) {
		return false;
	}
	const int id = int(p_window_id);
	WindowData *window = windows.getptr(id);
	if (!window) {
		return true; // IDs are never reused within an instance.
	}
	if (window->state == WindowData::DETACHING) {
		return false;
	}
	sync_embedded_windows();
	const Callable callback = window->detach;
	window->state = WindowData::DETACHING;
	if (callback.is_valid()) {
		callback.call(false);
	}
	// Queue behind viewport deactivation. Keep the native reference and
	// reject input and resizes on failure until the host retries.
	_run_on_render_thread(callable_mp(this, &DisplayServerEmbedded::_detach_on_render_thread).bind(id));
	if (window->state != WindowData::DETACHED) {
		return false;
	}
	windows.erase(id);
	if (callback.is_valid()) {
		callback.call(true);
	}
	return true;
}

void DisplayServerEmbedded::_resize_on_render_thread(int p_id, Size2i p_size) {
	const Size2i actual = _resize_window(p_id, p_size);
	if (actual.x > 0 && actual.y > 0) {
		windows[p_id].size = actual;
	}
}

void DisplayServerEmbedded::resize_window(const Size2i &p_size, int p_id) {
	ERR_FAIL_COND(!Thread::is_main_thread());
	WindowData *window = windows.getptr(p_id);
	if (!window || window->state != WindowData::ACTIVE || p_size.x <= 0 || p_size.y <= 0 || p_size == window->size) {
		return;
	}
	const Size2i previous = window->size;
	_run_on_render_thread(callable_mp(this, &DisplayServerEmbedded::_resize_on_render_thread).bind(p_id, p_size));
	if (window->size == previous) {
		return;
	}
	const Callable callback = window->rect_changed;
	if (callback.is_valid()) {
		callback.call(Rect2i(Point2i(), window->size));
	}
}

void DisplayServerEmbedded::_dispatch_input_events(const Ref<InputEvent> &p_event) {
	DisplayServerEmbedded *server = get_singleton();
	if (!server) {
		return;
	}
	Ref<InputEventFromWindow> event = p_event;
	const int64_t id = event.is_valid() ? event->get_window_id() : int64_t(DisplayServerEnums::MAIN_WINDOW_ID);
	if (id < 0 || id >= server->next_id) {
		return;
	}
	if (server->window_can_draw(int(id))) {
		const Callable callback = server->windows[int(id)].input;
		if (callback.is_valid()) {
			callback.call(p_event);
		}
	}
}

void DisplayServerEmbedded::process_events() {
	Input::get_singleton()->flush_buffered_events();
}

Vector<DisplayServerEnums::WindowID> DisplayServerEmbedded::get_window_list() const {
	Vector<int> ids;
	for (const KeyValue<int, WindowData> &entry : windows) {
		ids.push_back(entry.key);
	}
	return ids;
}

void DisplayServerEmbedded::window_attach_instance_id(ObjectID p_instance, int p_window) {
	ERR_FAIL_COND(!windows.has(p_window));
	windows[p_window].instance = p_instance;
}

ObjectID DisplayServerEmbedded::window_get_attached_instance_id(int p_window) const {
	const WindowData *window = windows.getptr(p_window);
	return window ? window->instance : ObjectID();
}

void DisplayServerEmbedded::window_set_rect_changed_callback(const Callable &p_callable, int p_window) {
	ERR_FAIL_COND(!windows.has(p_window));
	windows[p_window].rect_changed = p_callable;
}

void DisplayServerEmbedded::window_set_input_event_callback(const Callable &p_callable, int p_window) {
	ERR_FAIL_COND(!windows.has(p_window));
	windows[p_window].input = p_callable;
}

Size2i DisplayServerEmbedded::window_get_size(int p_window) const {
	const WindowData *window = windows.getptr(p_window);
	return window ? window->size : Size2i();
}

bool DisplayServerEmbedded::window_can_draw(int p_window) const {
	const WindowData *window = windows.getptr(p_window);
	return window && window->state == WindowData::ACTIVE;
}

bool DisplayServerEmbedded::can_any_window_draw() const {
	for (const KeyValue<int, WindowData> &entry : windows) {
		if (entry.value.state == WindowData::ACTIVE) {
			return true;
		}
	}
	return false;
}
