"""Two writers of triforce_options.ini (handoff §9): the game's Insert menu and a writer outside the game while it runs.

In Triforce the game's menu is the file's only writer of its own (Triforce Setup, the builders and the host's readers of the
file write none of it; nx2/make_game.py renames an old hookshot_options.ini at a build, with no game running): the other
writer is whoever changes the file while the game runs (the owner in a text editor, a tool). The menu wrote the whole file
with the values it held at every change, so a line changed outside was put back at its next save.

The menu's save() and its merge state are cut out of gpu/vk/vk_menu.cpp as they are and compiled with stand-ins for the rows
and the controls (gpu/vk/ini_merge.h and file_whole.h included as they are), then run on real files, with the file read as
menu_init reads it (each line into the base):
- one row changed outside and another in the game within the same second: both changes are in the file, and stay there
  at the game's later saves; a control (key_) changed outside likewise;
- one row changed on both sides: the game's (the later writer);
- a value the game holds that differs from the file's from the start (a migration, a clamp), with no change outside: the
  game's, as before;
- a line no row writes, added outside: kept, as before;
- RX_VK_OPTIONS_MERGE=0: the change made outside is lost, as before (what the merge prevents);
- the lines that are no row's: the graphics card and the fullscreen screen by name, the output device, the layout preset's
  base and the DLSS 5 Custom set, each written while there is one;
- nothing is written while a benchmark trial's settings are in;
- the file is written whole (nothing named .part is left beside it), and in place when another program holds it open
  without letting it be replaced (Windows), so that the save is not lost.
The source: menu_init puts each line it reads into the base, save merges and writes whole before it falls back, and the
switch is in docs/development.md.

    python -I -B tests/test_options_writers.py [--cxx clang++]
"""
import argparse
import os
import shutil
import subprocess
import tempfile
from pathlib import Path

RUN_ALL_ARGS = ["--cxx", "g++"]

ROOT = Path(__file__).resolve().parents[1]
VK = ROOT / "gpu" / "vk"
fails = []


def check(ok, what):
    print(("ok   " if ok else "FAIL ") + what)
    if not ok:
        fails.append(what)


def block(text, marker):
    start = text.index(marker)
    at = text.index("{", start) + 1
    depth = 1
    while depth:
        depth += (text[at] == "{") - (text[at] == "}")
        at += 1
    return text[start:at]


FIXTURE = r"""
#include "ini_merge.h"
#include "file_whole.h"
#include "merged_rows.h"   // ((Triforce, options_version 7) the lines save no longer writes, and the file's version)
namespace merged_rows = mkwvk::merged_rows;
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>
enum { HOS_SW_N = 1, HOS_KEY_N = 2 };
enum { HOS_KEY_OC_NOTE_L = 2, HOS_KEY_OC_NOTE_X = 2 };   /* ((Triforce) 11-24: the ocarina's note rows: past this stand-in's two) */
enum { HOS_KEY_TOGGLE_HUD = 2 };
enum { HOS_BIND_PAD, HOS_BIND_KEY };
struct Row { const char* name; int* value; };
int va = 0, vb = 0, vc = 0;
Row rows[] = {{"alpha", &va}, {"beta", &vb}, {"gamma", &vc}};
const char* ini_key(const Row& r) { return r.name; }
bool ini_row(const Row& r) { return r.value != nullptr; }
const char* const bind_names[HOS_KEY_N] = {"a", "up"};
int binds[2][HOS_KEY_N][2] = {{{0, -1}, {0, -1}}, {}};
struct Host { int (*binding)(int set, int i, int k); };
const Host host_v{[](int set, int i, int k) { return binds[set][i][k]; }};
const Host* host = &host_v;
bool can_bind() { return true; }
struct { unsigned w, h; } remembered_custom{};
std::string mic_want, output_want, output_saved_name, gpu_want, dlss5_custom;
std::atomic<bool> bench_rows_held{false};
struct { int gpu_device = 0, fs_screen = 0; } opts;
std::vector<std::string> gpu_device_names{"First Card", "Second\nCard "}, fs_screen_labels{"Left 1920x1080", "Right 2560x1440"};
int layout_base = 0;
int menu_layout_base() { return layout_base; }
std::string dlss5_custom_text() { return dlss5_custom; }
/* KEYS */
std::string the_path;
std::string ini_path() { return the_path; }
void lang_store() {}
void logf(const char*, ...) {}
/* MERGE */
/* SAVE */
int* row_of(const std::string& k) { for (Row& r : rows) if (k == r.name) return r.value; return nullptr; }
// (as menu_init: each line into the base, the rows' values taken; and the controls, as host/nn_hid.c binds_load)
void load() {
    FILE* f = fopen(the_path.c_str(), "r");
    char line[80];
    while (f && fgets(line, sizeof line, f)) {
        /* LOAD_LINE */
        char* eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        if (int* v = row_of(line)) *v = atoi(eq + 1);
        if (!strcmp(line, "pad_a")) binds[HOS_BIND_PAD][0][0] = atoi(eq + 1);
        if (!strcmp(line, "key_a")) sscanf(eq + 1, "%d,%d", &binds[HOS_BIND_KEY][0][0], &binds[HOS_BIND_KEY][0][1]);
        if (!strcmp(line, "key_up")) sscanf(eq + 1, "%d,%d", &binds[HOS_BIND_KEY][1][0], &binds[HOS_BIND_KEY][1][1]);
    }
    if (f) fclose(f);
}
// (a writer outside the game: a line of the file set to key=value, or added, the rest as it is)
void outside(const std::string& key, const std::string& value) {
    std::ifstream in(the_path);
    std::stringstream out;
    std::string line;
    bool found = false;
    while (std::getline(in, line)) {
        if (line.rfind(key + "=", 0) == 0) line = key + "=" + value, found = true;
        out << line << "\n";
    }
    if (!found) out << key << "=" << value << "\n";
    in.close();
    std::ofstream(the_path, std::ios::trunc) << out.str();
}
#ifdef _WIN32
HANDLE held = INVALID_HANDLE_VALUE;
#endif
int main(int argc, char** argv) {
    the_path = argv[1];
    for (int i = 2; i < argc; i++) {
        const std::string step = argv[i];
        const size_t colon = step.find(':'), eq = step.find('=');
        const std::string what = step.substr(0, colon);
        const std::string key = colon == std::string::npos ? "" : step.substr(colon + 1, eq - colon - 1);
        const std::string value = eq == std::string::npos ? "" : step.substr(eq + 1);
        if (what == "load") load();
        else if (what == "remember") remembered_custom = {3437, 1440};
        else if (what == "clear") remembered_custom = {};
        else if (what == "save") save();
        else if (what == "trial") bench_rows_held = value == "1";
        else if (what == "gpu") opts.gpu_device = atoi(value.c_str());
        else if (what == "screen") opts.fs_screen = atoi(value.c_str());
        else if (what == "layout") layout_base = atoi(value.c_str());
        else if (what == "dlss5") dlss5_custom = value;
        else if (what == "output") output_want = key, output_saved_name = value;
        else if (what == "outside") outside(key, value);
        else if (what == "game") {
            if (key == "key_a") sscanf(value.c_str(), "%d,%d", &binds[HOS_BIND_KEY][0][0], &binds[HOS_BIND_KEY][0][1]);
            else *row_of(key) = atoi(value.c_str());
        }
#ifdef _WIN32
        else if (what == "hold") {   // (another program has the file open, sharing reads and writes, not its replacement)
            held = CreateFileA(the_path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
            if (held == INVALID_HANDLE_VALUE) return 3;
        } else if (what == "release") CloseHandle(held);
#endif
        else return 2;
    }
    return 0;
}
"""


def lines(path):
    out = {}
    for line in Path(path).read_text(encoding="utf-8").splitlines():
        if "=" in line:
            k, v = line.split("=", 1)
            out[k] = v
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cxx")
    a = ap.parse_args()
    menu = (VK / "vk_menu.cpp").read_text(encoding="utf-8")
    merge_at = menu.index("// ((Triforce, handoff §9) The options file's other writers.")
    merge = menu[merge_at:menu.index("bool options_merge_on() {", merge_at)] + block(menu, "bool options_merge_on() {")
    save = block(menu, "void save() {")
    init = block(menu, "void menu_init() {")
    load_line = "ini_merge::add_line(ini_base, line);"
    check(load_line in init and init.index(load_line) < init.index("*eq = 0;"),
          "vk_menu.cpp menu_init: each line read goes into the base before the line is cut at its '='")
    check(save.index("ini_merge::add_line(disk, line);") < save.index("ini_merge::pick(key, value, ini_base, disk, &taken)")
          < save.index("file_writers::write_whole(ini_path(), out)") < save.index("written = in_place();")
          < save.index("if (written) ini_base = std::move(now);"),
          "vk_menu.cpp save: the file read, each line merged, written whole (in place only when that fails), the base renewed")
    check("`RX_VK_OPTIONS_MERGE=0`" in (ROOT / "docs" / "development.md").read_text(encoding="utf-8"),
          "docs/development.md's switches table has RX_VK_OPTIONS_MERGE")
    kept = menu[menu.index("constexpr size_t kMicNameKept"):]
    keys = "\n".join([kept[:kept.index("\n")]] + [block(menu, f) for f in (
        "size_t text_char_start(const std::string& text, size_t at) {", "std::string mic_key(const char* name) {",
        "std::string fs_key(const std::string& label) {")])
    cxx = (shutil.which("clang++") if os.name == "nt" else None) or a.cxx or "g++"
    with tempfile.TemporaryDirectory(prefix="triforce-options-") as tmp:
        src, exe = Path(tmp, "o.cpp"), Path(tmp, "o.exe")
        src.write_text(FIXTURE.replace("/* MERGE */", merge).replace("/* SAVE */", save).replace("/* LOAD_LINE */", load_line)
                       .replace("/* KEYS */", keys),
                       encoding="utf-8")
        subprocess.run([cxx, "-std=c++20", "-O1", "-Wall", "-I" + str(VK), str(src), "-o", str(exe)], check=True, timeout=300)

        def run(name, start, steps, env_merge=None):
            path = Path(tmp, name + ".ini")
            path.write_text(start, encoding="utf-8")
            env = dict(os.environ)
            env.pop("RX_VK_OPTIONS_MERGE", None)
            if env_merge is not None:
                env["RX_VK_OPTIONS_MERGE"] = env_merge
            r = subprocess.run([str(exe), str(path)] + steps, env=env, timeout=60)
            check(r.returncode == 0, "%s: the fixture ran (%d)" % (name, r.returncode))
            check(not Path(str(path) + ".part").exists(), "%s: nothing is left beside the file" % name)
            return lines(path)

        start = "alpha=1\nbeta=1\ngamma=1\noptions_version=6\ndiscord_app_id=42\npad_a=3\nkey_a=65,0\nkey_up=87,0\n"
        key = "output_custom_size"
        check(key not in run("absent", start, ["load", "save", "save"]), "no empty Custom line added")
        check(run("remember", start, ["load", "remember", "save"]).get(key) == "3437x1440", "entered Custom written")
        check(run("clear", start, ["load", "remember", "save", "clear", "save"]).get(key) == "", "existing Custom cleared")
        check(run("external", start, ["load", "outside:output_custom_size=800x600", "save", "save"]).get(key) == "800x600",
              "Custom added outside survives unrelated saves")
        got = run("no-row", start, ["load", "save", "save"])
        check(got.get("options_version") == "12" and got.get("layout_preset_base") == "0" and
              not {"dlss5_custom", "audio_output_device_id", "audio_output_device_name", "gpu_device_name", "fullscreen_screen_name"} & set(got),
              "the file's version and the layout's base alone where nothing else is chosen (%s)" % got)
        names = ["load", "gpu:=2", "screen:=2", "layout:=1", "dlss5:=skin:5", "output:{id-1}=Head set", "save"]
        got = run("names", start, names)
        check((got.get("gpu_device_name"), got.get("fullscreen_screen_name"), got.get("layout_preset_base"), got.get("dlss5_custom"),
               got.get("audio_output_device_id"), got.get("audio_output_device_name")) ==
              ("Second Card", "Right 2560x1440", "1", "skin:5", "{id-1}", "Head set"), "the choices kept by name are written (%s)" % got)
        check(run("gone", start, names + ["gpu:=3", "save"]).get("gpu_device_name") == "Second Card", "a card taken out keeps its name")
        check("gpu_device_name" not in run("auto", start, names + ["gpu:=0", "save"]), "Auto writes no card's name")
        got = run("trial", start, ["load", "trial:=1", "game:alpha=2", "save"])
        check(got.get("alpha") == "1" and got.get("options_version") == "6", "a benchmark trial's settings are not written (%s)" % got)
        check(run("after", start, ["load", "trial:=1", "save", "trial:=0", "game:alpha=2", "save"]).get("alpha") == "2",
              "the first save after a trial is written")
        got = run("both", start, ["load", "outside:beta=7", "game:alpha=2", "save"])
        check(got.get("alpha") == "2" and got.get("beta") == "7",
              "a row changed outside and another in the game within a second: both survive (%s)" % got)
        got = run("later", start, ["load", "outside:beta=7", "game:alpha=2", "save", "game:gamma=3", "save", "save"])
        check(got.get("alpha") == "2" and got.get("beta") == "7" and got.get("gamma") == "3",
              "and the change made outside stays at the game's later saves (%s)" % got)
        got = run("same", start, ["load", "outside:alpha=9", "game:alpha=4", "save"])
        check(got.get("alpha") == "4", "one row changed on both sides: the game's, the later writer (%s)" % got.get("alpha"))
        got = run("migrated", start, ["load", "game:gamma=5", "save"])
        check(got.get("gamma") == "5" and got.get("beta") == "1", "the game's own value with no change outside: the game's, as before")
        got = run("keys", start, ["load", "outside:key_up=38,0", "game:key_a=66,1", "save"])
        check(got.get("key_up") == "38,0" and got.get("key_a") == "66,1" and got.get("pad_a") == "3",
              "a control changed outside and another in the game: both survive (%s)" % {k: got.get(k) for k in ("key_up", "key_a")})
        got = run("added", start, ["load", "outside:hand_added=1", "game:alpha=2", "save"])
        check(got.get("hand_added") == "1" and got.get("discord_app_id") == "42", "lines no row writes are kept, as before")
        got = run("old", start, ["load", "outside:beta=7", "game:alpha=2", "save"], env_merge="0")
        check(got.get("alpha") == "2" and got.get("beta") == "1",
              "RX_VK_OPTIONS_MERGE=0: the change made outside is lost, as before (%s)" % got.get("beta"))
        if os.name == "nt":
            got = run("held", start, ["load", "hold", "game:alpha=2", "save", "release"])
            check(got.get("alpha") == "2", "a file another program holds open is written in place: the save is not lost")
    if fails:
        raise SystemExit("%d failed" % len(fails))
    print("all passed")


if __name__ == "__main__":
    main()
