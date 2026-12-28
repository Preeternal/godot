"""Check the lifecycle and mobile host bindings in the Godot 4.8 editor API dump."""

import argparse
import json
from pathlib import Path
from typing import Any

# Existing godot-cpp callers resolve these hashes. Hashes alone do not distinguish
# a native pointer from a 32-bit dimension, so check the exact integer metadata.
MethodContract = tuple[int, str | None, tuple[str, ...], bool]
CONTRACT: dict[str, dict[str, MethodContract]] = {
    "GodotInstance": {
        **{name: (2240911060, "bool", (), False) for name in ("start", "is_started", "iteration")},
        **{name: (3218959716, None, (), False) for name in ("stop", "focus_in", "focus_out", "pause", "resume")},
    },
    "DisplayServerEmbedded": {
        "set_native_surface": (2894024005, None, ("RenderingNativeSurface",), True),
        "get_singleton": (287655567, "DisplayServerEmbedded", (), True),
        "resize_window": (3200960707, None, ("Vector2i", "int32"), False),
        "detach_native_surface": (3067735520, "bool", ("int64",), False),
    },
    "Window": {
        "set_native_surface": (2894024005, None, ("RenderingNativeSurface",), False),
        "get_native_surface": (1517110549, "RenderingNativeSurface", (), False),
    },
    "RenderingNativeSurfaceAndroid": {
        "create": (2917955269, "RenderingNativeSurfaceAndroid", ("uint64", "uint32", "uint32"), True),
        "get_window": (3905245786, "uint64", (), False),
        "get_width": (3905245786, "uint32", (), False),
        "get_height": (3905245786, "uint32", (), False),
    },
    "RenderingNativeSurfaceApple": {
        "create": (4233771684, "RenderingNativeSurfaceApple", ("uint64",), True),
        "get_layer": (2455072627, "uint64", (), False),
    },
}


def binding_type(value: dict[str, Any]) -> str | None:
    return value["meta"] if value.get("type") == "int" else value.get("type")


def validate_api(api: dict[str, Any]) -> list[str]:
    if (api["header"]["version_major"], api["header"]["version_minor"]) != (4, 8):
        raise ValueError("Expected a Godot 4.8 API dump")
    classes = {entry["name"]: entry for entry in api["classes"]}
    for name, parent, refcounted in (
        ("GodotInstance", "Object", False),
        ("DisplayServerEmbedded", "DisplayServer", False),
        ("RenderingNativeSurface", "RefCounted", True),
        ("RenderingNativeSurfaceAndroid", "RenderingNativeSurface", True),
        ("RenderingNativeSurfaceApple", "RenderingNativeSurface", True),
    ):
        entry = classes[name]
        if entry["inherits"] != parent or entry["is_refcounted"] != refcounted:
            raise ValueError(f"{name}: unexpected base class or ownership")

    checked = []
    for class_name, methods in CONTRACT.items():
        actual_methods = {entry["name"]: entry for entry in classes[class_name]["methods"]}
        for name, expected in methods.items():
            entry = actual_methods[name]
            arguments = tuple(binding_type(arg) for arg in entry.get("arguments", []))
            actual = (entry["hash"], binding_type(entry.get("return_value", {})), arguments, entry["is_static"])
            if actual != expected:
                raise ValueError(f"{class_name}.{name}: expected {expected}, got {actual}")
            checked.append(f"{class_name}.{name}")
    return checked


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("api", type=Path)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    try:
        checked = validate_api(json.loads(args.api.read_text()))
    except (KeyError, ValueError) as error:
        parser.exit(1, f"LibGodot API contract failed: {error}\n")
    if args.output:
        args.output.write_text(json.dumps({"checked_methods": checked}, indent=2) + "\n")
    print(f"LibGodot API contract: PASS ({len(checked)} methods)")


if __name__ == "__main__":
    main()
