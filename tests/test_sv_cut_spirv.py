"""gpu/vk/sv_cut_spirv.h on its own: the cut patch and its math (gpu/vk/tests/sv_cut_spirv_test.cpp), then spirv-val when on PATH."""
import argparse
import shutil
import subprocess
import tempfile
from pathlib import Path

RUN_ALL_ARGS = ["--cxx", "{cxx}"]

ROOT = Path(__file__).resolve().parents[1]
VK = ROOT / "gpu" / "vk"


def need(ok, why):
    if not ok:
        raise SystemExit("FAIL: " + why)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cxx", default="g++")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "sv_cut_spirv_test.exe"
        r = subprocess.run([args.cxx, "-std=c++20", "-Wall", "-Wextra", "-Werror", "-O1", "-I" + str(VK), str(VK / "tests" / "sv_cut_spirv_test.cpp"), "-o", str(exe)],
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        need(not r.returncode, "sv_cut_spirv_test.cpp did not build:\n" + r.stdout)
        r = subprocess.run([str(exe), tmp], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        need(not r.returncode and "all checks passed" in r.stdout, "sv_cut_spirv_test.cpp failed:\n" + r.stderr + r.stdout)
        val = shutil.which("spirv-val")
        checked = 0
        if val:
            for spv in sorted(Path(tmp).glob("*.spv")):
                env = "vulkan1.3" if spv.stem.endswith("_v16") else "vulkan1.1"
                v = subprocess.run([val, "--target-env", env, str(spv)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
                need(not v.returncode, spv.name + " is not valid SPIR-V:\n" + v.stdout)
                checked += 1
    print("PASS sv cut spirv: " + r.stdout.strip() + (", %d modules valid" % checked if val else ", spirv-val not found"))


if __name__ == "__main__":
    main()
