# Cortex Pets

Small floating windows with a creature that plays while your coding agents work.

![Cortex Pets windows](docs/windows.png)

## Install

The package is for Ubuntu 24.04 and newer on amd64 and uses the system's Qt.

```bash
sudo apt install ./cortex-pets_0.2.0_amd64.deb
```

Installing does not start the service or change any settings.

## First use

Connect the tools you use, then start the service:

```bash
cortex-pets demo
cortex-pets setup claude
cortex-pets setup cmd
cortex-pets enable
cortex-pets start
```

`cortex-pets demo` opens the example windows once and exits. The rest connects Claude Code and Command Code to the service and starts it now and at login. A creature appears after that tool's next prompt. Open Claude Code and Command Code sessions may need a restart.

## Using the windows

Swipe sideways with two fingers, or use the arrows that appear under the mouse, to change pages. Drag a window to move it.

`−` hides the window until that tool's next prompt. `×` hides it until you run `cortex-pets show`.

Each window can be 100%, 75% or 50% of its full size. The scene shrinks with the window; the text stays readable and shows less. Run `cortex-pets size` to see the sizes, `cortex-pets size claude 50` to set one tool, or `cortex-pets size 75` for both. The choice is remembered.

The mark above a creature shows the model: Opus wears a crown, Sonnet a quill, Haiku a blossom and Fable a wizard hat.

## Commands

| Command | What it does |
|---|---|
| `cortex-pets start`, `stop` | Start or stop the service now |
| `cortex-pets enable`, `disable` | Turn starting at login on or off |
| `cortex-pets status` | Show the service, windows and sessions |
| `cortex-pets show [pet]`, `hide [pet]` | Show or hide the windows; `pet` is `claude` or `cmd` |
| `cortex-pets size [pet] [percent]` | Show or set the window size: `50`, `75` or `100` |
| `cortex-pets demo` | Show the example windows |
| `cortex-pets setup [tool]` | Connect a tool: `claude` or `cmd` |
| `cortex-pets setup --remove [tool]` | Disconnect a tool; `--all` for every tool |
| `cortex-pets help [command]` | Show help |

## What it reads

Hooks in Claude Code and the Command Code mod send small events to the service over a private Unix socket. There is no network connection. Prompt text is never sent or stored. Claude transcripts are read locally while a session works, and nothing is uploaded anywhere.

## Uninstall

```bash
cortex-pets stop
cortex-pets disable
cortex-pets setup --remove --all
sudo apt remove cortex-pets
```

`setup --remove --all` removes the Cortex Pets hooks from Claude Code settings and deletes the Command Code mod. `apt remove` removes the programs, service unit, manual page, completions and copyright file. State and window positions in `~/.local/state/cortex-pets` are left for you to delete.

## Building

See [docs/contributing.md](docs/contributing.md) for building and testing the package.
