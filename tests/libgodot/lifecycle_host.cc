/**************************************************************************/
/*  lifecycle_host.cc                                                     */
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

// Import the fixture with the matching editor first. Passing --path to a
// template requires disable_path_overrides=no in the test library build.
// Run each case in a fresh process with the matching LibGodot library.
// Build separately from the engine. The .cc suffix excludes this executable
// from the engine's recursive .cpp unit-test discovery.
#include "core/extension/libgodot.h"

#include <dlfcn.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>

static GDExtensionInterfaceGetProcAddress get_proc = nullptr;
static std::atomic<const char *> expected_error{ nullptr };
static int level = -1;

static void check(bool p_condition, const char *p_message) {
	if (!p_condition) {
		fprintf(stderr, "FAIL: %s\n", p_message);
		// Failure can occur inside a logger callback while engine locks are held.
		// Running global destructors here can obscure the original failure.
		fflush(stderr);
		std::_Exit(EXIT_FAILURE);
	}
}

static void initialize_level(void *, GDExtensionInitializationLevel p_level) {
	check(int(p_level) == level + 1, "initialize levels in order");
	++level;
}

static void deinitialize_level(void *, GDExtensionInitializationLevel p_level) {
	check(int(p_level) == level, "deinitialize only active levels in reverse order");
	--level;
}

static GDExtensionBool initialize_host(GDExtensionInterfaceGetProcAddress p_get_proc, GDExtensionClassLibraryPtr, GDExtensionInitialization *r_init) {
	get_proc = p_get_proc;
	r_init->minimum_initialization_level = GDEXTENSION_INITIALIZATION_CORE;
	r_init->userdata = nullptr;
	r_init->initialize = initialize_level;
	r_init->deinitialize = deinitialize_level;
	return true;
}

static void log_message(LogCallbackData p_data, const char *p_message, bool p_error) {
	check(p_data == &expected_error && p_message, "log callback context and message");
	if (p_error && strstr(p_message, "ERROR:")) {
		const char *expected = expected_error.exchange(nullptr);
		check(expected && strstr(p_message, expected), p_message);
	}
	fputs(p_message, p_error ? stderr : stdout);
}

static GDExtensionBool reject_host(GDExtensionInterfaceGetProcAddress, GDExtensionClassLibraryPtr, GDExtensionInitialization *) {
	return false;
}

static GDExtensionMethodBindPtr method(const char *p_name, GDExtensionInt p_hash) {
	auto new_name = reinterpret_cast<GDExtensionInterfaceStringNameNewWithUtf8Chars>(get_proc("string_name_new_with_utf8_chars"));
	auto get_destructor = reinterpret_cast<GDExtensionInterfaceVariantGetPtrDestructor>(get_proc("variant_get_ptr_destructor"));
	auto get_method = reinterpret_cast<GDExtensionInterfaceClassdbGetMethodBind>(get_proc("classdb_get_method_bind"));
	check(new_name && get_destructor && get_method, "resolve public interfaces");
	alignas(void *) unsigned char class_name[sizeof(void *)] = {};
	alignas(void *) unsigned char method_name[sizeof(void *)] = {};
	new_name(class_name, "GodotInstance");
	new_name(method_name, p_name);
	GDExtensionMethodBindPtr result = get_method(class_name, method_name, p_hash);
	auto destroy_name = get_destructor(GDEXTENSION_VARIANT_TYPE_STRING_NAME);
	destroy_name(method_name);
	destroy_name(class_name);
	check(result, p_name);
	return result;
}

int main(int p_argc, char **p_argv) {
	check(p_argc == 4, "usage: lifecycle_host <library> <project-directory> <reject|unstarted|stop|destroy>");
	const bool reject = strcmp(p_argv[3], "reject") == 0;
	const bool unstarted = strcmp(p_argv[3], "unstarted") == 0;
	const bool stop = strcmp(p_argv[3], "stop") == 0;
	check(reject || unstarted || stop || strcmp(p_argv[3], "destroy") == 0, "unknown scenario");
	void *library = dlopen(p_argv[1], RTLD_NOW | RTLD_LOCAL);
	if (!library) {
		fprintf(stderr, "%s\n", dlerror());
		return 1;
	}
	auto create = reinterpret_cast<decltype(&libgodot_create_godot_instance)>(dlsym(library, "libgodot_create_godot_instance"));
	auto destroy = reinterpret_cast<decltype(&libgodot_destroy_godot_instance)>(dlsym(library, "libgodot_destroy_godot_instance"));
	check(create && destroy, "resolve factory and destroy symbols");
	char executable[] = "libgodot-lifecycle";
	char headless[] = "--headless";
	char path[] = "--path";
	char *args[] = { executable, headless, path, p_argv[2] };
	destroy(nullptr);
	check(!create(0, nullptr, initialize_host, nullptr, nullptr), "reject missing argv");
	check(!create(4, args, nullptr, nullptr, nullptr), "reject missing initializer");
	if (reject) {
		expected_error = "GDExtension initialization function";
		check(!create(4, args, reject_host, log_message, &expected_error), "reject host initialization");
	} else {
		GDExtensionObjectPtr instance = create(4, args, initialize_host, log_message, &expected_error);
		check(instance && get_proc && level == GDEXTENSION_INITIALIZATION_CORE, "create at core level");
		expected_error = "Only one Godot setup attempt";
		check(!create(4, args, initialize_host, nullptr, nullptr), "reject concurrent instance");
		check(!expected_error.load(), "duplicate create error");
		auto ptrcall = reinterpret_cast<GDExtensionInterfaceObjectMethodBindPtrcall>(get_proc("object_method_bind_ptrcall"));
		check(ptrcall, "resolve ptrcall");
		auto iteration = method("iteration", 2240911060);
		auto is_started = method("is_started", 2240911060);
		auto stop_method = method("stop", 3218959716);
		GDExtensionBool result = false;
		ptrcall(iteration, instance, nullptr, &result);
		check(result, "iteration before start");
		ptrcall(stop_method, instance, nullptr, nullptr);
		if (!unstarted) {
			auto start = method("start", 2240911060);
			ptrcall(start, instance, nullptr, &result);
			check(result, "start instance");
			ptrcall(is_started, instance, nullptr, &result);
			check(result, "started state");
			ptrcall(iteration, instance, nullptr, &result);
			check(!result, "project still running");
			if (stop) {
				ptrcall(stop_method, instance, nullptr, nullptr);
				ptrcall(stop_method, instance, nullptr, nullptr);
				ptrcall(is_started, instance, nullptr, &result);
				check(!result, "stopped state");
				ptrcall(iteration, instance, nullptr, &result);
				check(result, "iteration after stop");
				expected_error = "GodotInstance can only be started once";
				ptrcall(start, instance, nullptr, &result);
				check(!result, "reject repeated start");
			}
		}
		destroy(instance);
		check(level == -1, "all initialized levels released");
	}
	destroy(nullptr);
	check(!expected_error.load(), "expected error delivered to log callback");
	printf("LIBGODOT_LIFECYCLE_OK %s\n", p_argv[3]);
	// Keep the image loaded because Objective-C classes cannot be unloaded.
	return 0;
}
