#!/usr/bin/env python3
import gzip
import os
import re
import shlex
import shutil
import stat
import subprocess
import sys
import tempfile
from pathlib import Path


def installed_prefix(build_dir):
    cache = Path(build_dir) / "CMakeCache.txt"
    for line in cache.read_text().splitlines():
        if line.startswith("CMAKE_INSTALL_PREFIX:PATH="):
            return line.split("=", 1)[1]
    raise AssertionError("CMAKE_INSTALL_PREFIX not found")


def run(command, **kwargs):
    return subprocess.run(command, text=True, capture_output=True, **kwargs)


def install_tree(cmake, build_dir, destdir):
    env = os.environ.copy()
    env["DESTDIR"] = destdir
    result = run([cmake, "--install", build_dir], env=env)
    assert result.returncode == 0, result.stdout + result.stderr


def check_files(root, expected):
    seen = {}
    for path in root.rglob("*"):
        if path.is_file() or path.is_symlink():
            relative = path.relative_to(root).as_posix()
            seen[relative] = stat.S_IMODE(path.lstat().st_mode)
    assert seen == expected, (seen, expected)


def check_unit(root, prefix):
    bindir = prefix.rstrip("/") + "/bin"
    expected = (
        "[Unit]\n"
        "Description=Cortex Pets, small windows that show what your coding agents do\n"
        "Documentation=man:cortex-pets(1)\n"
        "PartOf=graphical-session.target\n"
        "After=graphical-session.target\n"
        "\n"
        "[Service]\n"
        f"ExecStart={bindir}/cortex-pets daemon\n"
        "Restart=on-failure\n"
        "RestartSec=2\n"
        "NoNewPrivileges=yes\n"
        "\n"
        "[Install]\n"
        "WantedBy=graphical-session.target\n"
    )
    unit_path = root / "lib/systemd/user/cortex-pets.service"
    assert unit_path.read_text() == expected, unit_path.read_text()


def check_systemd_analyze(root, prefix, temp_root):
    if not (root / "share/man/man1/cortex-pets.1.gz").exists():
        return
    analyze = shutil.which("systemd-analyze")
    if analyze is None:
        return
    unit_path = root / "lib/systemd/user/cortex-pets.service"
    program = root / "bin/cortex-pets"
    copy_path = temp_root / "cortex-pets.service"
    lines = unit_path.read_text().splitlines()
    replaced = [f"ExecStart={program} daemon" if line.startswith("ExecStart=") else line for line in lines]
    copy_path.write_text("\n".join(replaced) + "\n")
    env = os.environ.copy()
    env["MANPATH"] = str(root / "share/man")
    try:
        result = run([analyze, "--user", "verify", str(copy_path)], env=env, timeout=30)
    except (OSError, subprocess.TimeoutExpired):
        return
    output = result.stdout + result.stderr
    unit_lines = [line for line in output.splitlines() if "cortex-pets.service" in line]
    assert not unit_lines, output
    if result.returncode != 0:
        return


def help_commands(binary):
    result = run([str(binary), "--help"])
    assert result.returncode == 0, result.stdout + result.stderr
    commands = []
    in_commands = False
    for line in result.stdout.splitlines():
        if line.strip() == "Commands:":
            in_commands = True
            continue
        if not in_commands:
            continue
        if not line.strip() or not line.startswith("  ") or line.strip().endswith(":"):
            break
        first = line.strip().split()[0]
        for name in first.split(","):
            if name:
                commands.append(name)
    assert commands, result.stdout
    return commands


def man_text(installed_gz, temp_root):
    output = temp_root / "cortex-pets.1"
    output.write_bytes(gzip.decompress(installed_gz.read_bytes()))
    return output


def check_man_page(root, temp_root, binary):
    installed = root / "share/man/man1/cortex-pets.1.gz"
    page = man_text(installed, temp_root)
    text = page.read_text()
    sections = [
        "NAME",
        "SYNOPSIS",
        "DESCRIPTION",
        "COMMANDS",
        "OPTIONS",
        "EXIT STATUS",
        "FILES",
        "ENVIRONMENT",
        "EXAMPLES",
        "SEE ALSO",
    ]
    for section in sections:
        assert re.search(r"^\.SH " + re.escape(section) + r"$", text, re.MULTILINE), section
    for option in ("\\-\\-json", "\\-\\-remove", "\\-\\-all", "\\-h", "\\-\\-help", "\\-V", "\\-\\-version"):
        assert option in text, option
    for command in help_commands(binary):
        assert re.search(r"\b" + re.escape(command) + r"\b", text), command
    man = shutil.which("man")
    if man is not None:
        result = run([man, "--warnings", "-l", str(page)])
        assert result.returncode == 0, result.stdout + result.stderr
        assert result.stderr == "", result.stderr
        return
    groff = shutil.which("groff")
    if groff is not None:
        result = run([groff, "-man", "-ww", "-z", str(page)])
        assert result.returncode == 0, result.stdout + result.stderr
        assert result.stderr == "", result.stderr


def bash_completion(script, words, cword):
    lines = ["source " + shlex.quote(str(script))]
    lines.append("COMP_WORDS=(" + " ".join(shlex.quote(word) for word in words) + ")")
    lines.append(f"COMP_CWORD={cword}")
    lines.append("_cortex_pets")
    lines.append("printf '%s\\n' \"${COMPREPLY[@]}\"")
    result = run(["bash", "--norc", "-c", "\n".join(lines)])
    assert result.returncode == 0, result.stderr
    return [line for line in result.stdout.splitlines() if line]


ZSH_COMPLETION_DRIVER = r"""
zmodload zsh/zpty || exit 2
typeset -F SECONDS=0
completion_dir=$1
dump_file=$2

wait_for() {
    local expected=$1
    local output=""
    local -F deadline
    deadline=$(( SECONDS + 10.0 ))
    while (( SECONDS < deadline )); do
        if zpty -r -t inner chunk 2>/dev/null; then
            output+="$chunk"
            if [[ $output == *"$expected"* ]]; then
                return 0
            fi
        else
            sleep 0.05
        fi
    done
    print -r -- "timed out waiting for ${expected}: ${(q)output}" >&2
    return 1
}

zpty -b inner env TERM=dumb zsh -f -i
zpty -w inner "PROMPT=''; RPROMPT=''; setopt no_beep; fpath=(${(q)completion_dir} \$fpath); autoload -Uz compinit; compinit -u -d ${(q)dump_file}; zstyle ':completion:*' menu no; print -n 'READY'_'MARK'"
wait_for READY_MARK || exit 1

zpty -w -n inner "cortex-pets size cl"$'\t'
wait_for claude || exit 1

zpty -w -n inner $'\x15cortex-pets size claude 7\t'
wait_for 75 || exit 1

zpty -w -n inner $'\x15cortex-pets size 75 \t@DONE@'
wait_for "size 75 @DONE@" || exit 1

zpty -d inner
""".lstrip()


def check_completions(root, binary):
    bash_script = root / "share/bash-completion/completions/cortex-pets"
    zsh_script = root / "share/zsh/vendor-completions/_cortex-pets"
    bash_text = bash_script.read_text()
    zsh_text = zsh_script.read_text()
    assert zsh_text.splitlines()[0].strip() == "#compdef cortex-pets"
    commands = help_commands(binary) + ["help"]
    for command in commands:
        assert re.search(r"\b" + re.escape(command) + r"\b", bash_text), command
        assert re.search(r"\b" + re.escape(command) + r"\b", zsh_text), command
    for internal in ("daemon", "notify"):
        assert not re.search(r"\b" + internal + r"\b", bash_text), internal
        assert not re.search(r"\b" + internal + r"\b", zsh_text), internal
    stub = bash_completion(bash_script, ["cortex-pets", "st"], 1)
    assert set(stub) == {"start", "stop", "status"}, stub
    hidden = bash_completion(bash_script, ["cortex-pets", "hide", ""], 2)
    assert {"claude", "cmd"} <= set(hidden), hidden
    setup = bash_completion(bash_script, ["cortex-pets", "setup", "cl"], 2)
    assert set(setup) == {"claude"}, setup
    status = bash_completion(bash_script, ["cortex-pets", "status", "--"], 2)
    assert "--json" in status, status
    size_first = bash_completion(bash_script, ["cortex-pets", "size", ""], 2)
    assert set(size_first) == {"claude", "cmd", "50", "75", "100", "-h", "--help"}, size_first
    assert bash_completion(bash_script, ["cortex-pets", "size", "cl"], 2) == ["claude"]
    size_pet = bash_completion(bash_script, ["cortex-pets", "size", "claude", ""], 3)
    assert set(size_pet) == {"50", "75", "100", "-h", "--help"}, size_pet
    assert bash_completion(bash_script, ["cortex-pets", "size", "claude", "7"], 3) == ["75"]
    size_value = bash_completion(bash_script, ["cortex-pets", "size", "75", ""], 3)
    assert set(size_value) == {"-h", "--help"}, size_value
    zsh = shutil.which("zsh")
    if zsh is not None:
        result = run([zsh, "-n", str(zsh_script)])
        assert result.returncode == 0, result.stdout + result.stderr
        assert result.stderr == "", result.stderr
        with tempfile.TemporaryDirectory(prefix="cortex-pets-zsh-") as temp:
            temp_root = Path(temp)
            driver = temp_root / "driver.zsh"
            driver.write_text(ZSH_COMPLETION_DRIVER)
            empty = temp_root / "empty"
            empty.mkdir()
            result = run(
                [zsh, "-f", str(driver), str(zsh_script.parent), str(temp_root / "zcompdump")],
                cwd=empty,
                timeout=45,
            )
            assert result.returncode == 0, result.stdout + result.stderr


def main():
    if len(sys.argv) != 4:
        return 2
    cmake, build_dir, source_dir = sys.argv[1:4]
    prefix = installed_prefix(build_dir)
    with tempfile.TemporaryDirectory(prefix="cortex-pets-install-") as temp:
        temp_root = Path(temp)
        destdir = temp_root / "dest"
        destdir.mkdir()
        install_tree(cmake, build_dir, str(destdir))
        root = destdir / prefix.lstrip("/")
        expected_files = {
            "bin/cortex-pets": 0o755,
            "libexec/cortex-pets/cortex-pets-window": 0o755,
            "lib/systemd/user/cortex-pets.service": 0o644,
            "share/man/man1/cortex-pets.1.gz": 0o644,
            "share/bash-completion/completions/cortex-pets": 0o644,
            "share/zsh/vendor-completions/_cortex-pets": 0o644,
            "share/doc/cortex-pets/copyright": 0o644,
        }
        check_files(root, expected_files)
        check_unit(root, prefix)
        check_man_page(root, temp_root, root / "bin/cortex-pets")
        check_completions(root, root / "bin/cortex-pets")
        check_systemd_analyze(root, prefix, temp_root)
    return 0


if __name__ == "__main__":
    sys.exit(main())
