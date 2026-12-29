# Notes for AI coding agents

**Start with [docs/workflow.md](docs/workflow.md):** what to work on first (severity x reach x confidence, reach from
the hardware people run), the hardware tiers a change must not break, and the steps from claim to release. The open work, scored and sorted,
is in [docs/worklist.md](docs/worklist.md): pick from its top.

**The project wiki is `D:\Games\Emulators\triforceVR\notes\ghidra\`** (local to the owner's PC, not in git). At the
start of a session, read its `README.md`, and its `AGENTS.md` before any work on game addresses. Look there before
finding anything out again, and write every finding there before the session ends. Docs here that say "wiki
`notes/ghidra/...`" mean that folder.

Follow [CONTRIBUTING.md](CONTRIBUTING.md): its rules apply to agents as to everyone, above all that no game files or
anything made from them leave the PC. The [development guide](docs/development.md) has the layout and the commands; the
[design notes](docs/design.md) have the architecture and the rules the GPU replay keeps.

What CONTRIBUTING.md does not spell out, and agents trip on:

- **Tests read the source.** Many checks in `tests/` cut a function out of a source file by its text and compile it
  with stubs (17 read `gpu/vk/vk_menu.cpp` alone). Renaming or reshaping a function can break a check far from your
  change: run `python -I -B tests/run_all.py` and update the check in the same PR rather than weakening it.
- **Run the tests at commit time only.** Do not start `tests/run_all.py` while you work on a change. Compile the
  changed files or build the game instead. Run the suite when the commit is the next step, or when the owner asks.
- **The renderer's interface is versioned.** A change to `MkwVkHost` or `MkwVkRenderer` in `gpu/vk/vk_api.h` bumps
  `MKWVK_API_VERSION`.
- **Generated files are generated.** The SPIR-V headers in `gpu/vk/shaders/` (`*_spv.h`) are compiled from the shader
  beside them; regenerate them with glslang rather than editing them (the shaders' tests show the command).
- **Two platforms.** Windows builds with llvm-mingw, Linux with clang/gcc. Keep host code portable, and paths UTF-8
  (no `CP_ACP`; `tests/test_utf8_paths.py`).
- **No game in CI.** Checks must run without a dump. A run in the game is for you to do locally and report.

Pull requests: **open the description with why the PR is needed**, in one or two plain sentences, and **include
screenshots when the change shows on screen** (CONTRIBUTING.md, *Commits and pull requests*).

## Subagent models

Set `model` on every `Agent` call. Never let a subagent run on the session's own model.

| Task | `model` |
|---|---|
| Searching, finding files or symbols, reading logs and code to report facts | `haiku` |
| Writing or changing code | `opus` |

- Never use Fable for a subagent.
- Never use a fork (`subagent_type: "fork"`): a fork always runs on the session's model. Use a fresh agent and give it a full brief.
- If a `haiku` answer is wrong or unsure, run that search again on `opus`. Do not retry on `haiku`.
