"""(Survivors) The collision bake's ground from the edited heights, host/survivors_bake_ground.inc (no game).

tests/survivors_bake_ground_test.c, compiled with host/survivors_bake.c and run in a new folder, makes a made-up tile
(.cbase of three 8 x 16 quad sections with a 4-wide box tree), a .tscb of four tiles, three edited .planes (a ramp, a
coarser flat 95 m, a 300 m spike) and level.ini, then: the box tree reads one way only, the template's leaves; the
section no edited tile covers stays byte for byte; vertices take the finest edited tile's height (bilinear); the spike's
section is cut at its 16-bit range; every face lies in its leaf boxes; ramp faces are tagged 2 and flat ones 1; the tag
file is made. Also: the .inc's texel layout is survivors_editor.c's ofs_init, line for line.

    python -I -B tests/test_survivors_bake_ground.py [--cc gcc]
"""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile

RUN_ALL_ARGS = ["--cc", "gcc"]

ROOT = Path(__file__).resolve().parents[1]


def layout_lines(text):
    gob = re.search(r"const int gob = [^;]+;", text)
    ofs = re.search(r"\(\(\(\(y / \(8 \* BH\)\) \* WG[^;]+;", text)
    return gob and gob.group(0), ofs and ofs.group(0)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--cc", default="gcc")
    a = parser.parse_args()
    editor = layout_lines((ROOT / "host" / "survivors_editor.c").read_text(encoding="utf-8"))
    inc = layout_lines((ROOT / "host" / "survivors_bake_ground.inc").read_text(encoding="utf-8"))
    if not all(editor) or editor != inc:
        raise SystemExit("FAIL: the texel layout of survivors_bake_ground.inc gr_ofs is not survivors_editor.c ofs_init's")
    flags = (subprocess.CREATE_NO_WINDOW | subprocess.BELOW_NORMAL_PRIORITY_CLASS) if os.name == "nt" else 0
    with tempfile.TemporaryDirectory() as tmp:
        exe = str(Path(tmp) / "survivors_bake_ground_test.exe")
        build = subprocess.run([a.cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-Wno-format-truncation", "-I" + str(ROOT / "host"),
                                str(ROOT / "tests" / "survivors_bake_ground_test.c"), "-o", exe, "-lm"],
                               creationflags=flags, capture_output=True, text=True, encoding="utf-8", errors="replace")
        if build.returncode:
            raise SystemExit("FAIL: compile:\n" + build.stdout + build.stderr)
        data = Path(tmp) / "data"
        data.mkdir()
        result = subprocess.run([exe, str(data)], creationflags=flags, capture_output=True, text=True, encoding="utf-8", errors="replace")
        if result.returncode or "all passed" not in result.stdout:
            raise SystemExit("FAIL:\n" + result.stdout[-4000:] + result.stderr)
    print("survivors bake ground: OK")


if __name__ == "__main__":
    main()
