/**************************************************************************/
/*  jni_method_bindings.h                                                 */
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

#include <jni.h>

#include <initializer_list>

struct JNIMethodBinding {
	jmethodID &id;
	const char *name;
	const char *signature;
};

// Older embedded hosts may omit optional callbacks. Preserve all other JNI failures.
inline jmethodID jni_get_optional_method(JNIEnv *p_env, jobject p_instance, const char *p_name, const char *p_signature) {
	jclass cls = p_env->GetObjectClass(p_instance);
	if (!cls) {
		return nullptr;
	}
	jmethodID method = p_env->GetMethodID(cls, p_name, p_signature);
	p_env->DeleteLocalRef(cls);
	if (!method && p_env->ExceptionCheck()) {
		jthrowable error = p_env->ExceptionOccurred();
		p_env->ExceptionClear();
		jclass missing = p_env->FindClass("java/lang/NoSuchMethodError");
		if (missing && !p_env->IsInstanceOf(error, missing)) {
			p_env->Throw(error);
		}
		p_env->DeleteLocalRef(missing);
		p_env->DeleteLocalRef(error);
	}
	return method;
}

// Keep only the receiver alive. Its class is needed locally during lookup.
// Return with the original Java exception pending on a missing method.
inline jobject jni_bind_methods(JNIEnv *p_env, jobject p_instance, std::initializer_list<JNIMethodBinding> p_methods) {
	jclass cls = p_env->GetObjectClass(p_instance);
	if (!cls) {
		return nullptr;
	}
	for (const JNIMethodBinding &method : p_methods) {
		method.id = p_env->GetMethodID(cls, method.name, method.signature);
		if (!method.id) {
			p_env->DeleteLocalRef(cls);
			return nullptr;
		}
	}
	p_env->DeleteLocalRef(cls);
	return p_env->NewGlobalRef(p_instance);
}
