# Contributing

1. Branch from `main`: `git switch -c feature/<short-name>`.
2. Fast loop: `scripts\build.cmd core-tests` (core logic). Before pushing UI changes: `scripts\build.cmd debug`.
3. Keep commits small, imperative subject, e.g. `infrastructure: add gizmo snapping`.
4. Set your identity once so GitHub credits you:
   `git config --global user.name "Your Name"` and `git config --global user.email "<verified GitHub email>"`.
5. Do not commit generated files, models/slices, or binaries (see `.gitignore`).
6. Follow the layering and rules in [AGENTS.md](AGENTS.md); style is enforced by `.clang-format` / `.editorconfig`.
