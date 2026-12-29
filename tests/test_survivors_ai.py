"""(Survivors) The AI level builder's rule code, host/survivors_ai_*.c: layout JSON to ground, walls and dressing (no game).

tests/survivors_ai_test.c, compiled with the five host files alone and run in a new folder: it writes a small kit file;
the layout parser refuses an unknown type, a point outside the box, too many features or points, a missing number and
broken JSON, and its JSON reads back the same; a layout of floors at different heights joined by a path and a ramp,
with a drop, shapes in under 1 second, floor points keep their floor's height, no rock rises over 3.5 m a metre, no
ground id is 170 or 174; the check finds the floor cut off on purpose, walls cover no floor, no model stands on a path's
middle, and faults put in on purpose are found; the same seed gives the same places; a dress keeps to its box and cap.

    python -I -B tests/test_survivors_ai.py [--cc gcc]
"""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

RUN_ALL_ARGS = ["--cc", "gcc"]

ROOT = Path(__file__).resolve().parents[1]
SOURCES = ["survivors_ai_json.c", "survivors_ai_kit.c", "survivors_ai_layout.c", "survivors_ai_dress.c", "survivors_ai_check.c"]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--cc", default="gcc")
    a = parser.parse_args()
    flags = (subprocess.CREATE_NO_WINDOW | subprocess.BELOW_NORMAL_PRIORITY_CLASS) if os.name == "nt" else 0
    with tempfile.TemporaryDirectory() as tmp:
        exe = str(Path(tmp) / "survivors_ai_test.exe")
        build = subprocess.run([a.cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I" + str(ROOT / "host"),
                                str(ROOT / "tests" / "survivors_ai_test.c")] + [str(ROOT / "host" / s) for s in SOURCES] + ["-o", exe, "-lm"],
                               creationflags=flags, capture_output=True, text=True, encoding="utf-8", errors="replace")
        if build.returncode:
            raise SystemExit("FAIL: compile:\n" + build.stdout + build.stderr)
        data = Path(tmp) / "data"
        data.mkdir()
        result = subprocess.run([exe, str(data)], creationflags=flags, capture_output=True, text=True, encoding="utf-8", errors="replace")
        if result.returncode or "all passed" not in result.stdout:
            raise SystemExit("FAIL:\n" + result.stdout + result.stderr)
    print("survivors ai: OK (" + " / ".join(result.stdout.strip().splitlines()[:-1]) + ")")


if __name__ == "__main__":
    main()
