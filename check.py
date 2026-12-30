#!/usr/bin/env python3
"""Format the source files, build the project, and run its tests with one command.

Usage: python check.py [options]

The script first applies clang-format to the C source files that the branch
changes, and it makes the line endings of the changed files the same. Then it
uses each CMake preset that is available on this computer. For each preset,
it makes the build files, builds the executables, and runs the tests. With
--commit, a check that passes also makes a commit. With --pr, it also pushes
the branch and makes a pull request. A check that fails makes no commit and
no pull request.

With --root, the script checks a different project: usually a project that
has this library as a submodule. It first copies its tool files into the root
of that project. Thus the files next to this script are the only source of the
rules.

Refer to docs/check-script.md.
"""
from __future__ import annotations

import argparse
import ctypes
import difflib
import functools
import json
import os
import platform
import shutil
import subprocess
import sys
import tempfile
import time
from dataclasses import dataclass
from pathlib import Path

# The directory of this script. Its tool files are the source of the rules of each project.
SCRIPT_DIRECTORY = Path(__file__).resolve().parent
# The project that the script checks. The option --root changes it.
ROOT = SCRIPT_DIRECTORY
PRESETS_NAME = "CMakePresets.json"
# The files of the tools that a different root gets as copies.
TOOL_FILES = (".clang-format", ".clang-tidy", ".clangd")
COMPILER_VARIABLE = "CMAKE_C_COMPILER"
SYSTEM_VARIABLE = "CMAKE_SYSTEM_NAME"
HOST_SYSTEM = platform.system()
HOST_SYSTEM_MACRO = "${hostSystemName}"
# The first start of the Windows Subsystem for Linux can use many seconds.
WSL_PROBE_SECONDS = 60
REMOTE = "origin"
FALLBACK_BASE_BRANCH = "main"

FORMAT_CONFIG = SCRIPT_DIRECTORY / ".clang-format"
FORMAT_SUFFIXES = (".c", ".h")
LINE_ENDING = b"\n"
# A file that has a zero byte in its first bytes is not a text file.
BINARY_PROBE_SIZE = 8000

EXIT_PASSED = 0
EXIT_FAILED = 1
EXIT_STOPPED = 2


class StopError(Exception):
    """A condition that stops the script. It is not a build failure or a test failure."""


@dataclass(frozen=True)
class Preset:
    """One CMake preset that the script can check."""

    name: str
    compiler: str | None
    system: str | None
    enabled: bool
    has_tests: bool

    @property
    def obstacle(self) -> str | None:
        """Return the cause that prevents the check of the preset, or None."""
        if not self.enabled:
            return f"not for a {HOST_SYSTEM} computer"
        if self.compiler is not None and shutil.which(self.compiler) is None:
            return f"no compiler '{self.compiler}'"
        if self.system is None or self.system == HOST_SYSTEM:
            return None
        if HOST_SYSTEM == "Windows" and self.system == "Linux":
            return None if wsl_starts_programs() else "no Linux distribution that WSL can start"
        return f"this computer cannot start a program for {self.system}"

    @property
    def available(self) -> bool:
        return self.obstacle is None


@dataclass(frozen=True)
class Publication:
    """The commit and the pull request that follow a check that passes."""

    branch: str
    base: str
    tested_tree: str
    open_request: str | None


# ----------------------------------------------------------------------------
# Programs
# ----------------------------------------------------------------------------


def tool(name: str) -> str:
    """Return the path of a program, or stop if the program is not on the PATH."""
    path = shutil.which(name)
    if path is None:
        raise StopError(f"The program '{name}' is not on the PATH.")
    return path


def run_visible(command: list[str]) -> bool:
    """Run a command that writes to the terminal. Return True if its exit status is zero."""
    sys.stdout.flush()
    return subprocess.run(command, cwd=ROOT).returncode == 0


def git(*arguments: str, env: dict | None = None) -> str:
    """Run a git command and return its output. Stop if the command fails."""
    result = subprocess.run(
        [tool("git"), *arguments], cwd=ROOT, env=env, capture_output=True, text=True,
        encoding="utf-8", errors="replace",
    )
    if result.returncode != 0:
        raise StopError(f"'git {' '.join(arguments)}' failed:\n{result.stderr.strip()}")
    return result.stdout.strip()


def git_try(*arguments: str) -> str | None:
    """Run a git command and return its output, or None if the command fails."""
    try:
        return git(*arguments)
    except StopError:
        return None


@functools.lru_cache(maxsize=None)
def wsl_starts_programs() -> bool:
    """Return True if the Windows Subsystem for Linux can start a Linux program."""
    wsl = shutil.which("wsl")
    if wsl is None:
        return False
    try:
        result = subprocess.run(
            [wsl, "--exec", "/bin/true"], stdin=subprocess.DEVNULL, capture_output=True,
            timeout=WSL_PROBE_SECONDS,
        )
    except (OSError, subprocess.TimeoutExpired):
        return False
    return result.returncode == 0


def base_branch() -> str:
    """Return the name of the default branch of the remote repository."""
    name = git_try("symbolic-ref", "--short", "-q", f"refs/remotes/{REMOTE}/HEAD")
    return name.removeprefix(f"{REMOTE}/") if name else FALLBACK_BASE_BRANCH


# ----------------------------------------------------------------------------
# Tool files
# ----------------------------------------------------------------------------


def copy_tool_files() -> int:
    """Copy the tool files of the script into a different root. Return the number of changed files."""
    if ROOT == SCRIPT_DIRECTORY:
        return 0
    print("\n==> tool files")
    changed = 0
    for name in TOOL_FILES:
        source = SCRIPT_DIRECTORY / name
        target = ROOT / name
        if not source.is_file():
            raise StopError(f"The file {name} is not in the directory of the script.")
        data = source.read_bytes()
        if target.is_file() and target.read_bytes() == data:
            continue
        target.write_bytes(data)
        changed += 1
        print(f"  {name}: copied from {source.parent.name}")
    print(f"<== tool files: {changed} changed")
    return changed


# ----------------------------------------------------------------------------
# Format
# ----------------------------------------------------------------------------


def format_file_names(all_files: bool, base: str) -> list[str] | None:
    """Return the files that the format step examines, or None without a git work tree.

    The default is the touched files: each file that is different from the
    start of the branch, and each new file that git does not ignore.
    """
    if git_try("rev-parse", "--is-inside-work-tree") != "true":
        return None
    if all_files:
        names = git("ls-files", "--cached", "--others", "--exclude-standard", "-z")
    else:
        start = git_try("merge-base", "HEAD", f"refs/remotes/{REMOTE}/{base}") or "HEAD"
        names = "\0".join((
            git("diff", "--name-only", "-z", "--diff-filter=ACMR", start),
            git("ls-files", "--others", "--exclude-standard", "-z"),
        ))
    return sorted({name for name in names.split("\0") if name})


def kept_file_names(names: list[str]) -> set[str]:
    """Return the files that .gitattributes marks with -text. The format step keeps their bytes."""
    if not names:
        return set()
    result = subprocess.run(
        [tool("git"), "check-attr", "--stdin", "-z", "text"], cwd=ROOT,
        input="\0".join(names).encode("utf-8"), capture_output=True,
    )
    if result.returncode != 0:
        message = result.stderr.decode("utf-8", errors="replace").strip()
        raise StopError(f"'git check-attr' failed:\n{message}")
    # The output has three fields for each file: the name, the attribute, and its value.
    fields = result.stdout.decode("utf-8", errors="replace").split("\0")
    return {fields[index] for index in range(0, len(fields) - 2, 3) if fields[index + 2] == "unset"}


def normalize_line_endings(data: bytes) -> bytes:
    data = data.replace(b"\r\n", b"\n").replace(b"\r", b"\n")
    return data if LINE_ENDING == b"\n" else data.replace(b"\n", LINE_ENDING)


def clang_format(name: str, data: bytes) -> bytes:
    """Return the C source text with the format rules of the project applied."""
    if not FORMAT_CONFIG.is_file():
        raise StopError(f"The file {FORMAT_CONFIG.name} is not in the directory of the script.")
    result = subprocess.run(
        [tool("clang-format"), f"--style=file:{FORMAT_CONFIG}", f"--assume-filename={name}"],
        input=data, cwd=ROOT, capture_output=True,
    )
    if result.returncode != 0:
        message = result.stderr.decode("utf-8", errors="replace").strip()
        raise StopError(f"clang-format failed for '{name}':\n{message}")
    return result.stdout


def print_difference(name: str, before: bytes, after: bytes) -> None:
    lines = difflib.unified_diff(
        before.decode("utf-8", errors="replace").splitlines(),
        after.decode("utf-8", errors="replace").splitlines(),
        f"a/{name}", f"b/{name}", lineterm="",
    )
    print("\n".join(lines))


def format_files(all_files: bool, base: str, preview: bool) -> int:
    """Format the C source files and make the line endings the same.

    A file that .gitattributes marks with -text keeps its bytes. Return the
    number of files that are different after the step. With preview, show
    the differences and change no file.
    """
    print(f"\n==> format{' (preview)' if preview else ''}")
    names = format_file_names(all_files, base)
    if names is None:
        print("The directory is not a git work tree. The script formats no files.")
        return 0
    kept = kept_file_names(names)
    changed = 0
    for name in names:
        path = ROOT / name
        if name in kept or path.is_symlink() or not path.is_file():
            continue
        original = path.read_bytes()
        if b"\0" in original[:BINARY_PROBE_SIZE]:
            continue
        is_source = name.endswith(FORMAT_SUFFIXES)
        result = normalize_line_endings(clang_format(name, original) if is_source else original)
        if result == original:
            continue
        changed += 1
        plain = normalize_line_endings(original)
        print(f"  {name}: {'line endings' if result == plain else 'format'}")
        if not preview:
            path.write_bytes(result)
        elif result != plain:
            print_difference(name, plain, result)
    scope = "all files" if all_files else "touched files"
    print(f"<== format: examined {len(names)} files ({scope}), "
          f"{changed} {'to change' if preview else 'changed'}")
    return changed


# ----------------------------------------------------------------------------
# Presets
# ----------------------------------------------------------------------------


def condition_holds(name: str, condition: dict | None) -> bool:
    """Return the value of the condition of a preset. A preset without a condition is enabled.

    The function knows the condition types that compare two texts, and the
    macro for the name of the host system.
    """
    if condition is None:
        return True
    kind = condition.get("type")
    if kind not in ("equals", "notEquals"):
        raise StopError(f"The preset '{name}' has a condition of the type '{kind}'. "
                        "check.py cannot calculate that type.")
    left, right = (str(condition.get(side, "")).replace(HOST_SYSTEM_MACRO, HOST_SYSTEM)
                   for side in ("lhs", "rhs"))
    return (left == right) == (kind == "equals")


def read_presets(path: Path, files: list[dict]) -> None:
    """Add the data of a presets file, and of each file that it includes, to the list."""
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError) as error:
        raise StopError(f"Cannot read {path}: {error}") from error
    files.append(data)
    for name in data.get("include", []):
        read_presets(path.parent / name, files)


def load_presets() -> list[Preset]:
    """Return each preset in the presets files that has a build preset."""
    files: list[dict] = []
    read_presets(ROOT / PRESETS_NAME, files)
    configure = {preset["name"]: preset for data in files for preset in data.get("configurePresets", [])}
    build = {preset["name"] for data in files for preset in data.get("buildPresets", [])}
    test = {preset["name"] for data in files for preset in data.get("testPresets", [])
            if not preset.get("hidden")}

    def inherited(name: str, read):
        """Return the first value that 'read' finds in the preset or in a preset that it inherits."""
        preset = configure.get(name, {})
        value = read(preset)
        if value is not None:
            return value
        parents = preset.get("inherits", [])
        for parent in [parents] if isinstance(parents, str) else parents:
            value = inherited(parent, read)
            if value is not None:
                return value
        return None

    def cache_variable(name: str, variable: str) -> str | None:
        def read(preset: dict) -> str | None:
            value = preset.get("cacheVariables", {}).get(variable)
            if isinstance(value, dict):
                value = value.get("value")
            return None if value is None else str(value)

        return inherited(name, read)

    return [
        Preset(
            name,
            cache_variable(name, COMPILER_VARIABLE),
            cache_variable(name, SYSTEM_VARIABLE),
            condition_holds(name, inherited(name, lambda preset: preset.get("condition"))),
            name in test,
        )
        for name, preset in configure.items()
        if not preset.get("hidden") and name in build
    ]


def select_presets(presets: list[Preset], names: list[str]) -> list[Preset]:
    """Return the presets to check. An empty name list selects each available preset."""
    if not names:
        return [preset for preset in presets if preset.available]
    by_name = {preset.name: preset for preset in presets}
    selected = []
    for name in dict.fromkeys(names):
        preset = by_name.get(name)
        if preset is None:
            raise StopError(f"'{name}' is not a preset. The presets are: {', '.join(by_name)}.")
        if not preset.available:
            raise StopError(f"The preset '{name}' is not available: {preset.obstacle}.")
        selected.append(preset)
    return selected


def list_presets(presets: list[Preset]) -> None:
    width = max((len(preset.name) for preset in presets), default=0)
    for preset in presets:
        state = "available" if preset.available else f"not available: {preset.obstacle}"
        print(f"  {preset.name:<{width}}  {state}")


# ----------------------------------------------------------------------------
# Build and tests
# ----------------------------------------------------------------------------


def usable_processor_count() -> int:
    """Return the number of the processors that this process and its children can use."""
    if hasattr(os, "sched_getaffinity"):
        return len(os.sched_getaffinity(0))
    if HOST_SYSTEM == "Windows":
        kernel = ctypes.WinDLL("kernel32")
        kernel.GetCurrentProcess.restype = ctypes.c_void_p
        kernel.GetProcessAffinityMask.argtypes = [ctypes.c_void_p] * 3
        usable, installed = ctypes.c_size_t(), ctypes.c_size_t()
        # The mask is zero for a process with threads in more than one group of processors.
        if kernel.GetProcessAffinityMask(kernel.GetCurrentProcess(), ctypes.byref(usable), ctypes.byref(installed)):
            return bin(usable.value).count("1") or os.cpu_count() or 1
    return os.cpu_count() or 1


def check_preset(preset: Preset, fresh: bool) -> str | None:
    """Build and test one preset. Return the name of the step that failed, or None."""
    cmake = tool("cmake")
    steps = [
        ("build files", [cmake, "--preset", preset.name] + (["--fresh"] if fresh else [])),
        ("build", [cmake, "--build", "--preset", preset.name]),
    ]
    if preset.has_tests:
        # With the mode 0, a program that cannot start or that crashes opens no dialog of Windows.
        # CTest itself counts each processor of the computer. More tests than usable processors make each test slow, and a
        # good test then reaches its time limit.
        steps.append(("tests", [tool("ctest"), "--preset", preset.name, "--parallel", str(usable_processor_count()),
                                "--interactive-debug-mode", "0"]))
    for step, command in steps:
        print(f"\n==> {preset.name}: {step}")
        started = time.monotonic()
        passed = run_visible(command)
        print(f"<== {preset.name}: {step} {'passed' if passed else 'FAILED'} "
              f"({time.monotonic() - started:.1f} s)")
        if not passed:
            return step
    return None


def check_presets(presets: list[Preset], selected: list[Preset], fresh: bool) -> bool:
    """Check each selected preset, print a summary, and return True if all passed."""
    failures = {preset.name: check_preset(preset, fresh) for preset in selected}
    chosen = {preset.name for preset in selected}
    width = max(len(preset.name) for preset in presets)
    print("\nSummary:")
    for preset in presets:
        if preset.name not in chosen:
            result = f"skipped ({preset.obstacle or 'not selected'})"
        elif failures[preset.name]:
            result = f"FAILED at the step '{failures[preset.name]}'"
        else:
            result = "passed" if preset.has_tests else "passed (no tests)"
        print(f"  {preset.name:<{width}}  {result}")
    return not any(failures.values())


# ----------------------------------------------------------------------------
# Commit and pull request
# ----------------------------------------------------------------------------


def work_tree_hash() -> str:
    """Return the tree hash of the files in the work tree that git does not ignore.

    A temporary index holds the files. The index of the repository does not change.
    """
    with tempfile.TemporaryDirectory() as directory:
        env = dict(os.environ, GIT_INDEX_FILE=str(Path(directory) / "index"))
        git("read-tree", "HEAD", env=env)
        git("add", "--all", env=env)
        return git("write-tree", env=env)


def work_tree_is_clean() -> bool:
    return git("status", "--porcelain") == ""


def submodules_are_clean() -> bool:
    """Tell if no submodule has a change that is not in a commit of that submodule.

    The index of the project holds only the commit of a submodule. Thus the hash of the work tree and the commit of
    the project cannot contain such a change, but the build compiles it.
    """
    return git("submodule", "foreach", "--quiet", "--recursive", "git status --porcelain") == ""


def open_pull_request(branch: str) -> str | None:
    """Return the address of the open pull request for the branch, or None."""
    result = subprocess.run(
        [tool("gh"), "pr", "list", "--head", branch, "--state", "open", "--json", "url", "--limit", "1"],
        cwd=ROOT, capture_output=True, text=True, encoding="utf-8", errors="replace",
    )
    if result.returncode != 0:
        raise StopError(f"'gh pr list' failed:\n{result.stderr.strip()}")
    found = json.loads(result.stdout or "[]")
    return found[0]["url"] if found else None


def require_text_file(option: str, name: str | None) -> None:
    if name is None:
        return
    path = Path(name)
    if not path.is_file() or not path.read_text(encoding="utf-8", errors="replace").strip():
        raise StopError(f"{option}: '{name}' is not a file that contains text.")


def prepare_publication(arguments: argparse.Namespace, base: str) -> Publication | None:
    """Examine the conditions for the commit and the pull request before the build starts."""
    if not (arguments.commit or arguments.pr):
        return None
    branch = git("symbolic-ref", "--short", "-q", "HEAD")
    if not submodules_are_clean():
        raise StopError("A submodule has changes that are not in a commit of that submodule. "
                        "The commit of this project cannot contain them. Make the commit in the submodule first.")
    require_text_file("--message-file", arguments.message_file)
    open_request = None
    if arguments.pr:
        if branch == base:
            raise StopError(f"The current branch is the base branch '{base}'. "
                            "Make the pull request from a different branch.")
        if not arguments.commit and not work_tree_is_clean():
            raise StopError("The work tree has changes that are not in a commit. "
                            "Use --commit, or make the commit before the check.")
        open_request = open_pull_request(branch)
        if open_request is None:
            if not arguments.title or not arguments.body_file:
                raise StopError("The branch has no open pull request. "
                                "Give --title and --body-file for the pull request.")
            require_text_file("--body-file", arguments.body_file)
    return Publication(branch, base, work_tree_hash(), open_request)


def commit(arguments: argparse.Namespace) -> None:
    """Put all changes of the work tree in one commit."""
    if work_tree_is_clean():
        print("\nThe work tree has no changes. The script makes no commit.")
        return
    git("add", "--all")
    print("\n==> commit")
    print(git("status", "--short"))
    message = (["--file", arguments.message_file] if arguments.message_file
               else ["--message", arguments.message])
    if not run_visible([tool("git"), "commit", *message]):
        raise StopError("'git commit' failed. The changes stay in the index.")


def publish(arguments: argparse.Namespace, publication: Publication) -> None:
    """Push the branch, and make the pull request if the branch has none."""
    print("\n==> pull request")
    if not run_visible([tool("git"), "push", "--set-upstream", REMOTE, publication.branch]):
        raise StopError("'git push' failed.")
    if publication.open_request:
        print(f"The open pull request contains the commits of the branch: {publication.open_request}")
        return
    command = [
        tool("gh"), "pr", "create", "--base", publication.base, "--head", publication.branch,
        "--title", arguments.title, "--body-file", arguments.body_file,
    ]
    if not run_visible(command):
        raise StopError("'gh pr create' failed. The branch is on the remote repository.")


# ----------------------------------------------------------------------------
# Command line
# ----------------------------------------------------------------------------


def parse_arguments() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Format the source files, build the project, and run its tests. "
                    "Optionally make a commit and a pull request after a check that passes.",
    )
    parser.add_argument("--root", metavar="DIRECTORY",
                        help="check the project in this directory, and copy the tool files into it "
                             "(default: the directory of the script)")
    parser.add_argument("--preset", action="append", default=[], metavar="NAME",
                        help="check only this preset; give the option again for more presets "
                             "(default: each preset that is available on this computer)")
    parser.add_argument("--list", action="store_true", help="show the presets and stop")
    parser.add_argument("--fresh", action="store_true",
                        help="make the build files again from an empty CMake cache")
    format_group = parser.add_argument_group("format")
    format_group.add_argument("--format-all", action="store_true",
                              help="format all files of the repository "
                                   "(default: only the files that the branch changes)")
    format_group.add_argument("--format-preview", action="store_true",
                              help="show the changes of the format step, change no file, and stop")
    commit_group = parser.add_argument_group("commit")
    commit_group.add_argument("--commit", action="store_true",
                              help="after a check that passes, put all changes in one commit")
    message = commit_group.add_mutually_exclusive_group()
    message.add_argument("--message", metavar="TEXT", help="the commit message")
    message.add_argument("--message-file", metavar="FILE", help="a file that contains the commit message")
    request_group = parser.add_argument_group("pull request")
    request_group.add_argument("--pr", action="store_true",
                               help="after a check that passes, push the branch and make a pull request")
    request_group.add_argument("--title", metavar="TEXT", help="the title of the pull request")
    request_group.add_argument("--body-file", metavar="FILE",
                               help="a file that contains the description of the pull request")
    request_group.add_argument("--base", metavar="BRANCH",
                               help="the branch that receives the pull request "
                                    "(default: the default branch of the remote repository)")
    arguments = parser.parse_args()

    has_message = arguments.message is not None or arguments.message_file is not None
    if arguments.commit and not has_message:
        parser.error("--commit needs --message or --message-file")
    if has_message and not arguments.commit:
        parser.error("--message and --message-file need --commit")
    if arguments.message is not None and not arguments.message.strip():
        parser.error("--message needs text")
    if not arguments.pr and (arguments.title or arguments.body_file or arguments.base):
        parser.error("--title, --body-file and --base need --pr")
    if arguments.format_preview and (arguments.commit or arguments.pr):
        parser.error("--format-preview does not go with --commit or --pr")
    # git and gh start in the root directory. A relative path names a file of the current directory.
    if arguments.message_file is not None:
        arguments.message_file = str(Path(arguments.message_file).resolve())
    if arguments.body_file is not None:
        arguments.body_file = str(Path(arguments.body_file).resolve())
    return arguments


def run(arguments: argparse.Namespace) -> int:
    global ROOT
    if arguments.root is not None:
        ROOT = Path(arguments.root).resolve()
        if not (ROOT / PRESETS_NAME).is_file():
            raise StopError(f"The directory '{ROOT}' has no {PRESETS_NAME}.")
    presets = load_presets()
    if arguments.list:
        list_presets(presets)
        return EXIT_PASSED
    base = arguments.base or base_branch()
    if arguments.format_preview:
        return EXIT_FAILED if format_files(arguments.format_all, base, preview=True) else EXIT_PASSED
    selected = select_presets(presets, arguments.preset)
    if not selected:
        raise StopError("No preset is available on this computer. Use --list to see the presets.")
    copy_tool_files()
    format_files(arguments.format_all, base, preview=False)
    publication = prepare_publication(arguments, base)

    if not check_presets(presets, selected, arguments.fresh):
        print("\nThe check FAILED.")
        if publication:
            print("The script made no commit and no pull request.")
        return EXIT_FAILED
    print("\nThe check passed.")
    if publication is None:
        return EXIT_PASSED

    if work_tree_hash() != publication.tested_tree:
        raise StopError("The work tree changed during the check. Do the check again.")
    if arguments.commit:
        commit(arguments)
    if arguments.pr:
        if git("rev-parse", "HEAD^{tree}") != publication.tested_tree:
            raise StopError("The last commit does not contain the files that the check tested. "
                            "The script made no pull request.")
        publish(arguments, publication)
    return EXIT_PASSED


def main() -> int:
    for stream in (sys.stdout, sys.stderr):
        stream.reconfigure(errors="replace")
    try:
        return run(parse_arguments())
    except StopError as error:
        print(f"\ncheck.py stopped: {error}", file=sys.stderr)
        return EXIT_STOPPED
    except KeyboardInterrupt:
        print("\ncheck.py stopped: interrupted.", file=sys.stderr)
        return EXIT_STOPPED


if __name__ == "__main__":
    sys.exit(main())
