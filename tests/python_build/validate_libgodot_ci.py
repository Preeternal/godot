"""Exercise CI contract validators without building the engine or downloading tools."""

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tests/libgodot"))

from check_library import library_manifest

ROOT = Path(__file__).resolve().parents[2]
HELPERS = ROOT / "tests/libgodot"
APPLE_EXPORTS = [
    "libgodot_create_godot_instance",
    "libgodot_create_godot_instance_with_logger",
    "libgodot_destroy_godot_instance",
]


class LibraryContract(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.library = self.root / "libgodot.dylib"
        self.library.write_bytes(b"library fixture")
        self.symbols = self.root / "symbols.txt"
        self.symbols.write_text("".join(f"0000 T _{name}\n" for name in APPLE_EXPORTS))

    def test_defined_c_exports(self):
        result = library_manifest(self.library, self.symbols, "macos", "a" * 40, "template_debug", "shared_library")
        self.assertEqual(result["exports"], APPLE_EXPORTS)

    def test_ios_archive_requires_public_sdl_definitions(self):
        exports = self.symbols.read_text()
        sdl = {"SDL_IsTablet", "SDL_IsTV"}
        for missing in (sdl, {"SDL_IsTablet"}, {"SDL_IsTV"}):
            with self.subTest(missing=missing):
                self.symbols.write_text(
                    exports
                    + "".join(f"0000 T _{name}\n" for name in sorted(sdl - missing))
                    + "".join(f"         U _{name}\n" for name in sorted(missing))
                )
                with self.assertRaisesRegex(ValueError, "Missing defined iOS SDL symbols"):
                    library_manifest(
                        self.library, self.symbols, "ios", "a" * 40, "template_release", "static_library", True
                    )
        self.symbols.write_text(exports + "".join(f"0000 T _{name}\n" for name in sorted(sdl)))
        result = library_manifest(
            self.library, self.symbols, "ios", "a" * 40, "template_release", "static_library", True
        )
        self.assertEqual(result["ios_sdl_symbols"], sorted(sdl))
        self.assertEqual(result["exports"], APPLE_EXPORTS)

    def test_ios_referenced_device_helpers_need_definitions(self):
        exports = self.symbols.read_text() + "0000 T _SDL_IsTablet\n0000 T _SDL_IsTV\n"
        for helper in ("SDL_IsIPad", "SDL_IsAppleTV"):
            with self.subTest(helper=helper):
                self.symbols.write_text(exports + f" U _{helper}\n")
                with self.assertRaisesRegex(ValueError, helper):
                    library_manifest(
                        self.library, self.symbols, "ios", "a" * 40, "template_release", "static_library", True
                    )
                self.symbols.write_text(exports + f" U _{helper}\n0000 T _{helper}\n")
                result = library_manifest(
                    self.library, self.symbols, "ios", "a" * 40, "template_release", "static_library", True
                )
                self.assertIn(helper, result["ios_sdl_symbols"])

    def test_undefined_or_mangled_exports_fail(self):
        exports = self.symbols.read_text()
        for name in APPLE_EXPORTS:
            for replacement in ("", f"U _{name}", f"T __Z_{name}"):
                with self.subTest(name=name, replacement=replacement):
                    self.symbols.write_text(exports.replace(f"T _{name}\n", f"{replacement}\n"))
                    with self.assertRaisesRegex(ValueError, name):
                        library_manifest(
                            self.library, self.symbols, "macos", "a" * 40, "template_debug", "shared_library"
                        )

    def test_android_uses_platform_entry_point(self):
        with self.assertRaises(ValueError):
            library_manifest(self.library, self.symbols, "android", "a" * 40, "template_release", "shared_library")
        self.symbols.write_text(
            "0000 T libgodot_create_godot_instance_android\n0010 T libgodot_destroy_godot_instance\n"
        )
        self.assertEqual(
            library_manifest(self.library, self.symbols, "android", "a" * 40, "template_release", "shared_library")[
                "platform"
            ],
            "android",
        )

    def test_cli_rejects_other_revision_or_changed_binary(self):
        command = [
            sys.executable,
            str(HELPERS / "check_library.py"),
            "--platform",
            "macos",
            "--target",
            "template_debug",
            "--library-type",
            "shared_library",
            "--library",
            str(self.library),
            "--symbols",
            str(self.symbols),
            "--manifest",
            str(self.root / "manifest.json"),
            "--revision",
            "a" * 40,
        ]
        self.assertEqual(subprocess.run(command, capture_output=True).returncode, 0)
        self.assertEqual(subprocess.run(command + ["--verify"], capture_output=True).returncode, 0)
        command[-1] = "b" * 40
        self.assertNotEqual(subprocess.run(command + ["--verify"], capture_output=True).returncode, 0)
        command[-1] = "a" * 40
        self.library.write_bytes(b"different library")
        self.assertNotEqual(subprocess.run(command + ["--verify"], capture_output=True).returncode, 0)


if __name__ == "__main__":
    unittest.main()
