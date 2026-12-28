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

A computer with little free memory can refuse the start of a program, and WSL
can lose its connection. WSL can also lose the end of a long output, although
the program ends with no failure. Such a result is not a result of the program,
thus the script starts the program again. It shows the output of the last start
only. The shell writes a mark after the last byte of each output stream, and a
stream with no mark is not complete. The script removes the marks.

Refer to docs/build.md.
"""
from __future__ import annotations

import base64
import shutil
import subprocess
import sys
import time

EXIT_STOPPED = 125
INPUT_OPTION = "--input"
INPUT_FILE_OPTION = "--input-file"

# The largest number of starts of one program.
START_COUNT = 5

# The exit status and the end of the message of the shell when the system refuses the start of a program.
START_REFUSALS = ((126, b": Invalid argument"), (2, b": Cannot fork"))

# The shell writes this mark after the last byte of each output stream, and it keeps the exit status of the program.
END_TEXT = "wsl_run.py: end"
END_MARK = b"\0" + END_TEXT.encode("ascii") + b"\0"
END_COMMANDS = f"""status=$?
printf '\\000{END_TEXT}\\000'
printf '\\000{END_TEXT}\\000' >&2
exit $status
"""

# The exit status of wsl.exe for an error of its own, and a part of its message, which is UTF-16 text.
WSL_EXIT_FAILED = 0xFFFFFFFF
WSL_ERROR = "Error code: Wsl/".encode("utf-16-le")


def shell_word(text: str) -> str:
    """Return the text as one word for the shell."""
    return "'" + text.replace("'", "'\\''") + "'"


def standard_input() -> bytes:
    """Return the bytes of the standard input stream. A terminal and a missing stream give no bytes."""
    if sys.stdin is None or sys.stdin.isatty():
        return b""
    return sys.stdin.buffer.read()


def start_failed(status: int, output: bytes, error: bytes) -> bool:
    """Tell if the result comes from the shell or from WSL. The shell gives a message of one line."""
    if status & 0xFFFFFFFF == WSL_EXIT_FAILED:
        return WSL_ERROR in output or WSL_ERROR in error
    lines = error.splitlines()
    return len(lines) == 1 and lines[0].startswith(b"/bin/sh: ") and any(
        status == refused and lines[0].endswith(end) for refused, end in START_REFUSALS)


def output_lost(status: int, output: bytes, error: bytes) -> bool:
    """Tell if WSL lost the end of an output stream. A script that stops before the program writes no mark."""
    return status != EXIT_STOPPED and not (output.endswith(END_MARK) and error.endswith(END_MARK))


def stream_write(stream, data: bytes) -> None:
    """Write bytes to a standard stream of the script, if it has the stream."""
    if stream is not None:
        stream.buffer.write(data)
        stream.flush()


def shell_run(wsl: str, script: bytes) -> int:
    """Run a script in the shell, and return its exit status. A start that failed occurs again, and so does a start
    whose output is not complete."""
    for count in range(1, START_COUNT + 1):
        result = subprocess.run([wsl, "--exec", "/bin/sh", "-s"], input=script, capture_output=True)
        output = result.stdout.removesuffix(END_MARK)
        error = result.stderr.removesuffix(END_MARK)
        lost = output_lost(result.returncode, result.stdout, result.stderr)
        if count == START_COUNT or not (lost or start_failed(result.returncode, output, error)):
            break
        time.sleep(count)
    stream_write(sys.stdout, output)
    stream_write(sys.stderr, error)
    if lost and result.returncode == 0:
        print("wsl_run.py stopped: WSL lost the end of the output at each start.", file=sys.stderr)
        return EXIT_STOPPED
    return result.returncode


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
    script = f"program=$(wslpath -u {program}) || exit {EXIT_STOPPED}\n{command}\n{END_COMMANDS}"
    try:
        data = script.encode("utf-8")
    except UnicodeEncodeError:
        print("wsl_run.py stopped: an argument is not correct Unicode text.", file=sys.stderr)
        return EXIT_STOPPED
    sys.stdout.flush()
    return shell_run(wsl, data)


if __name__ == "__main__":
    sys.exit(main())
