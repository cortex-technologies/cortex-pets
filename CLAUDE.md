# CLAUDE.md

Guidance for coding agents working in this repository. Read `docs/design.md` (how it behaves) and `docs/architecture.md` (which file does what) first. If code and design must differ, change the design in the same commit.

## Rules

- No comments or docstrings in code, tests, scripts or config. Use clear names and small functions. Explanations belong in `docs/`.
- C++20, g++ 13, no warnings with `-Wall -Wextra -Wpedantic`. Qt 6.4 API only, in `src/window/` only.
- Libraries: the C++ standard library, Linux system calls, nlohmann-json (header only), and Qt in the window. Nothing else without asking.
- `notify` and the mod must never disturb the agent: silent, quick, always exit 0.
- Never read, log, send or store prompt text.
- Tests and experiments must not touch the real home directory. Set `HOME`, `XDG_RUNTIME_DIR`, `XDG_STATE_HOME` and `CLAUDE_CONFIG_DIR` to a temporary folder.
- Never open windows on the user's desktop while testing: use `xvfb-run -a` with `WAYLAND_DISPLAY` unset.
- Don't install anything globally, don't use sudo, don't enable the service on the host.
- Don't add, rename, move or split files unless the task names them. Propose it in your report instead. `docs/architecture.md` lists every file.
- Run `tools/format` before reporting and confirm with `tools/format --check`.

## Commands

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build
ctest --test-dir build --output-on-failure
tools/format --check
```

## Git: trunk based

`main` is the trunk and must always build and pass its tests.

- Commit as you go, in small steps. One commit is one finished idea: a module with its tests, one fix, one config file. Never collect a whole job into one commit.
- Before each commit: build, run the tests, read `git diff --cached --stat`. Stage files by name, never `git add -A` or `git add .`.
- Push to `origin main` after every one or a few commits. Run `git pull --rebase` first. Never force-push, never rewrite pushed commits.
- Work that can't be finished in small safe steps goes on a short-lived branch, merged by rebase within a day or two.
- Subject line: imperative, at most 72 characters, says what changes ("Read subagents from Claude transcripts"). A body only when the reason isn't obvious.
- Never commit secrets, tokens, `.env` files, real transcripts, personal paths or session data. Test fixtures are invented. Exception: the reviewed conversation archive in `docs/conversations/`, with tool output, secrets and personal paths removed.
- Never commit build output, packages, archives or downloads. A file over 500 KB needs a good reason and the owner's approval.
- If something sensitive was committed, stop and report it. Don't push.
