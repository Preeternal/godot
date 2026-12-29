"""Exercise the embedded EAGL allocator on a booted arm64 iOS Simulator."""

import argparse
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

# Keep the real layer, context and GL calls. Only the surrounding engine types are stand-ins.
FIXTURE = r"""
#import <OpenGLES/ES3/gl.h>
#import <OpenGLES/EAGL.h>
#import <QuartzCore/QuartzCore.h>
#include <cassert>
#include <cstdio>

#define ERR_FAIL_COND_V(c, v) if (c) return v
#define ERR_FAIL_COND_V_MSG(c, v, m) if (c) { std::puts(m); return v; }
#define ERR_FAIL_V_MSG(v, m) { std::puts(m); return v; }

struct Size2i {
    int x, y;
    Size2i(int w = 0, int h = 0) : x(w), y(h) {}
};
namespace GLES3 { struct TextureStorage { static inline GLuint system_fbo = 0; }; }

struct DisplayServerEmbeddedIOS {
    EAGLContext *context;
    int current = -1;
"""

CHECKS = r"""
int main() {
    @autoreleasepool {
        DisplayServerEmbeddedIOS server;
        server.context = [[EAGLContext alloc] initWithAPI:kEAGLRenderingAPIOpenGLES3];
        assert(server.context);
        CAEAGLLayer *layers[] = { [CAEAGLLayer layer], [CAEAGLLayer layer] };
        DisplayServerEmbeddedIOS::Framebuffer buffers[2];
        for (int step = 0; step < 8; ++step) {
            const int id = step % 2;
            const int width = 90 + id * 30;
            const int height = step < 2 || step >= 6 ? 180 : 120 + step;
            CAEAGLLayer *layer = layers[id];
            layer.bounds = CGRectMake(0, 0, width, height);
            layer.contentsScale = 3;
            auto &buffer = buffers[id];
            buffer.layer = (__bridge void *)layer;
            const GLuint previous = buffer.color;
            const Size2i size = server._allocate_framebuffer(id, buffer);
            std::printf("window %d: expected %dx%d, got %dx%d\n", id, width * 3, height * 3, size.x, size.y);
            assert(size.x == width * 3 && size.y == height * 3);
            assert(buffer.color && (!previous || previous == buffer.color));
            assert(buffer.color != buffers[1 - id].color);
            assert(server.current == id && GLES3::TextureStorage::system_fbo == buffer.framebuffer);
            GLint bound = 0;
            glGetIntegerv(GL_FRAMEBUFFER_BINDING, &bound);
            assert(GLuint(bound) == buffer.framebuffer);
            assert(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
            glBindRenderbuffer(GL_RENDERBUFFER, buffer.depth);
            GLint depth_width = 0, depth_height = 0;
            glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_WIDTH, &depth_width);
            glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_HEIGHT, &depth_height);
            assert(depth_width == size.x && depth_height == size.y);
            glBindRenderbuffer(GL_RENDERBUFFER, buffer.color);
            assert([server.context presentRenderbuffer:GL_RENDERBUFFER]);
            assert(glGetError() == GL_NO_ERROR);
        }
        for (auto &buffer : buffers) {
            buffer.clear();
        }
        std::puts("LIBGODOT_EAGL_RESIZE_OK");
    }
}
"""


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("device", help="Booted Simulator UDID or 'booted'")
    args = parser.parse_args()

    source = (ROOT / "platform/ios/display_server_embedded_ios.mm").read_text()
    start = source.index("struct Framebuffer {")
    frame = source[start : source.index("};", start) + 2]
    start = source.index("Size2i _allocate_framebuffer(", start)
    method = source[start : source.index(";", start) + 1]
    start = source.index("Size2i DisplayServerEmbeddedIOS::_allocate_framebuffer(")
    definition = source[start : source.index("\n}", start) + 2]
    program = "\n".join([FIXTURE, frame, method, "};", definition, CHECKS])
    with tempfile.TemporaryDirectory() as directory:
        binary = Path(directory) / "drawables"
        compiler = "xcrun --sdk iphonesimulator clang++ -target arm64-apple-ios15.0-simulator".split()
        flags = "-std=c++17 -fobjc-arc -Wno-deprecated-declarations -UNDEBUG".split()
        frameworks = "-framework OpenGLES -framework Foundation -framework QuartzCore".split()
        subprocess.run(
            [*compiler, *flags, *frameworks, "-x", "objective-c++", "-", "-o", binary],
            input=program,
            text=True,
            check=True,
        )
        subprocess.run(["xcrun", "simctl", "spawn", args.device, binary], check=True)


if __name__ == "__main__":
    main()
