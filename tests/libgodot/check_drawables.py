"""Compile Android embedded display methods against host EGL and Vulkan fixtures."""

import os
import shlex
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

FIXTURE = r"""
#define GLES3_ENABLED
#define VULKAN_ENABLED
#define memnew(T) new T
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

using String = std::string;
template <class T> using Vector = std::vector<T>;

struct Size2i {
    int x = 0, y = 0;
    Size2i() = default;
    Size2i(int w, int h) : x(w), y(h) {}
    bool operator==(Size2i other) const { return x == other.x && y == other.y; }
};
using EGLSurface = int;
using EGLint = int;
constexpr int EGL_NO_SURFACE = 0, EGL_WIDTH = 1, EGL_HEIGHT = 2, EGL_NO_CONTEXT = 0, EGL_DRAW = 3;
namespace DisplayServerEnums { constexpr int MAIN_WINDOW_ID = 0, INVALID_WINDOW_ID = -1; }
struct ANativeWindow { EGLSurface target; };
struct RenderingNativeSurface {
    ANativeWindow *window;
    bool is_null() const { return !window; }
    const RenderingNativeSurface *operator->() const { return this; }
    ANativeWindow *get_native_id() const { return window; }
    uint32_t get_width() const { return 640; }
    uint32_t get_height() const { return 480; }
};
using RenderingNativeSurfaceAndroid = RenderingNativeSurface;
template <class T> using Ref = T;
EGLSurface eglCreateWindowSurface(int, int, ANativeWindow *window, void *) { return window->target; }
EGLSurface destroyed = EGL_NO_SURFACE;
bool eglDestroySurface(int, EGLSurface surface) { destroyed = surface; return true; }
void glFinish() {}
EGLSurface eglGetCurrentSurface(int) { return EGL_NO_SURFACE; }
std::map<int, Size2i> pixels{{11, {1076, 805}}, {12, {320, 240}}};
int queries = 0, fail_attribute = 0, errors = 0;
bool eglQuerySurface(int display, EGLSurface surface, int attribute, EGLint *value) {
    assert(display == 7);
    ++queries;
    if (attribute == fail_attribute) {
        return false;
    }
    const Size2i size = pixels.at(surface);
    assert(attribute == EGL_WIDTH || attribute == EGL_HEIGHT);
    *value = attribute == EGL_WIDTH ? size.x : size.y;
    return true;
}
int eglGetError() { ++errors; return 0x300d; }
int vformat(const char *, int error) { return error; }
#define ERR_FAIL_V_MSG(value, message) do { (void)(message); return value; } while (0)
#define ERR_FAIL_COND_V_MSG(condition, value, message) do { if (condition) return value; } while (0)

struct Surfaces : std::map<int, EGLSurface> {
    void insert(int id, EGLSurface surface) { emplace(id, surface); }
    EGLSurface operator[](int id) const { return at(id); }
};
constexpr int OK = 0;
struct RenderingContextDriverVulkanAndroid {
    struct WindowPlatformData { ANativeWindow *window; };
    std::map<int, ANativeWindow *> windows;
    std::map<int, Size2i> sizes;
    std::map<int, int> modes;
    std::map<int, bool> screens;
    int window_create(int id, WindowPlatformData *data) {
        if (!data->window->target) return 1;
        assert(windows.emplace(id, data->window).second);
        return OK;
    }
    void window_set_size(int id, int w, int h) { assert(windows.count(id)); sizes[id] = {w, h}; }
    void window_set_vsync_mode(int id, int mode) { assert(windows.count(id)); modes[id] = mode; }
    void window_destroy(int id) {
        assert(!screens.count(id) && windows.erase(id));
        sizes.erase(id);
        modes.erase(id);
    }
};
struct RenderingDevice {
    RenderingContextDriverVulkanAndroid *driver = nullptr;
    bool fail_create = false, fail_free = false;
    int initialize(RenderingContextDriverVulkanAndroid *ctx, int id) {
        assert(id == 0 && ctx->windows.count(id));
        driver = ctx;
        return OK;
    }
    int screen_create(int id) {
        assert(driver->sizes.at(id) == Size2i(640, 480) && driver->modes.at(id) == 2);
        if (fail_create) return 1;
        assert(driver->screens.emplace(id, true).second);
        return OK;
    }
    int screen_free(int id) {
        assert(driver->windows.count(id));
        if (fail_free) return 1;
        assert(driver->screens.erase(id));
        return OK;
    }
};
struct DisplayServerEmbedded {
    Size2i window_get_size(int) const { return {640, 480}; }
};
struct DisplayServerEmbeddedAndroid : DisplayServerEmbedded {
    int display = 7, config = 1, context = EGL_NO_CONTEXT;
    EGLSurface offscreen = EGL_NO_SURFACE;
    RenderingContextDriverVulkanAndroid *vulkan = nullptr;
    RenderingDevice *device = nullptr;
    int vsync = 2;
    Surfaces surfaces;
    int stopped = -1;
    bool _initialize_egl() { assert(!vulkan); context = 1; return true; }
    bool _make_current(EGLSurface) { assert(!vulkan); return true; }
    static Vector<String> _get_drivers();
    bool _attach_window(int, const Ref<RenderingNativeSurface> &, Size2i &);
    Size2i _resize_window(int, const Size2i &);
    bool _detach_window(int);
    void gl_window_make_current(int);
    bool window_can_draw(int id) const { return id != stopped && (vulkan ? vulkan->screens.count(id) : surfaces.count(id)); }
    Size2i _get_surface_size(EGLSurface p_surface) const;
    Size2i window_get_size(int p_window) const;
};
"""

CHECKS = r"""
int main() {
    assert((DisplayServerEmbeddedAndroid::_get_drivers() == Vector<String>{"opengl3", "vulkan"}));
    DisplayServerEmbeddedAndroid server;
    ANativeWindow main_window{11}, child{12};
    Size2i initial;
    assert(server._attach_window(0, {&main_window}, initial));
    const Size2i first = server.window_get_size(0);
    std::printf("Main drawable: %dx%d\n", first.x, first.y);
    if (!(first == Size2i(1076, 805))) {
        return 1;
    }
    assert(initial == first);
    assert(server._attach_window(4, {&child}, initial));
    assert(server.window_get_size(4) == Size2i(320, 240));
    pixels.at(11) = Size2i(805, 1076);
    assert(server.window_get_size(0) == Size2i(805, 1076));

    const int before = queries;
    server.stopped = 4;
    assert(server.window_get_size(4) == Size2i());
    server.surfaces.erase(4);
    assert(server.window_get_size(4) == Size2i());
    assert(server.window_get_size(-1) == Size2i());
    assert(queries == before);
    assert(server._attach_window(5, {&child}, initial));
    assert(server.window_get_size(5) == Size2i(320, 240));

    fail_attribute = EGL_WIDTH;
    assert(server.window_get_size(0) == Size2i());
    fail_attribute = EGL_HEIGHT;
    assert(server.window_get_size(0) == Size2i());
    assert(errors == 2);
    ANativeWindow invalid{13};
    pixels.emplace(13, Size2i(320, 240));
    assert(!server._attach_window(6, {&invalid}, initial));
    assert(destroyed == 13 && !server.surfaces.count(6));
    fail_attribute = 0;
    pixels.at(13) = Size2i(0, 240);
    destroyed = EGL_NO_SURFACE;
    assert(!server._attach_window(6, {&invalid}, initial));
    assert(destroyed == 13 && !server.surfaces.count(6));
    assert(server.window_get_size(0) == Size2i(805, 1076));
    std::puts("LIBGODOT_EGL_DRAWABLE_OK");

    RenderingContextDriverVulkanAndroid driver;
    DisplayServerEmbeddedAndroid vk;
    vk.vulkan = &driver;
    ANativeWindow lost{0};
    assert(!vk._attach_window(0, {&lost}, initial));
    assert(!vk.device && driver.windows.empty());
    assert(vk._attach_window(0, {&main_window}, initial));
    assert(initial == Size2i(640, 480) && driver.windows.at(0) == &main_window);
    vk.gl_window_make_current(0);
    assert(vk.window_get_size(0) == initial);
    RenderingDevice *device = vk.device;
    device->fail_create = true;
    assert(!vk._attach_window(4, {&child}, initial));
    assert(!driver.windows.count(4) && driver.screens.count(0));
    device->fail_create = false;
    assert(vk._attach_window(4, {&child}, initial));
    assert(vk.device == device && driver.windows.at(4) == &child);
    assert(vk._resize_window(4, {805, 1076}) == Size2i(805, 1076));
    assert(driver.sizes.at(4) == Size2i(805, 1076) && driver.sizes.at(0) == initial);
    device->fail_free = true;
    assert(!vk._detach_window(4) && driver.windows.count(4) && driver.screens.count(4));
    device->fail_free = false;
    assert(vk._detach_window(4) && !driver.windows.count(4));
    assert(vk._attach_window(5, {&child}, initial));
    assert(vk._detach_window(0) && driver.screens.count(5));
    assert(vk._detach_window(5) && driver.windows.empty() && driver.screens.empty());
    delete device;
    std::puts("LIBGODOT_VULKAN_WINDOW_OK");
}
"""


def main() -> None:
    source = (ROOT / "platform/android/display_server_embedded_android.cpp").read_text()
    methods = []
    for name in (
        "_get_drivers",
        "_get_surface_size",
        "window_get_size",
        "_attach_window",
        "_resize_window",
        "_detach_window",
        "gl_window_make_current",
    ):
        start = source.rindex("\n", 0, source.index(f"DisplayServerEmbeddedAndroid::{name}(")) + 1
        methods.append(source[start : source.index("\n}", start) + 2])

    with tempfile.TemporaryDirectory() as directory:
        binary = Path(directory) / "drawables"
        compiler = shlex.split(os.environ.get("CXX", "c++"))
        subprocess.run(
            [*compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror", "-UNDEBUG", "-x", "c++", "-", "-o", binary],
            input="\n".join([FIXTURE, *methods, CHECKS]),
            text=True,
            check=True,
        )
        subprocess.run([binary], check=True)


if __name__ == "__main__":
    main()
