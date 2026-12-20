#!/usr/bin/env python3
import json
import os
import shutil
import signal
import subprocess
import sys
import tempfile
import time


def wait_for(predicate, timeout=5.0, interval=0.05, message="condition"):
    deadline = time.monotonic() + timeout
    last = None
    while time.monotonic() < deadline:
        try:
            last = predicate()
            if last:
                return last
        except Exception as exc:
            last = exc
        time.sleep(interval)
    raise AssertionError("timed out waiting for " + message + " (last=" + repr(last) + ")")


def pid_alive(pid):
    if pid is None:
        return False
    try:
        with open("/proc/" + str(pid) + "/stat", "r") as handle:
            fields = handle.read().split()
        return len(fields) > 2 and fields[2] != "Z"
    except OSError:
        return False


def wait_gone(pid, timeout=5.0, message="process exit"):
    wait_for(lambda: not pid_alive(pid), timeout=timeout, message=message)


def main():
    raw = [arg for arg in sys.argv[1:] if arg != "--inside"]
    if "--inside" not in sys.argv:
        if len(raw) < 2 or shutil.which("xvfb-run") is None or shutil.which("xdotool") is None:
            return 77
        env = os.environ.copy()
        env.pop("WAYLAND_DISPLAY", None)
        env.pop("LD_PRELOAD", None)
        result = subprocess.run(
            [
                "xvfb-run",
                "-a",
                "-s",
                "-screen 0 1280x1024x24",
                sys.executable,
                os.path.abspath(__file__),
                os.path.abspath(raw[0]),
                os.path.abspath(raw[1]),
                "--inside",
            ],
            env=env,
        )
        return result.returncode
    if len(raw) < 2:
        return 77
    cli = os.path.abspath(raw[0])
    window_program = os.path.abspath(raw[1])

    root = tempfile.mkdtemp(prefix="cortex-pets-window-e2e-")
    for name in ("home", "runtime", "state", "claude", "work"):
        os.makedirs(os.path.join(root, name), exist_ok=True)
    os.chmod(os.path.join(root, "runtime"), 0o700)
    daemon_log_path = os.path.join(root, "daemon.log")
    base_env = os.environ.copy()
    base_env.update(
        {
            "HOME": os.path.join(root, "home"),
            "XDG_RUNTIME_DIR": os.path.join(root, "runtime"),
            "XDG_STATE_HOME": os.path.join(root, "state"),
            "CLAUDE_CONFIG_DIR": os.path.join(root, "claude"),
            "CORTEX_PETS_WINDOW": window_program,
            "CORTEX_PETS_PLATFORM": "xcb",
            "DBUS_SESSION_BUS_ADDRESS": "unix:path=" + os.path.join(root, "no-bus"),
        }
    )
    for key in (
        "WAYLAND_DISPLAY",
        "LD_PRELOAD",
        "CLAUDE_PID",
        "CLAUDE_CODE_ENTRYPOINT",
        "QT_SCALE_FACTOR",
        "QT_SCREEN_SCALE_FACTORS",
        "QT_QPA_PLATFORM",
    ):
        base_env.pop(key, None)

    socket_path = os.path.join(root, "runtime", "cortex-pets", "socket")
    daemon = None
    log_handle = None
    demo_proc = None
    extra_pids = []

    def run_cli(args, timeout=8.0):
        return subprocess.run([cli] + args, env=base_env, text=True, capture_output=True, timeout=timeout)

    def status_json():
        result = run_cli(["status", "--json"], timeout=5.0)
        if result.returncode != 0:
            return None
        return json.loads(result.stdout)

    def notify_claude(hook):
        result = subprocess.run(
            [cli, "notify", "claude"],
            env=base_env,
            input=json.dumps(hook),
            text=True,
            capture_output=True,
            timeout=8.0,
        )
        assert result.returncode == 0 and result.stdout == "" and result.stderr == "", (
            result.returncode,
            result.stdout,
            result.stderr,
        )

    def xdotool(args):
        return subprocess.run(["xdotool"] + args, env=base_env, text=True, capture_output=True, timeout=5.0)

    def find_windows(title, visible=False):
        args = ["search"]
        if visible:
            args.append("--onlyvisible")
        args += ["--name", title]
        result = xdotool(args)
        if result.returncode != 0:
            return []
        return [int(value) for value in result.stdout.split() if value.strip().isdigit()]

    def window_pid(wid):
        result = xdotool(["getwindowpid", str(wid)])
        if result.returncode != 0 or not result.stdout.strip().isdigit():
            return None
        return int(result.stdout.strip())

    def window_with_new_pid(title, excluded):
        for wid in find_windows(title):
            pid = window_pid(wid)
            if pid is not None and pid not in excluded and pid_alive(pid):
                return wid
        return None

    def geometry(wid):
        result = xdotool(["getwindowgeometry", "--shell", str(wid)])
        assert result.returncode == 0, (result.returncode, result.stderr)
        values = {}
        for line in result.stdout.splitlines():
            if "=" in line:
                key, value = line.split("=", 1)
                values[key.strip()] = int(value.strip())
        return values

    def click_button(wid, x, y):
        geom = geometry(wid)
        result = xdotool(["mousemove", str(geom["X"] + x), str(geom["Y"] + y), "click", "1"])
        assert result.returncode == 0, (result.returncode, result.stderr)

    try:
        log_handle = open(daemon_log_path, "ab")
        daemon = subprocess.Popen([cli, "daemon"], env=base_env, stdout=log_handle, stderr=log_handle)
        wait_for(lambda: os.path.exists(socket_path), timeout=5.0, message="daemon socket")
        wait_for(lambda: status_json() is not None, timeout=5.0, message="daemon status")

        hook = {
            "session_id": "claude-s1",
            "transcript_path": os.path.join(root, "transcript.jsonl"),
            "cwd": os.path.join(root, "work", "ClaudeProj"),
            "hook_event_name": "UserPromptSubmit",
        }
        notify_claude(hook)
        claude_title = "Cortex Pets: Claude Code"
        wid = wait_for(
            lambda: (lambda ids: ids[0] if ids else None)(find_windows(claude_title)),
            timeout=5.0,
            message="claude window",
        )
        pid1 = window_pid(wid)
        assert pid1 is not None and pid_alive(pid1), pid1

        result = run_cli(["hide", "claude"])
        assert result.returncode == 0, (result.returncode, result.stdout, result.stderr)
        wait_gone(pid1, timeout=5.0, message="window program after hide")
        wait_for(lambda: status_json()["pets"]["claude"]["hidden"] == "always", timeout=3.0, message="claude hidden")

        result = run_cli(["show", "claude"])
        assert result.returncode == 0, (result.returncode, result.stdout, result.stderr)
        second = wait_for(
            lambda: window_with_new_pid(claude_title, {pid1}), timeout=5.0, message="claude window after show"
        )
        pid2 = window_pid(second)
        assert pid2 is not None and pid_alive(pid2) and pid2 != pid1, (pid1, pid2)

        os.kill(pid2, signal.SIGKILL)
        wait_gone(pid2, timeout=5.0, message="window killed")
        restarted = wait_for(
            lambda: window_with_new_pid(claude_title, {pid1, pid2}), timeout=3.0, message="window restart within 3 s"
        )
        pid3 = window_pid(restarted)
        assert pid3 is not None and pid_alive(pid3) and pid3 != pid2, (pid2, pid3)

        click_button(restarted, 277, 19)
        wait_for(
            lambda: status_json()["pets"]["claude"]["hidden"] == "until-prompt",
            timeout=5.0,
            message="minimize hidden until-prompt",
        )
        wait_gone(pid3, timeout=5.0, message="window program after minimize")

        hook2 = dict(hook)
        hook2["prompt"] = "again"
        notify_claude(hook2)
        again = wait_for(lambda: window_with_new_pid(claude_title, {pid3}), timeout=5.0, message="window after prompt")
        pid4 = window_pid(again)
        assert pid4 is not None and pid_alive(pid4), pid4
        wait_for(lambda: status_json()["pets"]["claude"]["hidden"] == "no", timeout=3.0, message="claude shown")

        geom = geometry(again)
        center_x = geom["X"] + geom["WIDTH"] // 2
        center_y = geom["Y"] + geom["HEIGHT"] // 2
        result = xdotool(["mousemove", str(center_x), str(center_y), "click", "6", "click", "7"])
        assert result.returncode == 0, (result.returncode, result.stderr)
        time.sleep(0.3)
        assert pid_alive(pid4), "window died on horizontal wheel buttons"
        assert find_windows(claude_title), "window vanished on horizontal wheel buttons"

        result = run_cli(["size", "claude", "50"])
        assert result.returncode == 0 and result.stdout == "", (result.returncode, result.stdout, result.stderr)
        small = wait_for(
            lambda: (lambda g: g if g["WIDTH"] == 160 and g["HEIGHT"] == 132 else None)(geometry(again)),
            timeout=5.0,
            message="window resized to 50",
        )
        assert window_pid(again) == pid4 and pid_alive(pid4), (pid4, window_pid(again))
        assert small["X"] + small["WIDTH"] == geom["X"] + geom["WIDTH"], (geom, small)
        assert small["Y"] + small["HEIGHT"] == geom["Y"] + geom["HEIGHT"], (geom, small)
        result = run_cli(["size", "claude", "100"])
        assert result.returncode == 0 and result.stdout == "", (result.returncode, result.stdout, result.stderr)
        large = wait_for(
            lambda: (lambda g: g if g["WIDTH"] == geom["WIDTH"] and g["HEIGHT"] == geom["HEIGHT"] else None)(
                geometry(again)
            ),
            timeout=5.0,
            message="window resized to 100",
        )
        assert large["X"] == geom["X"] and large["Y"] == geom["Y"], (geom, large)
        assert window_pid(again) == pid4 and pid_alive(pid4), (pid4, window_pid(again))

        daemon.kill()
        daemon.wait(timeout=5.0)
        wait_gone(pid4, timeout=5.0, message="window program after daemon killed")

        demo_state = os.path.join(root, "demo-state")
        os.makedirs(demo_state, exist_ok=True)
        sentinel = os.path.join(demo_state, "keep")
        with open(sentinel, "w") as handle:
            handle.write("unchanged")
        demo_env = base_env.copy()
        demo_env["XDG_STATE_HOME"] = demo_state
        demo_env["CORTEX_PETS_PLATFORM"] = "xcb"
        demo_proc = subprocess.Popen(
            [window_program, "--demo"], env=demo_env, text=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE
        )
        claude_demo = wait_for(
            lambda: (lambda ids: ids[0] if ids else None)(find_windows(claude_title, visible=True)),
            timeout=5.0,
            message="demo claude window",
        )
        cmd_demo = wait_for(
            lambda: (lambda ids: ids[0] if ids else None)(find_windows("Cortex Pets: Command Code", visible=True)),
            timeout=5.0,
            message="demo command window",
        )
        assert len(find_windows("Cortex Pets", visible=True)) >= 2

        click_button(claude_demo, 301, 19)
        click_button(cmd_demo, 301, 19)
        stdout_text, stderr_text = demo_proc.communicate(timeout=5.0)
        assert demo_proc.returncode == 0, (demo_proc.returncode, stdout_text, stderr_text)
        assert stdout_text.strip() == "Demo: swipe sideways or use the arrows to change pages.", stdout_text
        assert stderr_text == "", stderr_text
        assert sorted(os.listdir(demo_state)) == ["keep"], os.listdir(demo_state)
        with open(sentinel) as handle:
            assert handle.read() == "unchanged"
        demo_proc = None
        return 0
    finally:
        if demo_proc is not None and demo_proc.poll() is None:
            demo_proc.kill()
            demo_proc.wait(timeout=5.0)
        if daemon is not None and daemon.poll() is None:
            daemon.kill()
            daemon.wait(timeout=5.0)
        if log_handle is not None:
            log_handle.close()
        for pid in extra_pids:
            if pid_alive(pid):
                try:
                    os.kill(pid, signal.SIGKILL)
                except OSError:
                    pass
        shutil.rmtree(root, ignore_errors=True)


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:
        sys.stderr.write("window e2e failed: " + repr(exc) + "\n")
        sys.exit(1)
