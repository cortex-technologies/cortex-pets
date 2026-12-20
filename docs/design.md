# cortex-pets design

Small floating windows with a creature that plays while a coding agent works: a crab for Claude Code, a whale for Command Code (`cmd`). Subagents appear as smaller, lighter babies. A background user service watches the agents; the windows only show what it knows.

Targets Ubuntu 24.04 and newer, amd64. C++20, Qt 6.4 or newer for the windows.

## Programs

| Program | Path | Links Qt | Job |
|---|---|---|---|
| `cortex-pets` | `/usr/bin` | no | Commands, the watcher service (`cortex-pets daemon`), hook sender (`cortex-pets notify`) |
| `cortex-pets-window` | `/usr/libexec/cortex-pets` | yes | Draws the windows and the demo |

They are separate so a drawing crash can't stop the watching, and so a hook call, which runs on every prompt, starts in a few milliseconds.

```
Claude Code hooks ── cortex-pets notify claude ─┐
Command Code mod ── writes to the socket ───────┤
                                                ▼
                         cortex-pets daemon ── reads Claude transcripts while a session works
                                                │  state snapshots
                                                ▼
                                       cortex-pets-window
```

## Socket

One Unix stream socket at `$XDG_RUNTIME_DIR/cortex-pets/socket`. Directory mode 0700, socket mode 0600. There is no network port. Every message is one JSON object on one line, at most 64 KiB; a longer line closes that connection. Malformed or unknown messages are ignored.

Any sender must treat a missing service as normal: give up silently within 200 ms.

### Events (sender to daemon)

Common fields: `"source"` (`"claude"` or `"cmd"`), `"event"`, `"session"`, `"pid"`, `"cwd"`. The prompt text is never sent.

From `notify claude` (the hook's own event name is kept):

| `event` | Extra fields | Meaning |
|---|---|---|
| `UserPromptSubmit` | `transcript` | Working |
| `Stop` | `transcript` | Turn finished |
| `StopFailure` | `transcript` | Turn failed |
| `Notification` | `transcript`, `kind` (the hook's `notification_type`) | `permission_prompt` or `elicitation_dialog`: waiting for the user; other kinds ignored |
| `PermissionRequest` | `transcript` | Waiting for the user |
| `SessionEnd` | `transcript` | Session closed |

From the Command Code mod:

| `event` | Extra fields | Meaning |
|---|---|---|
| `run_start` | `model` if known | Working |
| `model` | `model` | Model in use |
| `tool` | `tool`, `file`, `note` | A step: tool name, file path if any, description if any |
| `helper_start`, `helper_tool`, `helper_stop` | `helper` (id), `tool` | Subagents |
| `run_end` | `reason`, `text` (final answer, at most 600 characters) | `end_turn`: done; `aborted`, `interrupted`, `cancelled`: stopped; anything else: failed |
| `session_end` | | Session closed |

An event for an unknown session creates it, so a restarted service recovers by itself.

### Commands (client to daemon)

| Message | Reply |
|---|---|
| `{"command":"subscribe"}` | A snapshot now, then one after every change |
| `{"command":"status"}` | One snapshot |
| `{"command":"show"}`, optional `"pet"` | `{"ok":true}` |
| `{"command":"hide"}`, optional `"pet"` | `{"ok":true}`: hidden until `show`, also after a restart |
| `{"command":"minimize","pet":"claude"}` | `{"ok":true}`: hidden until that tool's next prompt |
| `{"command":"size","size":75}`, optional `"pet"` | `{"ok":true}`: 50, 75 or 100, kept after a restart |

### Snapshot

```json
{"type":"state","version":"0.2.1",
 "pets":{"claude":{"seen":true,"hidden":"no","size":100},"cmd":{"seen":false,"hidden":"no","size":75}},
 "sessions":[{"id":"...","pet":"claude","project":"Mapping","title":"","model":"opus",
   "state":"working","mood":"work","step":"Editing panel.py","said":"...","steps":12,
   "started":1797451425.0,"ended":0,
   "helpers":[{"id":"...","model":"haiku","mood":"read"}]}]}
```

- `hidden`: `no`, `until-prompt`, `always`.
- `size`: `50`, `75` or `100`. Anything else, or nothing, means `100`.
- `state`: `working`, `waiting`, `done`, `failed`, `stopped`.
- `mood`: `think`, `read`, `work`, `wait`. The window turns `done` into happy and `failed` into sad.
- `model`: `opus`, `sonnet`, `haiku`, `fable` for Claude when the id contains one of them; otherwise the id without its `provider/` prefix.
- `sessions` is ordered by when the session first appeared and never reordered.
- `said` is the main model's last message only. Nothing a subagent writes is ever shown.

## Daemon

A single-threaded `poll()` loop. With no working session it blocks without a timeout, so it uses no CPU. While a Claude session works it looks at that session's transcript every 700 ms.

State kept on disk in `$XDG_STATE_HOME/cortex-pets/state.json` (default `~/.local/state`), written to a temporary file and renamed: `seen`, `hidden: always|until-prompt` and `size` per pet. Window positions are separate files written by the window.

**Sessions.** A new prompt in a known session reuses its place; `started`, `steps`, `said`, `ended` and helpers reset. `done` and `stopped` sessions are forgotten after 5 minutes, `failed` after 1 hour. `SessionEnd` forgets a finished session at once; a working one becomes `stopped`.

**Crashes.** Every sender's agent process id is kept together with its start time from `/proc/<pid>/stat`, so a reused id isn't mistaken for it. If the process is gone while the session works, the session is `failed`.

**Claude transcripts.** JSON lines, appended. Read only new complete lines, starting from the last 400 KB. Rules, ported from the prototype:
- Skip entries with `isSidechain`, and types other than `assistant`, `user`, `custom-title`, `ai-title`.
- Entries older than the prompt (minus 2 s) only tell the model.
- `user` entry whose text starts with `[Request interrupted`: `stopped`. Another non-`isMeta` `user` entry: working, "Thinking".
- `assistant` text block: `said`. `tool_use` block: one step, with description and mood from the tool.
- `isApiErrorMessage`: `failed`. `stop_reason` set and not `tool_use`: `done`.
- A transcript entry newer than a waiting signal means the user answered: working again.
- No entry within 60 s of a prompt that started a turn: `stopped` (the prompt never became a turn, e.g. a slash command). A prompt while the session is already working or waiting and was heard (or already had the timeout off) does not start this timeout. A timed-out session is still polled; a new assistant or user entry brings it back, while an interruption or another event ends the polling.

**Claude subagents.** `<transcript without .jsonl>/subagents/**/agent-*.jsonl`, ignoring names containing `compact` and files unchanged since before the prompt. `agent-*.meta.json` next to it has `model` and `finished`. While helpers run after the main turn ended, the session is `working`, step "Waiting for its helpers", mood `wait`.

**Window process.** Runs only while at least one pet is `seen` and not hidden. The daemon starts it, and restarts it after a crash with a growing pause (1 s doubling to 60 s). The window exits when the socket closes.

## Windows

One window per tool, 320 x 264: a 168 px scene without any text, and text below it. Both heights are multiples of 4, so they stay whole pixels at 125%, 150% and 175% screen scale. Frameless, always on top, outside the tiling manager, never takes focus. Runs through XWayland because Wayland lets no program place or raise its own window.

**Sizes.** Each pet has its own size, set with `cortex-pets size`. The picture shrinks with the window. The text does not: it stays readable and shows less.

| | 100% | 75% | 50% |
|---|---|---|---|
| Window | 320 x 264 | 240 x 196 | 160 x 132 |
| Scene | 320 x 168 | 240 x 124 | 160 x 84 |
| Headline | 13 px | 12 px | 11 px |
| Message | 2 lines, 11 px | 1 line, 11 px | none |
| Footer | everything, 11 px | everything, 11 px | project and time, 10 px; a long project name is shortened, never the time |
| Dots, then a counter | up to 6 pages | up to 6 pages | up to 3 pages |
| `−` and `×` | always visible | always visible | while the mouse is over the window |

Creatures always live in a 320 x 168 scene; the painter scales it. At 75% the lowest 2.7 px of the scene are cut off so the height stays a multiple of 4.

A window that changes size keeps the corner nearest to a corner of its screen in place. The saved position includes the size it was saved at, so a change made while the window is closed gives the same result.

**Pages.** Each session is a page in the order the sessions appeared, with a row of dots when there is more than one. Swipe sideways with two fingers, or click the arrows that appear under the mouse. Dragging moves the window.

| Situation | Behaviour |
|---|---|
| The page you watch finishes | It celebrates for 6 s, then the next page slides in, or the previous one if it was last. With no other page the creature falls asleep. |
| Another page finishes | You stay. Its dot turns green; the page goes after you have looked at it for 6 s, or 60 s after finishing. |
| Another page fails | Its dot turns red until you have looked at it for 8 s. |
| Another page was stopped | Its dot turns grey; the page goes after you have looked at it for 2 s, or 60 s after stopping. |
| A session waits for you | Its dot turns amber. |
| A finished session gets a prompt | It keeps its page if it is still there, otherwise it joins at the end. |
| You swipe while a page is celebrating | Your swipe wins. |
| A new session starts | If you chose the current page and it still works, you stay and the new dot pulses. Otherwise it slides to the new page. |
| More than 6 pages, or more than 3 at 50% | `3 / 9` instead of dots. |
| Two pages with the same project | The session title is added, or a number without one. |

The window never leaves a page you chose while that session still works, except by your own action.

**Asleep.** No pages: the creature lies still, breathing, with a few z. About 8 frames per second, text "Sleeping". Nothing is drawn while the screen is locked.

**Movement.** 25 frames per second, 60 while a page slides. The scenery is redrawn 10 times per second into a picture that the creatures are drawn over, which keeps the cost down.
- Creatures speed up and slow down instead of starting and stopping, and rest a moment where they arrive.
- Changing mood eases from one pose to the next. Repeating movements count their own progress, so a faster mood never makes a limb jump.
- Crab legs follow the distance walked, and stand still when the crab does.
- A whale leans into its path and turns round in about a third of a second.

**Buttons.** `−` hides the window until that tool's next prompt. `×` hides it until `cortex-pets show`.

**Marks.** Opus wears a crown, Sonnet a quill, Haiku a blossom, Fable a wizard hat.

## Commands

```
cortex-pets <command> [options]

start, stop           Start or stop the service now
enable, disable       Turn starting at login on or off
status                Service, windows and sessions; exit 3 if the service is off
show, hide [pet]      Show or hide the windows; needs the service
size [pet] [percent]  Show or set the window size: 50, 75 or 100
demo                  Works with or without the service
setup [tool]          Connect a tool; asks when no tool is given
setup --remove [tool] Disconnect a tool; --all for every tool
```

Exit codes: 0 success, 1 failure, 2 wrong usage, 3 service not running. Errors go to stderr.

`start` and the others call `systemctl --user`. The unit is `cortex-pets.service`, part of `graphical-session.target`.

**Size.** Works with or without the service. Without a percentage it prints the sizes; without a pet it changes both. A running service applies the change at once. Without the service the command writes `state.json` itself. If something answers on the socket but doesn't confirm, it is an older service that is still running: the command changes nothing, says to restart it and exits 1. The demo uses the saved sizes.

**Setup.** Tools: `claude`, `cmd`. `codex` and `gemini` are known names that answer "coming soon" with exit 1. One tool per call. Without a name on a terminal it offers a numbered list; without a terminal it is an error (2).
- `claude` adds hooks to `~/.claude/settings.json` (or `$CLAUDE_CONFIG_DIR`). It keeps everything else in the file and the order of its keys, writes a timestamped backup next to it, and changes nothing if the file isn't valid JSON. Running it twice changes nothing. Remove deletes only entries whose command contains `cortex-pets notify`.
- `cmd` writes `~/.commandcode/mods/cortex-pets.ts`. Command Code's own settings aren't touched. Remove deletes that file only if its first line is our marker.
- The hook command is `cortex-pets notify claude 2>/dev/null || true`, so prompts keep working after the package is removed.

## Code

See `architecture.md` for the folders, the files and what may depend on what.

## Package

Built in a plain Ubuntu 24.04 container, so it asks for Qt 6.4 or newer rather than the version on the developer's machine. Qt is the system's own shared library (LGPL); nothing of it is bundled.

The package never edits files in a home directory. `setup` does that when the user asks. Installing doesn't start or enable the service either: `cortex-pets enable` and `cortex-pets start` do. There are no maintainer scripts.

Supported: Ubuntu 24.04 and 26.04, amd64.
