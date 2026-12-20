# Contributing

## First-time setup

Run `tools/dev-setup` from the repository root. It creates `.venv` from `tools/requirements-dev.txt` with `uv` when available, otherwise `python3 -m venv`, and installs the pinned Prettier package locally in `node_modules`. It also runs `git config core.hooksPath .githooks` for this repository. Nothing is installed globally.

Node and npm are needed for Prettier. When they are missing, `tools/dev-setup` reports it and `tools/format` skips Prettier with a message.

## Build and test

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build
ctest --test-dir build --output-on-failure
```

The window test runs at 100%, 125%, 150% and 200% screen scale. Look at new drawing code at more than one scale: `QT_SCALE_FACTOR=1.25 cortex-pets-window --demo`.

Tests use temporary directories and environment variables and must not touch the real home directory.

## Building the package

The Debian package is built in a small Ubuntu 24.04 Docker container with that release's Qt, so Docker must be available to the current user and no build tools or Qt packages are needed on the host.

Run `packaging/build-deb` to build the package and copy it to `dist/`. The first run builds the image `cortex-pets-build:24.04`; later runs reuse it. Run `packaging/build-deb --clean` to remove that image, its dangling layers and its 1 GB build cache entry. If the Dockerfile's package list changes, change the cache filter in `packaging/build-deb` too.

Run `packaging/test-deb [package.deb]` to install the package in fresh `ubuntu:24.04` and `ubuntu:26.04` containers, run the checks, and remove it again. Without an argument it tests the newest package in `dist/`.

## Recording the GIFs

Run `tools/make-gifs [DIR]` to build the developer-only `pets-recorder` target in `build-record` and record the four scenes into `docs/media` by default. It runs the four scenes at the same time against the offscreen Qt platform and pipes their raw frames to `ffmpeg`, which must be installed. The recorder is only built when `CORTEX_PETS_RECORDER` is on and is never installed or packaged.

## Formatting and linting

Run `tools/format` to format all tracked and new files. Run `tools/format --check` to verify without changing files; it exits 1 and lists files that differ. Run it before reporting work.

| File type | Tool | Mode |
|---|---|---|
| C and C++ | clang-format | format |
| CMake | gersemi | format |
| YAML, JSON, TypeScript | Prettier | format |
| Python tests | ruff | format and lint |
| YAML | yamllint | lint |
| Dockerfile | hadolint | lint |
| C and C++ | clang-tidy | lint |

The tool versions are pinned in `tools/requirements-dev.txt`, except Prettier, which is pinned in `package.json` for VS Code and in `tools/format` through `npx --yes prettier@3.10.3`. VS Code uses the same `.venv/bin` executables and `node_modules/prettier` through `.vscode/settings.json`. Markdown is not formatted.

Write no comments or docstrings in code, tests, scripts, or configuration. Use clear names and put explanations in `docs/`.

The pre-commit hook refuses staged files over 500 KB, files that look like secrets or `.env` files, and staged files that do not match the formatters. It never changes files. When it refuses a file, fix the issue, run `tools/format` if needed, stage the changes, and commit again.

## Upgrading a formatter

Change the pinned version in `tools/requirements-dev.txt` or `package.json`, run `tools/dev-setup`, and run `tools/format` in one separate commit that contains only the reformatting. Add that commit's full hash on its own line in `.git-blame-ignore-revs` in the next commit. `git config blame.ignoreRevsFile .git-blame-ignore-revs` makes Git blame skip that commit locally.

## Git workflow

Work on `main` in small commits. One commit is one finished idea and must build and pass its tests. Before committing, build, run the tests, and check `git diff --cached --stat`. Stage files by name.

Run `git pull --rebase` before pushing and push to `origin main` after every commit or few commits. Never force-push and never rewrite pushed commits. Move risky or long-running work to a short-lived branch and merge it back by rebase within a day or two.
