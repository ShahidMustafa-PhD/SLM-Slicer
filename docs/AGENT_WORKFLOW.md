# Working with Multiple AI Agents

## Mental model
An agent knows nothing about your repo except (a) the files it reads and (b) the instruction file it auto-loads.
So: **one canonical instruction file, many thin pointers.**

| Agent | Auto-loads | In this repo |
|---|---|---|
| Antigravity (Gemini) | `GEMINI.md`, `AGENTS.md` | pointer -> AGENTS.md |
| Claude Code | `CLAUDE.md` | `@AGENTS.md` import |
| Codex / generic | `AGENTS.md` | canonical file |
| Cursor | `.cursor/rules/*.mdc` | pointer |
| GitHub Copilot | `.github/copilot-instructions.md` | pointer |

Never duplicate rules in the pointer files - they drift apart.

## Which agent for what
| Task | Best fit | Why |
|---|---|---|
| Architecture, multi-layer refactor, plan | strongest reasoning model, plan mode | needs whole-repo view |
| Implement a well-specified feature | any capable agent, one at a time | clear spec in -> diff out |
| Boring edits, renames, boilerplate | fast/cheap model | low risk |
| Code review / second opinion | a *different* agent than the author | independent errors |
| Debugging a crash | agent with terminal + debugger output | needs real logs |

## Hand-off protocol (switching agents mid-task)
1. Commit or stash so the next agent starts from a clean `git status`.
2. State the goal, files touched, and what is verified in the prompt (not in a new .md file).
3. Next agent runs `scripts\build.cmd core-tests` first to confirm the baseline is green.
4. Only one agent edits the working tree at a time; use separate branches/worktrees for parallel agents
   (`git worktree add ..\SLM-feature feature/x`).

## Efficient compile loop
- `core-tests`: core library + unit tests, no Qt/VTK, seconds. Use it for all logic work.
- `debug`: full app with Ninja; incremental rebuilds only recompile changed files.
- Install `ccache` (`winget install ccache`) - CMake detects it automatically.
- Each preset has its own `build/<preset>/` so switching Debug/Release never forces a reconfigure.
- Keep `core/` free of Qt/VTK headers - it is what makes the fast loop possible.

## Keeping agents effective
- Short, accurate `AGENTS.md` beats long docs. Update it in the same commit as the change it describes.
- Dead code confuses agents: legacy files are git-ignored/untracked on purpose.
- Prefer tests as the spec: a failing test tells any agent exactly what "done" means.
