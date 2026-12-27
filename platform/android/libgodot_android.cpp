/**************************************************************************/
/*  libgodot_android.cpp                                                  */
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

#include "libgodot_android.h"

#include "api/java_class_wrapper.h"
#include "java_godot_io_wrapper.h"
#include "jni_utils.h"
#include "os_android.h"
#include "thread_jandroid.h"

#include "core/extension/godot_instance.h"
#include "core/io/libgodot_logger.h"
#include "main/main.h"

static OS_Android *os = nullptr;
static GodotInstance *instance = nullptr;
static JavaClassWrapper *java_class_wrapper = nullptr;

static void cleanup_android_session() {
	GodotIOJavaWrapper *io = os->get_godot_io_java();
	delete os;
	cleanup_android_io(io);
	cleanup_android_class_loader();
	os = nullptr;
}

static void shutdown_engine() {
	memdelete(java_class_wrapper);
	java_class_wrapper = nullptr;
	Main::cleanup(true);
	cleanup_android_session();
}

LIBGODOT_API GDExtensionObjectPtr libgodot_create_godot_instance_android(int p_argc, char *p_argv[], GDExtensionInitializationFunction p_init_func, LogCallbackFunction p_log_func, LogCallbackData p_log_data, JNIEnv *p_env, jobject p_asset_manager, jobject p_net_utils, jobject p_directory_access_handler, jobject p_file_access_handler, jobject p_godot_io_wrapper) {
	ERR_FAIL_COND_V_MSG(os || OS::get_singleton(), nullptr, "Only one Godot setup attempt may be active at a time.");
	ERR_FAIL_COND_V(!p_env || p_argc < 1 || !p_argv || !p_argv[0] || !p_init_func, nullptr);
	JavaVM *jvm = nullptr;
	if (p_env->ExceptionCheck() || p_env->GetJavaVM(&jvm) != JNI_OK) {
		return nullptr;
	}
	init_thread_jandroid(jvm, p_env);
	if (!setup_android_class_loader(p_godot_io_wrapper)) {
		return nullptr;
	}
	GodotIOJavaWrapper *io = setup_android_io(p_env, p_asset_manager, p_net_utils, p_directory_access_handler, p_file_access_handler, p_godot_io_wrapper);
	if (!io) {
		cleanup_android_class_loader();
		return nullptr;
	}

	os = new OS_Android(nullptr, io, false);
	if (p_log_func) {
		os->add_logger(memnew(LibGodotLogger(p_log_func, p_log_data)));
	}
	if (Main::setup(p_argv[0], p_argc - 1, p_argc > 1 ? &p_argv[1] : nullptr, false) != OK) {
		cleanup_android_session();
		return nullptr;
	}

	// Standalone Android creates this in GodotLib.setup() before setup2().
	java_class_wrapper = memnew(JavaClassWrapper);
	GodotInstance *created = memnew(GodotInstance);
	if (p_env->ExceptionCheck() || !created->initialize(p_init_func) || p_env->ExceptionCheck()) {
		// Cleanup can call back into Java. Restore the original exception for the host.
		jthrowable exception = p_env->ExceptionOccurred();
		if (exception) {
			p_env->ExceptionClear();
		}
		memdelete(created);
		shutdown_engine();
		if (exception) {
			p_env->Throw(exception);
			p_env->DeleteLocalRef(exception);
		}
		return nullptr;
	}
	instance = created;
	return (GDExtensionObjectPtr)instance;
}

void libgodot_destroy_godot_instance(GDExtensionObjectPtr p_godot_instance) {
	if (!instance || instance != p_godot_instance) {
		return;
	}
	GodotInstance *current = instance;
	instance = nullptr;
	current->stop();
	memdelete(current);
	shutdown_engine();
}
