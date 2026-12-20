#!/usr/bin/env python3
import json
import os
import re
import shlex
import shutil
import signal
import socket
import subprocess
import sys
import tempfile
import threading
import time

CMAKE_LISTS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "CMakeLists.txt")
with open(CMAKE_LISTS, encoding="utf-8") as cmake_file:
    VERSION = re.search(r"VERSION (\d+\.\d+\.\d+)", cmake_file.read().split("project(")[1]).group(1)


CLI = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else "cortex-pets"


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


def run_cli(args, env, input_text=None, timeout=8.0):
    return subprocess.run([CLI] + args, env=env, input=input_text, text=True, capture_output=True, timeout=timeout)


def run_cli_bytes(args, env, input_bytes, timeout=8.0):
    return subprocess.run([CLI] + args, env=env, input=input_bytes, capture_output=True, timeout=timeout)


def run_detached_shell(command, env, input_text, timeout=5.0):
    script = (
        "import os, subprocess, sys\n"
        "if os.fork() != 0:\n"
        "    os._exit(0)\n"
        "os.setsid()\n"
        "if os.fork() != 0:\n"
        "    os._exit(0)\n"
        "subprocess.run(['sh', '-c', sys.argv[1]], input=os.environ.get('CORTEX_PETS_HOOK', ''), "
        "text=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, env=os.environ)\n"
    )
    detached_env = dict(env)
    detached_env["CORTEX_PETS_HOOK"] = input_text
    return subprocess.run(["python3", "-c", script, command], env=detached_env, timeout=timeout)


class CaptureServer:
    def __init__(self, runtime):
        directory = os.path.join(runtime, "cortex-pets")
        os.makedirs(directory, exist_ok=True)
        os.chmod(directory, 0o700)
        self.path = os.path.join(directory, "socket")
        if os.path.exists(self.path):
            os.unlink(self.path)
        self.sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.sock.bind(self.path)
        self.sock.listen(8)
        self.sock.settimeout(3.0)
        self.lines = []
        self.thread = threading.Thread(target=self._serve, daemon=True)
        self.thread.start()

    def _serve(self):
        try:
            conn, _ = self.sock.accept()
        except OSError:
            return
        conn.settimeout(2.0)
        data = b""
        try:
            while b"\n" not in data:
                chunk = conn.recv(65536)
                if not chunk:
                    break
                data += chunk
        except OSError:
            pass
        try:
            conn.close()
        except OSError:
            pass
        for line in data.decode(errors="replace").splitlines():
            if line:
                self.lines.append(json.loads(line))

    def finish(self):
        self.thread.join(timeout=3.0)
        try:
            self.sock.close()
        except OSError:
            pass
        try:
            os.unlink(self.path)
        except OSError:
            pass
        return self.lines


def capture_server(runtime):
    os.makedirs(runtime, exist_ok=True)
    os.chmod(runtime, 0o700)
    return CaptureServer(runtime)


class LineConnection:
    def __init__(self, path, timeout=2.0):
        self.sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.sock.settimeout(timeout)
        self.sock.connect(path)
        self.buffer = b""

    def send_json(self, value):
        data = json.dumps(value) + "\n"
        self.sock.sendall(data.encode())

    def send_raw(self, data):
        self.sock.sendall(data)

    def read_line(self, timeout=2.0):
        self.sock.settimeout(timeout)
        while b"\n" not in self.buffer:
            chunk = self.sock.recv(65536)
            if not chunk:
                return None
            self.buffer += chunk
        line, self.buffer = self.buffer.split(b"\n", 1)
        return line.decode()

    def close(self):
        try:
            self.sock.close()
        except OSError:
            pass


def ctxt_switches(pid):
    with open("/proc/" + str(pid) + "/status", "r") as handle:
        for line in handle:
            if line.startswith("voluntary_ctxt_switches:"):
                return int(line.split()[1])
    raise AssertionError("no voluntary_ctxt_switches")


def main():
    root = os.path.abspath(tempfile.mkdtemp(prefix="cortex-pets-e2e-"))
    for name in ("home", "runtime", "state", "claude"):
        os.makedirs(os.path.join(root, name), exist_ok=True)
    os.chmod(os.path.join(root, "runtime"), 0o700)

    fake_window = os.path.join(root, "fake_window.py")
    window_log = os.path.join(root, "window.log")
    daemon_log = os.path.join(root, "daemon.log")
    with open(fake_window, "w") as handle:
        handle.write("#!/usr/bin/env python3\n")
        handle.write("import os, signal, sys, time\n")
        handle.write("log = os.environ.get('FAKE_WINDOW_LOG', '')\n")
        handle.write("def record(text):\n")
        handle.write("    if log:\n")
        handle.write("        with open(log, 'a') as f:\n")
        handle.write("            f.write(text + '\\n')\n")
        handle.write("record('start %d %s' % (os.getpid(), ' '.join(sys.argv[1:])))\n")
        handle.write("def stop(signum, frame):\n")
        handle.write("    record('term %d' % os.getpid())\n")
        handle.write("    sys.exit(0)\n")
        handle.write("signal.signal(signal.SIGTERM, stop)\n")
        handle.write("signal.signal(signal.SIGINT, stop)\n")
        handle.write("while True:\n")
        handle.write("    time.sleep(0.1)\n")
    os.chmod(fake_window, 0o755)

    base_env = os.environ.copy()
    base_env.update(
        {
            "HOME": os.path.join(root, "home"),
            "XDG_RUNTIME_DIR": os.path.join(root, "runtime"),
            "XDG_STATE_HOME": os.path.join(root, "state"),
            "CLAUDE_CONFIG_DIR": os.path.join(root, "claude"),
            "CORTEX_PETS_WINDOW": fake_window,
            "FAKE_WINDOW_LOG": window_log,
            "DISPLAY": "",
        }
    )
    base_env.pop("WAYLAND_DISPLAY", None)
    base_env.pop("CLAUDE_PID", None)
    base_env.pop("CLAUDE_CODE_ENTRYPOINT", None)
    socket_path = os.path.join(root, "runtime", "cortex-pets", "socket")

    daemons = []
    children = []

    def window_lines():
        if not os.path.exists(window_log):
            return []
        with open(window_log, "r") as handle:
            return [line.strip() for line in handle if line.strip()]

    def start_daemon(env):
        log_handle = open(daemon_log, "ab")
        proc = subprocess.Popen([CLI, "daemon"], env=env, stdout=log_handle, stderr=log_handle)
        daemons.append(proc)
        wait_for(lambda: os.path.exists(socket_path_override(env)) or False, timeout=5.0, message="daemon socket")
        wait_for(lambda: status_json(env) is not None, timeout=5.0, message="daemon status")
        return proc

    def socket_path_override(env):
        return os.path.join(env["XDG_RUNTIME_DIR"], "cortex-pets", "socket")

    def status_json(env):
        result = run_cli(["status", "--json"], env, timeout=5.0)
        if result.returncode != 0:
            return None
        return json.loads(result.stdout)

    def stop_daemon(proc):
        if proc.poll() is None:
            proc.send_signal(signal.SIGTERM)
        try:
            return proc.wait(timeout=5.0)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait(timeout=5.0)
            return -9

    def notify(env, hook, tool="claude", timeout=5.0):
        return run_cli(["notify", tool], env, input_text=json.dumps(hook), timeout=timeout)

    try:
        daemon = start_daemon(base_env)
        time.sleep(0.5)
        before = ctxt_switches(daemon.pid)
        time.sleep(3.0)
        after = ctxt_switches(daemon.pid)
        assert before == after, (before, after)
        assert window_lines() == []

        result = run_cli(["show"], base_env)
        assert result.returncode == 0, (result.returncode, result.stdout, result.stderr)
        assert "first prompt" in result.stdout, result.stdout
        assert window_lines() == []

        transcript = os.path.join(root, "transcript.jsonl")
        hook = {
            "session_id": "claude-s1",
            "transcript_path": transcript,
            "cwd": os.path.join(root, "Mapping"),
            "hook_event_name": "UserPromptSubmit",
            "prompt": "do not send this prompt",
        }
        result = notify(base_env, hook)
        assert result.returncode == 0 and result.stdout == "" and result.stderr == "", (
            result.returncode,
            result.stdout,
            result.stderr,
        )
        snapshot = wait_for(
            lambda: (lambda s: s if s and any(x["id"] == "claude-s1" for x in s["sessions"]) else None)(
                status_json(base_env)
            ),
            timeout=3.0,
            message="claude session",
        )
        assert snapshot["version"] == VERSION
        session = [x for x in snapshot["sessions"] if x["id"] == "claude-s1"][0]
        assert session["pet"] == "claude" and session["state"] == "working"
        assert session["project"] == "Mapping"
        assert snapshot["pets"]["claude"]["seen"] is True
        assert "do not send this prompt" not in json.dumps(snapshot)
        with open(os.path.join(root, "state", "cortex-pets", "state.json")) as handle:
            state_text = handle.read()
        assert "do not send this prompt" not in state_text
        wait_for(lambda: any(line.startswith("start ") for line in window_lines()), timeout=3.0, message="window start")
        first_starts = sum(1 for line in window_lines() if line.startswith("start "))

        sdk_env = dict(base_env)
        sdk_env["CLAUDE_CODE_ENTRYPOINT"] = "sdk"
        result = notify(
            sdk_env,
            {
                "session_id": "sdk-session",
                "transcript_path": transcript,
                "cwd": root,
                "hook_event_name": "UserPromptSubmit",
            },
        )
        assert result.returncode == 0 and result.stdout == "" and result.stderr == ""
        time.sleep(0.3)
        assert all(x["id"] != "sdk-session" for x in status_json(base_env)["sessions"])

        big_input = "{" + "x" * (1024 * 1024 + 100) + "}"
        result = run_cli_bytes(["notify", "claude"], base_env, big_input.encode())
        assert result.returncode == 0

        subscriber = LineConnection(socket_path)
        subscriber.send_json({"command": "subscribe"})
        initial = json.loads(subscriber.read_line())
        assert initial["type"] == "state" and initial["version"] == VERSION
        assert any(x["id"] == "claude-s1" for x in initial["sessions"])

        writer = LineConnection(socket_path)
        writer.send_json(
            {
                "source": "cmd",
                "event": "run_start",
                "session": "cmd-1",
                "pid": os.getpid(),
                "cwd": os.path.join(root, "CmdProj"),
            }
        )
        snap = json.loads(subscriber.read_line())
        cmd_session = [x for x in snap["sessions"] if x["id"] == "cmd-1"]
        assert cmd_session and cmd_session[0]["pet"] == "cmd" and cmd_session[0]["state"] == "working"
        writer.send_json(
            {
                "source": "cmd",
                "event": "model",
                "session": "cmd-1",
                "pid": os.getpid(),
                "cwd": root,
                "model": "deepseek/deepseek-v4.1-flash",
            }
        )
        snap = json.loads(subscriber.read_line())
        cmd_session = [x for x in snap["sessions"] if x["id"] == "cmd-1"][0]
        assert cmd_session["model"] == "deepseek-v4.1-flash"
        writer.send_json(
            {
                "source": "cmd",
                "event": "model",
                "session": "cmd-1",
                "pid": os.getpid(),
                "cwd": root,
                "model": "deepseek/deepseek-v4.1-flash",
            }
        )
        timed_out = False
        try:
            subscriber.read_line(timeout=0.4)
        except (socket.timeout, TimeoutError):
            timed_out = True
        assert timed_out, "duplicate event produced a snapshot"
        writer.close()

        result = notify(
            base_env,
            {
                "session_id": "claude-s1",
                "transcript_path": transcript,
                "cwd": os.path.join(root, "Mapping"),
                "hook_event_name": "Stop",
            },
        )
        assert result.returncode == 0
        snap = json.loads(subscriber.read_line())
        session = [x for x in snap["sessions"] if x["id"] == "claude-s1"][0]
        assert session["state"] == "done" and session["ended"] > 0
        subscriber.close()

        sleeper = subprocess.Popen(["sleep", "10"])
        children.append(sleeper)
        crash_env = dict(base_env)
        crash_env["CLAUDE_PID"] = str(sleeper.pid)
        result = notify(
            crash_env,
            {
                "session_id": "crash",
                "transcript_path": os.path.join(root, "crash.jsonl"),
                "cwd": os.path.join(root, "Crash"),
                "hook_event_name": "UserPromptSubmit",
            },
        )
        assert result.returncode == 0
        wait_for(
            lambda: any(x["id"] == "crash" for x in status_json(base_env)["sessions"]),
            timeout=3.0,
            message="crash session",
        )
        sleeper.kill()
        sleeper.wait(timeout=3.0)
        wait_for(
            lambda: any(x["id"] == "crash" and x["state"] == "failed" for x in status_json(base_env)["sessions"]),
            timeout=4.0,
            message="crash failure",
        )

        result = run_cli(["hide", "cmd"], base_env)
        assert result.returncode == 0
        snap = status_json(base_env)
        assert snap["pets"]["cmd"]["hidden"] == "always"
        assert snap["pets"]["claude"]["hidden"] == "no"
        assert sum(1 for line in window_lines() if line.startswith("term ")) == 0

        minimizer = LineConnection(socket_path)
        minimizer.send_json({"command": "minimize", "pet": "claude"})
        reply = json.loads(minimizer.read_line())
        assert reply == {"ok": True}
        minimizer.close()
        snap = status_json(base_env)
        assert snap["pets"]["claude"]["hidden"] == "until-prompt"
        wait_for(lambda: any(line.startswith("term ") for line in window_lines()), timeout=3.0, message="window term")

        previous = [x for x in snap["sessions"] if x["id"] == "claude-s1"][0]
        result = notify(base_env, hook)
        assert result.returncode == 0
        wait_for(
            lambda: len([line for line in window_lines() if line.startswith("start ")]) > first_starts,
            timeout=3.0,
            message="window restart on prompt",
        )
        snap = wait_for(
            lambda: (
                lambda s: (
                    s
                    if s and any(x["id"] == "claude-s1" and x["started"] > previous["started"] for x in s["sessions"])
                    else None
                )
            )(status_json(base_env)),
            timeout=3.0,
            message="reused session prompt",
        )
        session = [x for x in snap["sessions"] if x["id"] == "claude-s1"][0]
        assert session["steps"] == 0 and session["ended"] == 0 and session["state"] == "working"
        assert snap["pets"]["claude"]["hidden"] == "no"
        assert snap["pets"]["cmd"]["hidden"] == "always"

        result = run_cli(["show"], base_env)
        assert result.returncode == 0
        snap = status_json(base_env)
        assert snap["pets"]["cmd"]["hidden"] == "no" and snap["pets"]["claude"]["hidden"] == "no"

        result = run_cli(["size", "claude", "75"], base_env)
        assert result.returncode == 0 and result.stdout == "", (result.returncode, result.stdout, result.stderr)
        snap = status_json(base_env)
        assert snap["pets"]["claude"]["size"] == 75 and snap["pets"]["cmd"]["size"] == 100, snap

        size_subscriber = LineConnection(socket_path)
        size_subscriber.send_json({"command": "subscribe"})
        size_initial = json.loads(size_subscriber.read_line())
        assert size_initial["pets"]["claude"]["size"] == 75, size_initial
        result = run_cli(["size", "cmd", "50"], base_env)
        assert result.returncode == 0 and result.stdout == "", (result.returncode, result.stdout, result.stderr)
        size_snap = json.loads(size_subscriber.read_line())
        assert size_snap["pets"]["cmd"]["size"] == 50 and size_snap["pets"]["claude"]["size"] == 75, size_snap
        size_subscriber.close()

        result = run_cli(["hide", "cmd"], base_env)
        assert result.returncode == 0
        snap = status_json(base_env)
        assert snap["pets"]["cmd"]["hidden"] == "always", snap
        starts_before_size = sum(1 for line in window_lines() if line.startswith("start "))
        result = run_cli(["size", "cmd", "75"], base_env)
        assert result.returncode == 0 and result.stdout == "", (result.returncode, result.stdout, result.stderr)
        snap = status_json(base_env)
        assert snap["pets"]["cmd"]["hidden"] == "always" and snap["pets"]["cmd"]["size"] == 75, snap
        time.sleep(0.3)
        assert sum(1 for line in window_lines() if line.startswith("start ")) == starts_before_size

        slow_writer = LineConnection(socket_path, timeout=30.0)
        slow_writer.send_json(
            {
                "source": "cmd",
                "event": "run_start",
                "session": "slow",
                "pid": os.getpid(),
                "cwd": os.path.join(root, "Slow"),
            }
        )
        slow = LineConnection(socket_path, timeout=2.0)
        slow.send_json({"command": "subscribe"})
        payload = []
        for index in range(5000):
            payload.append(
                json.dumps(
                    {
                        "source": "cmd",
                        "event": "tool",
                        "session": "slow",
                        "pid": os.getpid(),
                        "cwd": root,
                        "tool": "shell_command",
                    }
                )
            )
        slow_writer.send_raw(("\n".join(payload) + "\n").encode())
        slow_writer.close()
        wait_for(
            lambda: (lambda s: any(x["id"] == "slow" and x["steps"] == 5000 for x in s["sessions"]))(
                status_json(base_env)
            ),
            timeout=30.0,
            message="slow session steps",
        )
        closed = False
        try:
            slow.sock.settimeout(2.0)
            received = 0
            while True:
                chunk = slow.sock.recv(65536)
                if not chunk:
                    closed = True
                    break
                received += len(chunk)
            assert received > 0
        except (ConnectionResetError, BrokenPipeError):
            closed = True
        assert closed, "slow subscriber was not dropped"
        slow.close()
        result = run_cli(["status", "--json"], base_env)
        assert result.returncode == 0

        terms_before = sum(1 for line in window_lines() if line.startswith("term "))
        result = run_cli(["hide"], base_env)
        assert result.returncode == 0
        snap = status_json(base_env)
        assert snap["pets"]["claude"]["hidden"] == "always" and snap["pets"]["cmd"]["hidden"] == "always"
        wait_for(
            lambda: sum(1 for line in window_lines() if line.startswith("term ")) > terms_before,
            timeout=3.0,
            message="window hidden",
        )

        terms_before = sum(1 for line in window_lines() if line.startswith("term "))
        starts_before = sum(1 for line in window_lines() if line.startswith("start "))
        result = run_cli(["show"], base_env)
        assert result.returncode == 0
        wait_for(
            lambda: sum(1 for line in window_lines() if line.startswith("start ")) > starts_before,
            timeout=3.0,
            message="window shown",
        )
        rc = stop_daemon(daemon)
        assert rc == 0, rc
        wait_for(
            lambda: sum(1 for line in window_lines() if line.startswith("term ")) > terms_before,
            timeout=3.0,
            message="window terminated at shutdown",
        )

        starts_before_restart = sum(1 for line in window_lines() if line.startswith("start "))
        daemon = start_daemon(base_env)
        snap = status_json(base_env)
        assert snap["sessions"] == []
        assert snap["pets"]["claude"]["seen"] is True
        assert snap["pets"]["claude"]["hidden"] == "no"
        assert snap["pets"]["claude"]["size"] == 75, snap
        assert snap["pets"]["cmd"]["size"] == 75, snap
        wait_for(
            lambda: sum(1 for line in window_lines() if line.startswith("start ")) > starts_before_restart,
            timeout=3.0,
            message="window on restart",
        )

        result = run_cli(["hide"], base_env)
        assert result.returncode == 0
        with open(os.path.join(root, "state", "cortex-pets", "state.json")) as handle:
            assert "always" in handle.read()
        rc = stop_daemon(daemon)
        assert rc == 0, rc
        starts_before_hidden = sum(1 for line in window_lines() if line.startswith("start "))
        daemon = start_daemon(base_env)
        snap = status_json(base_env)
        assert snap["pets"]["claude"]["hidden"] == "always" and snap["pets"]["cmd"]["hidden"] == "always"
        time.sleep(0.5)
        assert sum(1 for line in window_lines() if line.startswith("start ")) == starts_before_hidden
        result = run_cli(["show"], base_env)
        assert result.returncode == 0
        wait_for(
            lambda: sum(1 for line in window_lines() if line.startswith("start ")) > starts_before_hidden,
            timeout=3.0,
            message="window after show",
        )

        second = run_cli(["daemon"], base_env, timeout=5.0)
        assert second.returncode == 1, (second.returncode, second.stdout, second.stderr)
        assert "another" in second.stderr

        rc = stop_daemon(daemon)
        assert rc == 0, rc

        off_env = dict(base_env)
        off_env["XDG_RUNTIME_DIR"] = os.path.join(root, "runtime-off")
        os.makedirs(off_env["XDG_RUNTIME_DIR"], exist_ok=True)
        for command in (["show"], ["hide"], ["status"]):
            result = run_cli(command, off_env)
            assert result.returncode == 3, (command, result.returncode, result.stdout, result.stderr)
            assert "The service is not running. Start it with: cortex-pets start" in result.stderr
        result = run_cli(["frobnicate"], off_env)
        assert result.returncode == 2 and "--help" in result.stderr
        result = run_cli(["status", "extra"], off_env)
        assert result.returncode == 2 and "help status" in result.stderr
        result = run_cli(["--version"], off_env)
        assert result.returncode == 0 and VERSION in result.stdout
        result = run_cli(["--help"], off_env)
        assert result.returncode == 0 and "Usage: cortex-pets" in result.stdout
        assert "See 'cortex-pets help <command>' for more." in result.stdout
        result = run_cli(["show", "--help"], off_env)
        assert result.returncode == 0 and "Usage: cortex-pets show [pet]" in result.stdout
        result = run_cli(["help", "status"], off_env)
        assert result.returncode == 0 and "Usage: cortex-pets status" in result.stdout
        result = subprocess.run(
            [CLI, "setup"], env=off_env, stdin=subprocess.DEVNULL, text=True, capture_output=True, timeout=5.0
        )
        assert result.returncode == 2, (result.returncode, result.stdout, result.stderr)
        result = run_cli(["setup", "codex"], off_env)
        assert result.returncode == 1 and "coming soon" in result.stderr

        size_state = os.path.join(root, "state-size-off")
        os.makedirs(os.path.join(size_state, "cortex-pets"), exist_ok=True)
        state_path = os.path.join(size_state, "cortex-pets", "state.json")
        with open(state_path, "w") as handle:
            json.dump(
                {
                    "version": 1,
                    "pets": {
                        "claude": {"seen": True, "hidden": "always", "size": 100},
                        "cmd": {"seen": True, "hidden": "no", "size": 100},
                    },
                },
                handle,
            )
        size_env = dict(off_env)
        size_env["XDG_RUNTIME_DIR"] = os.path.join(root, "runtime-size-off")
        os.makedirs(size_env["XDG_RUNTIME_DIR"], exist_ok=True)
        size_env["XDG_STATE_HOME"] = size_state

        result = run_cli(["size"], size_env)
        assert result.returncode == 0 and result.stdout == "claude 100%\ncmd 100%\n", (
            result.returncode,
            result.stdout,
            result.stderr,
        )
        result = run_cli(["size", "claude"], size_env)
        assert result.returncode == 0 and result.stdout == "claude 100%\n", result.stdout
        result = run_cli(["size", "claude", "75"], size_env)
        assert result.returncode == 0 and result.stdout == "", (result.returncode, result.stdout, result.stderr)
        with open(state_path) as handle:
            state = json.load(handle)
        assert state["pets"]["claude"]["size"] == 75 and state["pets"]["cmd"]["size"] == 100, state
        assert state["pets"]["claude"]["seen"] is True and state["pets"]["claude"]["hidden"] == "always", state
        result = run_cli(["size", "claude"], size_env)
        assert result.returncode == 0 and result.stdout == "claude 75%\n", result.stdout
        result = run_cli(["size", "50%"], size_env)
        assert result.returncode == 0 and result.stdout == ""
        result = run_cli(["size"], size_env)
        assert result.returncode == 0 and result.stdout == "claude 50%\ncmd 50%\n", result.stdout
        with open(state_path) as handle:
            state = json.load(handle)
        assert state["pets"]["claude"]["size"] == 50 and state["pets"]["cmd"]["size"] == 50, state
        result = run_cli(["size", "cmd", "75%"], size_env)
        assert result.returncode == 0 and result.stdout == ""
        with open(state_path) as handle:
            state = json.load(handle)
        assert state["pets"]["claude"]["size"] == 50 and state["pets"]["cmd"]["size"] == 75, state
        result = run_cli(["size", "cmd"], size_env)
        assert result.returncode == 0 and result.stdout == "cmd 75%\n", result.stdout

        usage_cases = [
            (["size", "60"], "unknown size '60'; choose 50, 75 or 100"),
            (["size", "60%"], "unknown size '60%'; choose 50, 75 or 100"),
            (["size", "-x"], "unexpected argument '-x'"),
            (["size", "foo"], "unknown pet 'foo'"),
            (["size", "claude", "x"], "unknown size 'x'; choose 50, 75 or 100"),
            (["size", "claude", "-x"], "unexpected argument '-x'"),
            (["size", "claude", "60"], "unknown size '60'; choose 50, 75 or 100"),
            (["size", "75", "claude"], "unexpected argument 'claude'"),
            (["size", "claude", "75", "extra"], "unexpected argument 'extra'"),
        ]
        for args, message in usage_cases:
            result = run_cli(args, size_env)
            assert result.returncode == 2, (args, result.returncode, result.stdout, result.stderr)
            assert message in result.stderr, (args, result.stderr)
            assert "Try 'cortex-pets help size' for more information." in result.stderr, (args, result.stderr)
            assert result.stdout == "", (args, result.stdout)

        expected_size_help = (
            "Usage: cortex-pets size [pet] [percent]\n"
            "\n"
            "Show or set the size of the windows. Works with or without the service.\n"
            "\n"
            "Arguments:\n"
            "  pet           claude or cmd; both when left out\n"
            "  percent       50, 75 or 100; prints the size when left out\n"
            "\n"
            "Options:\n"
            "  -h, --help    Show this help\n"
        )
        result = run_cli(["help", "size"], size_env)
        assert result.returncode == 0 and result.stdout == expected_size_help, result.stdout
        result = run_cli(["size", "--help"], size_env)
        assert result.returncode == 0 and result.stdout == expected_size_help, result.stdout
        result = run_cli(["--help"], size_env)
        assert result.returncode == 0 and "  size [pet] [percent]  Show or set the window size\n" in result.stdout

        setup_env = dict(off_env)
        setup_env["HOME"] = os.path.join(root, "setup-home")
        setup_env["CLAUDE_CONFIG_DIR"] = os.path.join(root, "setup-claude")
        os.makedirs(setup_env["HOME"], exist_ok=True)
        os.makedirs(setup_env["CLAUDE_CONFIG_DIR"], exist_ok=True)
        result = run_cli(["setup", "claude"], setup_env)
        assert result.returncode == 0, (result.returncode, result.stdout, result.stderr)
        settings_path = os.path.join(setup_env["CLAUDE_CONFIG_DIR"], "settings.json")
        with open(settings_path) as handle:
            settings_text = handle.read()
        assert "UserPromptSubmit" in settings_text
        assert "cortex-pets notify claude 2>/dev/null || true" in settings_text
        result = run_cli(["setup", "claude"], setup_env)
        assert result.returncode == 0 and "already set up" in result.stdout
        result = run_cli(["setup", "--remove", "claude"], setup_env)
        assert result.returncode == 0
        result = run_cli(["setup", "cmd"], setup_env)
        assert result.returncode == 0
        mod_path = os.path.join(setup_env["HOME"], ".commandcode", "mods", "cortex-pets.ts")
        with open(mod_path) as handle:
            assert handle.readline().startswith("const CORTEX_PETS_MOD")
        result = run_cli(["setup", "cmd"], setup_env)
        assert result.returncode == 0 and "already set up" in result.stdout
        result = run_cli(["setup", "--remove", "--all"], setup_env)
        assert result.returncode == 0
        assert not os.path.exists(mod_path)

        stale_env = dict(base_env)
        stale_env["XDG_RUNTIME_DIR"] = os.path.join(root, "runtime-stale")
        stale_socket_path = os.path.join(stale_env["XDG_RUNTIME_DIR"], "cortex-pets", "socket")
        os.makedirs(os.path.dirname(stale_socket_path), exist_ok=True)
        os.chmod(os.path.dirname(stale_socket_path), 0o700)
        stale_sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        stale_sock.bind(stale_socket_path)
        stale_sock.close()
        stale_daemon = start_daemon_with(stale_env, daemon_log, stale_socket_path)
        snap = status_json(stale_env)
        assert snap["pets"]["claude"]["hidden"] == "no"
        rc = stop_daemon(stale_daemon)
        assert rc == 0, rc

        runtime_zero = os.path.join(root, "runtime-notify-zero")
        zero_env = dict(base_env)
        zero_env["XDG_RUNTIME_DIR"] = runtime_zero
        zero_env["PATH"] = os.path.dirname(CLI) + os.pathsep + zero_env.get("PATH", "")
        zero_env.pop("CLAUDE_PID", None)
        zero_env.pop("CLAUDE_CODE_ENTRYPOINT", None)
        zero_server = capture_server(runtime_zero)
        zero_hook = {
            "session_id": "notify-zero",
            "transcript_path": os.path.join(root, "notify-zero.jsonl"),
            "cwd": os.path.join(root, "NotifyZero"),
            "hook_event_name": "UserPromptSubmit",
        }
        result = run_detached_shell("cortex-pets notify claude 2>/dev/null || true", zero_env, json.dumps(zero_hook))
        assert result.returncode == 0, result.returncode
        zero_lines = zero_server.finish()
        assert len(zero_lines) == 1, zero_lines
        assert zero_lines[0]["pid"] == 0 and zero_lines[0]["event"] == "UserPromptSubmit", zero_lines

        runtime_fake = os.path.join(root, "runtime-notify-fake")
        fake_env = dict(zero_env)
        fake_env["XDG_RUNTIME_DIR"] = runtime_fake
        fake_server = capture_server(runtime_fake)
        fake_bin = os.path.join(root, "fake-bin")
        os.makedirs(fake_bin, exist_ok=True)
        fake_claude = os.path.join(fake_bin, "claude")
        shutil.copy2("/bin/sh", fake_claude)
        os.chmod(fake_claude, 0o755)
        fake_hook = {
            "session_id": "notify-fake",
            "transcript_path": os.path.join(root, "notify-fake.jsonl"),
            "cwd": os.path.join(root, "NotifyFake"),
            "hook_event_name": "UserPromptSubmit",
        }
        inner = shlex.quote(CLI) + " notify claude 2>/dev/null || true"
        command = "sh -c " + shlex.quote(inner)
        proc = subprocess.Popen(
            [fake_claude, "-c", command],
            env=fake_env,
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
        )
        try:
            out, err = proc.communicate(input=json.dumps(fake_hook), timeout=5.0)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait(timeout=5.0)
            raise AssertionError("fake claude timed out")
        assert proc.returncode == 0, (proc.returncode, out, err)
        fake_lines = fake_server.finish()
        assert len(fake_lines) == 1, fake_lines
        assert fake_lines[0]["pid"] == proc.pid, (proc.pid, fake_lines)

        runtime_delay = os.path.join(root, "runtime-notify-delay")
        delay_env = dict(zero_env)
        delay_env["XDG_RUNTIME_DIR"] = runtime_delay
        delay_server = capture_server(runtime_delay)
        delay_hook = {
            "session_id": "notify-delay",
            "transcript_path": os.path.join(root, "notify-delay.jsonl"),
            "cwd": os.path.join(root, "NotifyDelay"),
            "hook_event_name": "UserPromptSubmit",
        }
        proc = subprocess.Popen(
            [CLI, "notify", "claude"],
            env=delay_env,
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
        )
        proc.stdin.write(json.dumps(delay_hook))
        proc.stdin.flush()
        time.sleep(0.6)
        proc.stdin.close()
        proc.wait(timeout=5.0)
        delay_out = proc.stdout.read()
        delay_err = proc.stderr.read()
        assert proc.returncode == 0 and delay_out == "" and delay_err == "", (proc.returncode, delay_out, delay_err)
        delay_lines = delay_server.finish()
        assert len(delay_lines) == 1 and delay_lines[0]["event"] == "UserPromptSubmit", delay_lines

        timeout_env = dict(off_env)
        timeout_env.pop("CLAUDE_PID", None)
        timeout_env.pop("CLAUDE_CODE_ENTRYPOINT", None)
        proc = subprocess.Popen(
            [CLI, "notify", "claude"],
            env=timeout_env,
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
        )
        start = time.monotonic()
        try:
            proc.wait(timeout=2.5)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait(timeout=5.0)
            raise AssertionError("notify waited longer than 2.5 s for stdin")
        elapsed = time.monotonic() - start
        assert elapsed < 2.5, elapsed
        assert proc.returncode == 0, proc.returncode
        proc.stdin.close()
        timeout_out = proc.stdout.read()
        timeout_err = proc.stderr.read()
        assert timeout_out == "" and timeout_err == "", (timeout_out, timeout_err)

        hanging_env = dict(off_env)
        hanging_env["XDG_RUNTIME_DIR"] = os.path.join(root, "runtime-hang")
        hang_socket_path = os.path.join(hanging_env["XDG_RUNTIME_DIR"], "cortex-pets", "socket")
        os.makedirs(os.path.dirname(hang_socket_path), exist_ok=True)
        os.chmod(os.path.dirname(hang_socket_path), 0o700)
        hang_server = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        hang_server.bind(hang_socket_path)
        hang_server.listen(64)
        start = time.monotonic()
        result = notify(hanging_env, hook, timeout=2.0)
        elapsed = time.monotonic() - start
        assert result.returncode == 0 and result.stdout == "" and result.stderr == ""
        assert elapsed < 0.3, elapsed
        start = time.monotonic()
        result = run_cli(["show"], hanging_env, timeout=4.0)
        elapsed = time.monotonic() - start
        assert result.returncode == 3, (result.returncode, result.stdout, result.stderr)
        assert "The service is not running. Start it with: cortex-pets start" in result.stderr
        assert elapsed < 2.5, elapsed
        hang_server.close()

        old_runtime = os.path.join(root, "runtime-old-size")
        old_socket_path = os.path.join(old_runtime, "cortex-pets", "socket")
        os.makedirs(os.path.dirname(old_socket_path), exist_ok=True)
        os.chmod(old_runtime, 0o700)
        old_state = os.path.join(root, "state-old-size")
        os.makedirs(os.path.join(old_state, "cortex-pets"), exist_ok=True)
        old_state_path = os.path.join(old_state, "cortex-pets", "state.json")
        with open(old_state_path, "w") as handle:
            handle.write(
                '{"version":1,"pets":{"claude":{"seen":true,"hidden":"no","size":100},'
                '"cmd":{"seen":true,"hidden":"no","size":100}}}\n'
            )
        with open(old_state_path) as handle:
            old_before = handle.read()
        old_server = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        old_server.bind(old_socket_path)
        old_server.listen(4)
        old_connections = []
        old_stop = threading.Event()

        def hold_old():
            try:
                conn, _ = old_server.accept()
                old_connections.append(conn)
                old_stop.wait(3.0)
            except OSError:
                pass

        old_thread = threading.Thread(target=hold_old, daemon=True)
        old_thread.start()
        old_env = dict(base_env)
        old_env["XDG_RUNTIME_DIR"] = old_runtime
        old_env["XDG_STATE_HOME"] = old_state
        result = run_cli(["size", "claude", "50"], old_env, timeout=5.0)
        assert result.returncode == 1, (result.returncode, result.stdout, result.stderr)
        assert result.stdout == "", result.stdout
        assert (
            "The running service is older than this command. Restart it with: cortex-pets stop && cortex-pets start"
            in result.stderr
        ), result.stderr
        with open(old_state_path) as handle:
            old_after = handle.read()
        assert old_after == old_before, (old_before, old_after)
        result = run_cli(["size", "claude"], old_env, timeout=5.0)
        assert result.returncode == 0 and result.stdout == "claude 100%\n", (
            result.returncode,
            result.stdout,
            result.stderr,
        )
        old_stop.set()
        old_thread.join(timeout=2.0)
        for conn in old_connections:
            try:
                conn.close()
            except OSError:
                pass
        old_server.close()
        try:
            os.unlink(old_socket_path)
        except OSError:
            pass
    finally:
        for proc in daemons:
            if proc.poll() is None:
                proc.terminate()
                try:
                    proc.wait(timeout=2.0)
                except subprocess.TimeoutExpired:
                    proc.kill()
        for child in children:
            if child.poll() is None:
                child.kill()
        for line in window_lines():
            parts = line.split()
            if parts and parts[0] == "start":
                try:
                    os.kill(int(parts[1]), signal.SIGTERM)
                except OSError:
                    pass
        shutil.rmtree(root, ignore_errors=True)


def start_daemon_with(env, log_path, path_override):
    log_handle = open(log_path, "ab")
    proc = subprocess.Popen([CLI, "daemon"], env=env, stdout=log_handle, stderr=log_handle)
    wait_for(lambda: os.path.exists(path_override), timeout=5.0, message="stale daemon socket")
    wait_for(
        lambda: run_cli(["status", "--json"], env, timeout=5.0).returncode == 0,
        timeout=5.0,
        message="stale daemon status",
    )
    return proc


if __name__ == "__main__":
    main()
