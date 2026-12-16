# CLAUDE.md

Guidance for coding agents working in this repository. Read `docs/design.md` first: it is the specification. If code and design must differ, change the design in the same commit.

## Rules

- No comments or docstrings in code, tests, scripts or config. Use clear names and small functions. Explanations belong in `docs/`.
- C++20, g++ 13, no warnings with `-Wall -Wextra -Wpedantic`. Qt 6.4 API only, in `src/window/` only.
- Libraries: the C++ standard library, Linux system calls, nlohmann-json (header only), and Qt in the window. Nothing else without asking.
- `notify` and the mod must never disturb the agent: silent, quick, always exit 0.
- Never read, log, send or store prompt text.
- Tests and experiments must not touch the real home directory. Set `HOME`, `XDG_RUNTIME_DIR`, `XDG_STATE_HOME` and `CLAUDE_CONFIG_DIR` to a temporary folder.
- Never open windows on the user's desktop while testing: use `xvfb-run -a` with `WAYLAND_DISPLAY` unset.
- Don't install anything globally, don't use sudo, don't enable the service on the host.

## Commands

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build
ctest --test-dir build --output-on-failure
```
