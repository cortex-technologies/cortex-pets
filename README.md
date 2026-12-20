# Cortex Pets

Small floating windows with a pet that plays while your coding agent works: a crab for Claude Code and a whale for Command Code.

<p><img src="docs/media/demo-crab.gif" width="368" alt="Crab window for Claude Code"> <img src="docs/media/demo-whale.gif" width="368" alt="Whale window for Command Code"></p>

## Install

The package is for Ubuntu 24.04 or newer on amd64. Download the `.deb` and `SHA256SUMS` from the [latest release](https://github.com/cortex-technologies/cortex-pets/releases/latest), then run this in the download folder:

```bash
sha256sum -c SHA256SUMS
sudo apt install ./cortex-pets_0.2.1_amd64.deb
cortex-pets setup claude
cortex-pets setup cmd
cortex-pets enable
cortex-pets start
```

Use `setup claude`, `setup cmd`, or both. A creature appears after that tool's next prompt. Open sessions may need a restart.

## Clicking

Move the pointer over a window to see the arrows and buttons. Click the pet or one of its babies and it does a flip. The arrows and dots switch between sessions, and you can drag the window anywhere.

<img src="docs/media/clicks.gif" width="640" alt="Pointer clicking and dragging a pet window">

## Sizes

Each window can be 100%, 75% or 50% of its size. Run `cortex-pets size 75` for both, or `cortex-pets size cmd 50` for one tool; the choice is remembered.

<img src="docs/media/sizes.gif" width="960" alt="Pet windows changing size on a desktop">

## Privacy

Everything runs on your computer. There is no network connection, and prompt text is never sent or stored.

## Uninstall

```bash
cortex-pets stop
cortex-pets disable
cortex-pets setup --remove --all
sudo apt remove cortex-pets
```

More details are in [docs/usage.md](docs/usage.md). To build the package yourself, see [docs/contributing.md](docs/contributing.md).

## Licence

Cortex Pets is licensed under GPL-3.0-or-later. Copyright (C) 2026 Cortex Technologies. See [LICENSE](LICENSE).
