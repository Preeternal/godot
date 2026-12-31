/**************************************************************************/
/*  jni_bindings_host.cc                                                  */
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

// Build with the host JDK and libjvm. No Android runtime is needed here.
#include "platform/android/jni_method_bindings.h"

#include <cstdio>
#include <cstdlib>

static void check(bool p_ok, const char *p_message) {
	if (!p_ok) {
		fprintf(stderr, "FAIL: %s\n", p_message);
		std::exit(EXIT_FAILURE);
	}
}

int main() {
	JavaVM *vm = nullptr;
	JNIEnv *env = nullptr;
	char check_jni[] = "-Xcheck:jni";
	JavaVMOption option = { check_jni, nullptr };
	JavaVMInitArgs args = { JNI_VERSION_1_8, 1, &option, JNI_FALSE };
	check(JNI_CreateJavaVM(&vm, reinterpret_cast<void **>(&env), &args) == JNI_OK, "start JVM");

	jstring text = env->NewStringUTF("Godot");
	check(text, "create receiver");
	check(!jni_get_optional_method(env, text, "hasPermission", "(Ljava/lang/String;)Z") && !env->ExceptionCheck(), "allow hosts without permission checks");
	jmethodID equals = jni_get_optional_method(env, text, "equalsIgnoreCase", "(Ljava/lang/String;)Z");
	check(equals && !env->ExceptionCheck(), "resolve optional boolean check");
	const jboolean granted = env->CallBooleanMethod(text, equals, text);
	check(!env->ExceptionCheck() && granted == JNI_TRUE, "read optional boolean result");
	const jboolean denied = env->CallBooleanMethod(text, equals, static_cast<jstring>(nullptr));
	check(!env->ExceptionCheck() && denied == JNI_FALSE, "reject a false boolean result");

	jmethodID length = nullptr;
	jmethodID missing = nullptr;
	jmethodID skipped = nullptr;
	const std::initializer_list<JNIMethodBinding> methods = {
		{ length, "length", "()I" },
		{ missing, "missingMethod", "()V" },
		{ skipped, "isEmpty", "()Z" },
	};
	jobject invalid = jni_bind_methods(env, text, methods);
	check(!invalid && length && !missing && !skipped, "stop at the first lookup failure");
	jthrowable exception = env->ExceptionOccurred();
	check(exception, "preserve the Java exception");
	env->ExceptionClear();
	jclass expected = env->FindClass("java/lang/NoSuchMethodError");
	check(expected && env->IsInstanceOf(exception, expected), "report NoSuchMethodError");
	env->DeleteLocalRef(expected);
	env->DeleteLocalRef(exception);

	jobject receiver = jni_bind_methods(env, text, { { length, "length", "()I" } });
	env->DeleteLocalRef(text);
	check(receiver && env->GetObjectRefType(receiver) == JNIGlobalRefType, "retain receiver");
	const jint size = env->CallIntMethod(receiver, length);
	check(!env->ExceptionCheck() && size == 5, "call method after retry");
	env->DeleteGlobalRef(receiver);
	check(vm->DestroyJavaVM() == JNI_OK, "stop JVM");
	puts("LIBGODOT_JNI_BINDINGS_OK");
	return 0;
}
