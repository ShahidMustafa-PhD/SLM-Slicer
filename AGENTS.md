# AGENTS.md - MarcSLM

Single source of truth for every AI coding agent (Antigravity/Gemini, Claude Code, Codex, Cursor, Copilot).
Tool-specific files (`CLAUDE.md`, `GEMINI.md`, `.github/copilot-instructions.md`, `.cursor/rules/`) only point here.
Keep this file short and factual; update it when the build or architecture changes.

## Project
MarcSLM: Qt 6.9 + VTK 9.5 (static) desktop slicer/controller for Selective Laser Melting. C++17, CMake 3.28+, MSVC, Windows only.

## Architecture (layered - respect dependency direction)
```
presentation  ->  infrastructure  ->  core
(Qt widgets)      (VTK, MarcAPI DLL)   (pure C++17, NO Qt/VTK)
marc_qtsrc/ = legacy UI (MainWindow, Main.cpp) still compiled; migrate gradually into presentation/
```
- `core/` must never include Qt or VTK headers. Domain logic + use cases + interfaces (`core/application/interfaces`).
- `infrastructure/` implements core interfaces (VTK renderer, STL loader, `MarcDllAdapter` for `libmarcapi.dll`).
- `presentation/` Qt widgets, view-models, undo commands.
- `tests/` unit tests (CTest). `installer/` CPack. `docs/` curated docs only.

## Build & test (use these exact commands)
| Goal | Command | Time |
|---|---|---|
| Logic change in `core/` | `scripts\build.cmd core-tests` | seconds |
| Full app, Debug | `scripts\build.cmd debug` | minutes first, incremental after |
| Full app, Release | `scripts\build.cmd release` | |
Binary output: `MarcSLM/` (Debug/Release subfolders). Build trees: `build/<preset>/` (git-ignored).
Always run `core-tests` after touching `core/`. Do not run the full app build for core-only changes.

## Rules
1. Active code only: a file not referenced by a CMakeLists is dead - do not edit or resurrect it (see `.gitignore` "Inactive / legacy").
2. New `.cpp` must be added to the right `CMakeLists.txt`; new logic gets a test in `tests/` when it lives in `core/`.
3. Do not hardcode machine paths in new code. Qt/VTK paths are CMake cache vars (`Qt6_DIR`, `VTK_DIR`).
4. VTK must stay static; never add shared VTK or new runtime DLLs without discussion.
5. Never commit: build output, `Models/`, STL/SVG data, DLL/EXE binaries (only `libmarcapi.dll.a` is allowed).
6. Small, focused diffs. Match surrounding style (`.clang-format`, `.editorconfig`). No drive-by reformatting.
7. Do not create status/"FIX_COMPLETE"-style markdown reports. Update `docs/ARCHITECTURE.md` or `docs/ROADMAP.md` instead.
8. Commit messages: imperative, <=72 char subject (`core: fix transform order`). Author email must be the GitHub-verified one.

## Windows / shell notes
PowerShell 5.1 (no `&&`). MSVC env is loaded by `scripts/build.ps1`; plain `cmake` is not on PATH.

## Where to look
`docs/ARCHITECTURE.md` (design) | `docs/ROADMAP.md` (plan) | `docs/AGENT_WORKFLOW.md` (how to use multiple agents) | `BUILD_GUIDE.md` | `CONTRIBUTING.md`
