"""Run one service check with two projects in the same headless LibGodot process."""

import argparse
import shutil
import subprocess
import tempfile
from pathlib import Path

MIX_RATE = """extends Node

func _ready() -> void:
    var expected := int(ProjectSettings.get_setting("audio/driver/mix_rate"))
    var actual := int(AudioServer.get_mix_rate())
    if AudioServer.get_driver_name() != "Dummy":
        push_error("Expected Dummy audio driver")
        return
    if actual != expected:
        push_error("Dummy expected %d Hz, got %d Hz" % [expected, actual])
        return
    print("LIBGODOT_SCENE_READY ", expected)
"""

CORE_MIDI = """extends Node

func _ready() -> void:
    OS.open_midi_inputs()
    print("LIBGODOT_SCENE_READY MIDI")
"""


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host", type=Path)
    parser.add_argument("library", type=Path)
    parser.add_argument("project", type=Path, help="Imported tests/libgodot/project directory")
    parser.add_argument("service", choices=("dummy", "coremidi"), help="CoreMIDI requires a macOS build")
    parser.add_argument("--unstarted", action="store_true", help="Destroy the first instance before start()")
    args = parser.parse_args()

    # Reuse the imported script cache without changing the original project.
    with tempfile.TemporaryDirectory() as directory:
        first = shutil.copytree(args.project, Path(directory) / "first")
        second = shutil.copytree(args.project, Path(directory) / "second")
        if args.service == "dummy":
            for project, rate in [(first, 44100), (second, 48000)]:
                with (project / "project.godot").open("a", encoding="utf-8") as config:
                    config.write(f"\n[audio]\ndriver/mix_rate={rate}\n")
                (project / "lifecycle.gd").write_text(MIX_RATE, encoding="utf-8")
            marker = "LIBGODOT_SCENE_READY 48000"
        else:
            (first / "lifecycle.gd").write_text(
                'extends Node\nfunc _ready() -> void:\n    print("LIBGODOT_SCENE_READY")\n', encoding="utf-8"
            )
            (second / "lifecycle.gd").write_text(CORE_MIDI, encoding="utf-8")
            marker = "LIBGODOT_SCENE_READY MIDI"

        scenario = "unstarted" if args.unstarted else "destroy"
        result = subprocess.run(
            [args.host.resolve(), args.library.resolve(), first, scenario, second],
            stdout=subprocess.PIPE,
            text=True,
            timeout=60,
        )
        print(result.stdout, end="")
        if result.returncode:
            return result.returncode
        if marker not in result.stdout:
            parser.error("The second project did not run its service check")
        return 0


if __name__ == "__main__":
    raise SystemExit(main())
