/**************************************************************************/
/*  test_base_material_3d.cpp                                             */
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

TEST_FORCE_LINK(test_base_material_3d)

#ifndef _3D_DISABLED

#include "scene/resources/material.h"

namespace TestBaseMaterial3D {

TEST_CASE("[SceneTree][BaseMaterial3D] Transparency changes reuse the last two shaders") {
	Ref<StandardMaterial3D> material;
	material.instantiate();
	material->set_cull_mode(BaseMaterial3D::CULL_FRONT);
	const RID opaque = material->get_shader_rid();
	material->set_transparency(BaseMaterial3D::TRANSPARENCY_ALPHA);
	const RID alpha = material->get_shader_rid();
	CHECK(opaque.is_valid());
	CHECK(alpha.is_valid());
	CHECK(opaque != alpha);

	for (int i = 0; i < 3; i++) {
		material->set_transparency(BaseMaterial3D::TRANSPARENCY_DISABLED);
		CHECK(material->get_shader_rid() == opaque);
		material->set_transparency(BaseMaterial3D::TRANSPARENCY_ALPHA);
		CHECK(material->get_shader_rid() == alpha);
	}

	Ref<StandardMaterial3D> other;
	other.instantiate();
	other->set_cull_mode(BaseMaterial3D::CULL_FRONT);
	CHECK(other->get_shader_rid() == opaque);
	material.unref();
	other->set_transparency(BaseMaterial3D::TRANSPARENCY_ALPHA);
	CHECK(other->get_shader_rid() != alpha);
	other->set_transparency(BaseMaterial3D::TRANSPARENCY_DISABLED);
	CHECK(other->get_shader_rid() == opaque);

	other->set_cull_mode(BaseMaterial3D::CULL_BACK);
	CHECK(other->get_shader_rid() != opaque);
	other->set_cull_mode(BaseMaterial3D::CULL_FRONT);
	CHECK(other->get_shader_rid() != opaque);
}

} // namespace TestBaseMaterial3D

#endif // _3D_DISABLED
