#!/usr/bin/env python3
"""Start a Linux program in the Windows Subsystem for Linux, and give its exit status.

Usage: python wsl_run.py [--input | --input-file <file>] <program> [argument ...]

The program is a file with a Windows path. The script gives each argument to
the program with no change. It sends the command to a shell in the default
distribution as text, because the command line of wsl.exe can change an
argument that contains a space, a quotation mark or a backslash.

The shell reads the command from its standard input stream. Thus the program
does not get the standard input stream of the script. With the option --input,
the script reads its standard input stream to the end, puts the bytes in the
command, and the program reads them from a pipe. With the option
--input-file, the program reads the file: its standard input stream is no
pipe. Without an option, the script does not read the stream: a test tool can
give each test a stream that stays open, and the script must not wait for its
end.

Refer to docs/build.md.
"""
from __future__ import annotations

import base64
import shutil
import subprocess
import sys

EXIT_STOPPED = 125
INPUT_OPTION = "--input"
INPUT_FILE_OPTION = "--input-file"


def shell_word(text: str) -> str:
    """Return the text as one word for the shell."""
    return "'" + text.replace("'", "'\\''") + "'"


def standard_input() -> bytes:
    """Return the bytes of the standard input stream. A terminal and a missing stream give no bytes."""
    if sys.stdin is None or sys.stdin.isatty():
        return b""
    return sys.stdin.buffer.read()


def main() -> int:
    words = sys.argv[1:]
    with_input = bool(words) and words[0] == INPUT_OPTION
    input_file = words[1] if len(words) > 1 and words[0] == INPUT_FILE_OPTION else None
    if input_file is not None:
        words = words[2:]
    elif with_input:
        words = words[1:]
    if not words:
        print("wsl_run.py stopped: give the file of a Linux program.", file=sys.stderr)
        return EXIT_STOPPED
    wsl = shutil.which("wsl")
    if wsl is None:
        print("wsl_run.py stopped: the program 'wsl' is not on the PATH.", file=sys.stderr)
        return EXIT_STOPPED
    program = shell_word(words[0].replace("\\", "/"))
    arguments = " ".join(shell_word(argument) for argument in words[1:])
    command = f'"$program" {arguments}'
    input_bytes = standard_input() if with_input else b""
    if input_bytes:
        command = f"printf '%s' {base64.b64encode(input_bytes).decode('ascii')} | base64 -d | {command}"
    if input_file is not None:
        path = shell_word(input_file.replace("\\", "/"))
        command = f"input=$(wslpath -u {path}) || exit {EXIT_STOPPED}\n{command} < \"$input\""
    script = f"program=$(wslpath -u {program}) || exit {EXIT_STOPPED}\n{command}\n"
    try:
        data = script.encode("utf-8")
    except UnicodeEncodeError:
        print("wsl_run.py stopped: an argument is not correct Unicode text.", file=sys.stderr)
        return EXIT_STOPPED
    sys.stdout.flush()
    return subprocess.run([wsl, "--exec", "/bin/sh", "-s"], input=data).returncode


if __name__ == "__main__":
    sys.exit(main())
