"""(Survivors) The progress file, host/survivors_progress.c: what a player keeps between runs (no game).

tests/survivors_progress_test.c, compiled with the host file alone and run in a new folder: no file starts from zeros
with Lost Woods open; a save reads back the same, with named keys; a second character's ranks round trip under
upgrade.<id>.<n> while the first character's stay upgrade.<n>; each level's stats per difficulty round trip under
best/longest/runs/won.<level id>.<difficulty>, with no best written before a win; a line the host does not know stays through a save;
a .tmp left by a crash is not read.

    python -I -B tests/test_survivors_progress.py [--cc gcc]
"""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

RUN_ALL_ARGS = ["--cc", "gcc"]

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--cc", default="gcc")
    a = parser.parse_args()
    flags = (subprocess.CREATE_NO_WINDOW | subprocess.BELOW_NORMAL_PRIORITY_CLASS) if os.name == "nt" else 0
    with tempfile.TemporaryDirectory() as tmp:
        exe = str(Path(tmp) / "survivors_progress_test.exe")
        build = subprocess.run([a.cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-Wno-enum-compare", "-I" + str(ROOT / "host"),
                                str(ROOT / "tests" / "survivors_progress_test.c"), str(ROOT / "host" / "survivors_progress.c"), "-o", exe],
                               creationflags=flags, capture_output=True, text=True, encoding="utf-8", errors="replace")
        if build.returncode:
            raise SystemExit("FAIL: compile:\n" + build.stdout + build.stderr)
        data = Path(tmp) / "data"
        data.mkdir()
        result = subprocess.run([exe, str(data)], creationflags=flags, capture_output=True, text=True, encoding="utf-8", errors="replace")
        if result.returncode or "all passed" not in result.stdout:
            raise SystemExit("FAIL:\n" + result.stdout + result.stderr)
    print("survivors progress: OK")


if __name__ == "__main__":
    main()
