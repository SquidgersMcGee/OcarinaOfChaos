"""nx2/build.py caches an object only under the key of the source and headers it was compiled from. Several sessions edit
host/ while a build runs: a source edited after its compile but before rekey_depfiles was keyed by the new text and cached
with the object of the old text, and the next build took that object without compiling (host/survivors_levelup.c,
objcache bf2ba3b4...o, 2026-12-10). A header edited between the plan and the compile cached the new object under the old
header's key, because the header's digest was kept from the plan.

Nothing here runs a real compiler or needs the game.

python -I -B tests/test_object_key_race.py
"""
import importlib.util
import os
from pathlib import Path
import sys
import tempfile
import time
import unittest
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / "nx2"), str(ROOT / "third_party" / "a64-kit" / "tools")]
spec = importlib.util.spec_from_file_location("build_key_race", ROOT / "nx2" / "build.py")
build = importlib.util.module_from_spec(spec)
spec.loader.exec_module(build)

# (the "object" is the source with each #include "..." replaced by that file; with -MD a depfile names what it read)
FAKE_CC = r'''
import os, re, sys
args = sys.argv[1:]
src, obj = args[args.index("-c") + 1], args[args.index("-o") + 1]
read = []
def expand(path):
    out = b""
    for line in open(path, "rb").read().splitlines(keepends=True):
        m = re.match(rb'\s*#include "([^"]+)"', line)
        if not m:
            out += line
            continue
        inc = os.path.join(os.path.dirname(path), m.group(1).decode())
        read.append(inc)
        out += expand(inc)
    return out
open(obj, "wb").write(expand(src))
if "-MD" in args:
    esc = lambda p: p.replace(os.sep, "/").replace(" ", "\\ ")
    open(obj[:-2] + ".d", "w").write("%s: %s\n" % (esc(obj), " ".join(esc(p) for p in [src] + read)))
'''


class ObjectKeyRaceTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory(prefix="triforce key race ")
        self.addCleanup(self.temporary.cleanup)
        d = Path(self.temporary.name)
        self.host, self.obj_dir = d / "host", d / "obj"
        for p in (self.host, self.obj_dir):
            p.mkdir(parents=True)
        self.roots = (str(self.host),)
        cc = d / "fake_cc.py"
        cc.write_text(FAKE_CC)
        self.cc = str(cc)
        self.header = self.host / "survivors.h"
        self.header.write_bytes(b"int header_v1;\n")
        self.src = self.host / "survivors_levelup.c"
        self.src.write_bytes(b'#include "survivors.h"\nint fix_v1;\n')
        self.obj = str(self.obj_dir / "host_survivors_levelup.o")
        for p in (mock.patch.object(build, "OBJ_CACHE", str(d / "objcache")), mock.patch.object(build, "GATE", None),
                  mock.patch.dict(build.DEPFILE_JOBS, {}), mock.patch.dict(build.PLANNED, {}),
                  mock.patch.dict(build.HASHES, {}), mock.patch.dict(build.USED, {}), mock.patch.dict(build.COMPILED, {}),
                  mock.patch.object(build, "RACY_NS", 0)):   # (a file written before a compile is older than its start)
            p.start()
            self.addCleanup(p.stop)

    def plan(self):
        """A new build's plan of the runtime file: keyed by its last depfile (the folders' blob without one)"""
        build._HEADER_DIGESTS.clear()
        build.PLANNED.clear()
        blob = build.tree_headers(*self.roots)
        deps = build.renderer_deps(blob, self.roots, self.obj)
        job = (sys.executable, str(self.src), self.obj, [self.cc, "-MD"], deps)
        build.DEPFILE_JOBS[self.obj] = (blob, self.roots, b"")
        build.PLANNED[(str(self.src), self.obj)] = build.object_key(str(self.src), job[3], deps)
        return job

    def build_once(self, after_plan=None, after_compile=None):
        job = self.plan()
        if after_plan:
            after_plan()
        _, _, err = build.compile_one(job)
        self.assertIsNone(err)
        if after_compile:
            after_compile()
        build.rekey_depfiles([job])
        return Path(self.obj).read_bytes()

    def edit(self, path, text):
        def go():
            path.write_bytes(text)
        return go

    def edit_later(self, path, text):
        """An edit made while the build runs, after the compile started: its time is later than the compile's start"""
        def go():
            path.write_bytes(text)
            later = time.time_ns() + 10 ** 9
            os.utime(path, ns=(later, later))
        return go

    def test_a_header_edit_misses_the_cache(self):
        self.build_once()
        first = self.build_once()
        self.assertIn(b"header_v1", first)
        self.header.write_bytes(b"int header_v2;\n")
        self.assertIn(b"header_v2", self.build_once(), "a header edit took the object built with the old header")

    def test_a_source_edit_after_the_compile_is_not_cached_with_the_old_object(self):
        self.build_once()
        self.build_once(after_compile=self.edit_later(self.src,b'#include "survivors.h"\nint fix_v2;\n'))
        self.assertIn(b"fix_v2", self.build_once(), "the next build took the object compiled before the source's edit")

    def test_a_header_edit_before_the_compile_is_not_cached_under_the_old_key(self):
        self.build_once()
        self.build_once()
        self.edit(self.src, b'#include "survivors.h"\nint fix_v2;\n')()   # (so this build compiles)
        self.assertIn(b"header_v2", self.build_once(after_plan=self.edit(self.header, b"int header_v2;\n")))
        self.edit(self.header, b"int header_v1;\n")()
        self.assertIn(b"header_v1", self.build_once(), "the old header's key gave the object built with the new header")

    def test_a_header_edit_during_the_compile_is_not_cached(self):
        self.build_once()
        self.build_once()
        self.edit(self.src, b'#include "survivors.h"\nint fix_v2;\n')()
        self.build_once(after_compile=self.edit_later(self.header, b"int header_v2;\n"))
        self.assertIn(b"header_v2", self.build_once(), "the next build took the object compiled before the header's edit")


if __name__ == "__main__":
    raise SystemExit(unittest.main(verbosity=2))
