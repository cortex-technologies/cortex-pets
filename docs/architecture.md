# Architecture

Where code lives and what each file is for. `design.md` says how the product behaves; this file says how the code is arranged.

## Layers

| Folder | Target | Job | May use |
|---|---|---|---|
| `src/core` | `pets_core` (library) | Agents, sessions, files, processes, socket helpers, setup | Standard library, Linux, nlohmann-json |
| `src/cli` | `cortex-pets` | Commands, daemon, hook sender | `core` |
| `src/scene` | `pets_scene` (library) | Where creatures are and how they move | Standard library only |
| `src/view` | `pets_view` (library) | Which page is shown and what its text says | `core` |
| `src/window` | `cortex-pets-window` | Drawing and input | `core`, `scene`, `view`, Qt Widgets, Qt DBus |
| `mods` | embedded in `pets_core` | The Command Code mod | Node built-ins |
| `packaging` | `.deb` | Service unit, man page, completions, build image | |
| `tests` | ctest | One test file per module, plus end-to-end tests | Everything |
| `tools` | | Developer setup, formatting and GIF recording | |

Dependencies point one way: `window` → `view`, `scene`, `core`; `view` → `core`; `cli` → `core`. `scene` depends on nothing, so it can move to another display later. Qt is used in `src/window` only.

## Files

### src/core

| File | Job |
|---|---|
| `paths` | Every path and environment variable the program reads |
| `files` | Reading a whole file, writing one atomically |
| `process` | Process ids, start times, finding the agent a hook belongs to |
| `text` | Trimming, shortening, tool descriptions, moods, model names |
| `session` | `Session` and `Helper`, safe JSON parsing and printing |
| `claude_transcript` | Reading Claude's transcript, titles and subagents |
| `tracker` | All session rules. Pure logic: the clock and process checks are passed in |
| `store` | `state.json` |
| `setup` | Adding and removing the hooks and the mod |
| `socket` | Client side of the Unix socket |
| `mod_source` | The embedded mod's text |

### src/cli

| File | Job |
|---|---|
| `main` | Arguments, help text, choosing the command |
| `daemon` | The poll loop, clients and the window process |
| `notify` | Turns a hook call into one event |
| `service` | `start`, `stop`, `enable`, `disable`, `status`, `show`, `hide`, `demo` |
| `setup_cmd` | The `setup` command and its menu |

### src/scene

| File | Job |
|---|---|
| `point.hpp` | `Point` |
| `creature` | One whale or crab: position, depth, mood, movement |
| `scene` | The big creature, its babies, their distance to each other, bubbles and sand |

### src/view

| File | Job |
|---|---|
| `snapshot` | Reads a snapshot line into sessions and window states |
| `pages` | Page order, the current page, dots, when pages come and go |
| `labels` | The text of a page |
| `swipe` | Turns scroll events into one page change per swipe |
| `demo_script` | The sessions of the demo at a given second |

### src/window

| File | Job |
|---|---|
| `main` | Arguments, choosing the Qt platform |
| `app` | Connects the daemon or the demo to the two windows |
| `daemon_client` | The connection to the daemon |
| `pet_window` | One window: timer, mouse, wheel, painting order |
| `stage` | One scene per page and the slide between two pages |
| `creature_painter` | Whale, crab and model marks |
| `scene_painter` | Sea, beach, bubbles, sand, hearts, thinking dots, sleeping letters |
| `card_painter` | Text, page dots, arrows and buttons |
| `layout.hpp` | Sizes and clickable areas |
| `position_store` | The saved window position |
| `screen_lock` | Whether the screen is locked |
| `screenshots` | Pictures of every state, for checking the drawing |

### packaging

| File | Job |
|---|---|
| `CMakeLists.txt` | Installs the files below and describes the `.deb` to CPack |
| `cortex-pets.service` | The user service |
| `cortex-pets.1` | Man page |
| `completions/cortex-pets.bash`, `completions/_cortex-pets` | Tab completion for bash and zsh |
| `copyright` | Copyright and third-party notices |
| `Dockerfile` | The image the package is built in |
| `build-deb` | Builds the package in that image and puts it in `dist/` |
| `test-deb` | Installs, runs and removes the package in clean containers |

### tools

| File | Job |
|---|---|
| `dev-setup` | Creates `.venv`, installs the pinned Prettier and sets the Git hooks path |
| `format` | Formats and checks all tracked and new files |
| `requirements-dev.txt` | Pinned versions of clang-format, gersemi, ruff, yamllint and hadolint |
| `make-gifs` | Builds the recorder and writes the four GIFs with ffmpeg |
| `record/recorder.cpp` | Offscreen recorder for the demo, size and click scenes |
| `record/CMakeLists.txt` | The developer-only `pets-recorder` target |

### docs

| File | Job |
|---|---|
| `architecture.md` | Where code lives and what each file is for |
| `contributing.md` | Setup, building, packaging, formatting and Git workflow |
| `design.md` | How the product behaves |
| `usage.md` | First use, window controls, commands and uninstall |
| `media/clicks.gif`, `media/sizes.gif` | README recordings of clicking and sizes |
| `media/demo-crab.gif`, `media/demo-whale.gif` | README recordings of the two demo windows |
| `conversations/` | Reviewed archive of the development conversation |

## Rules

- A file has one job. A helper needed by two files moves to the lowest layer that fits.
- New, renamed or moved files are the maintainer's decision. Change this file in the same commit.
- Time, randomness and process checks are passed in as arguments, so logic can be tested without waiting.
