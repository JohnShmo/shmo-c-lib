# Check script

The file `check.py` formats the source files, builds the libraries and the tests, and runs the tests with one command. It can also make a commit and a pull request after the tests pass.

The script can also check a project that uses shmo as a submodule. Refer to [A different project](#a-different-project).

## Requirements

- Python 3.9 or a later version
- The tools for the build. Refer to [Build](build.md).
- Git, for the format step and for the options `--commit` and `--pr`
- clang-format, if the format step finds C source files
- The GitHub command line tool `gh`, for the option `--pr`
- On Windows, WSL with one Linux distribution, for the presets that make Linux executables

## Procedure

1. Open a terminal in the root directory of the repository.

2. Start the check.

   ```
   python check.py
   ```

3. Read the summary at the end of the output.

The script first does the format step. Refer to [Format](#format). Then, for each preset, it does these steps in sequence:

| Step | Command |
| --- | --- |
| `build files` | `cmake --preset <preset>` |
| `build` | `cmake --build --preset <preset>` |
| `tests` | `ctest --preset <preset> --parallel <count> --interactive-debug-mode 0` |

If a step fails, the script does not do the subsequent steps of that preset. It continues with the next preset.

The step `tests` runs more than one test at the same time, one for each processor that the script can use. A program that starts the script can permit only some of the processors of the computer. A test that does not stop in its time limit fails. Refer to [Tests](build.md#tests).

With `--interactive-debug-mode 0`, a test opens no error dialog of Windows. A program that cannot start, or that crashes, fails its test immediately.

## Format

The format step changes files in the work tree. It does two operations on each file that it examines:

1. If the file name ends with `.c` or `.h`, it applies clang-format with the rules in `.clang-format` of shmo.

2. It changes each line ending to one line feed character.

The step ignores a file that is not a text file. It also ignores a file that `.gitattributes` marks with `-text`. Such a file keeps each byte. A test input that contains a CR on purpose is an example. The step also ignores a submodule.

### Touched files

Without the option `--format-all`, the step examines only the touched files. A file is a touched file in these conditions:

- The file is different from the commit where the branch started.
- The file is new, and git does not ignore it.

The branch starts at its last common commit with the base branch of the remote `origin`.

With the option `--format-all`, the step examines each file in the repository that git does not ignore.

### Preview

The option `--format-preview` shows the changes of the format step. It changes no file. It does not do the build, the tests, the commit, or the pull request.

```
python check.py --format-preview
```

To see the changes for all files, use the two options together.

```
python check.py --format-all --format-preview
```

For each C source file, the output shows the differences. For a file that has only different line endings, the output shows the file name.

Without a git work tree, the script does not do the format step.

## Presets

The script reads the presets from `CMakePresets.json`, and from each file that its list `include` names. A preset is available in these conditions:

- The compiler of the preset is on the `PATH`.
- The condition of the preset in `CMakePresets.json` is true on this computer.
- The computer can start the executables of the preset.

The third condition applies to the presets `linux-x64-debug` and `linux-x64-release`. Those presets make Linux executables on a Windows computer, and their tests run in WSL. To find if WSL can start a program, the script starts the program `/bin/true` in the default distribution. Refer to [Build](build.md).

Without the option `--preset`, the script checks each available preset. The summary shows each preset that is not available as `skipped`, with the cause.

With the option `--preset`, the script checks only the presets that the command names. The script stops if one of these presets is not available.

To see the presets and their state, use the option `--list`.

```
python check.py --list
```

## A different project

A project that uses shmo as a submodule can use this script for its own check. The option `--root` gives the root directory of that project. The project then needs these files:

- `CMakePresets.json` in its root directory. It can include the presets file of shmo with its list `include`.
- A git work tree, for the format step, the commit, and the pull request.

```
python shmo-c-lib/check.py --root .
```

With `--root`, the script first copies its tool files into the root directory: `.clang-format`, `.clang-tidy`, and `.clangd`. It writes only a file that is different. Thus the project has the same rules as shmo, and the files of shmo are the only source of the rules. Change a rule in shmo, and not in the copy. The next check writes the copy again.

The format step uses `.clang-format` of shmo. All other steps work in the root directory: the git commands, the build, the tests, the commit, and the pull request.

A small `check.py` in the root of the project can start this script with `--root`. Then the command in the root is the same as the command in shmo.

## Options

| Option | Function |
| --- | --- |
| `--root DIRECTORY` | Checks the project in this directory, and copies the tool files into it. The default is the directory of the script. |
| `--preset NAME` | Checks only this preset. Give the option again for each additional preset. |
| `--list` | Shows the presets and stops. |
| `--fresh` | Makes the build files again from an empty CMake cache. |
| `--format-all` | Does the format step for all files, not only for the touched files. |
| `--format-preview` | Shows the changes of the format step, changes no file, and stops. |
| `--commit` | Makes a commit after a check that passes. |
| `--message TEXT` | Gives the commit message. |
| `--message-file FILE` | Gives a file that contains the commit message. |
| `--pr` | Pushes the branch and makes a pull request after a check that passes. |
| `--title TEXT` | Gives the title of the pull request. |
| `--body-file FILE` | Gives a file that contains the description of the pull request. |
| `--base BRANCH` | Gives the branch that receives the pull request. The default is the default branch of the remote repository. |

## Commit

The option `--commit` needs `--message` or `--message-file`.

```
python check.py --commit --message "Add the arena"
```

After a check that passes, the script puts all changes of the work tree in one commit. The commit contains each file that git does not ignore. Before the check, make sure that the work tree contains only the files for the commit.

The commit contains the changes of the format step.

If the work tree has no changes, the script makes no commit.

## Pull request

The option `--pr` pushes the current branch to the remote `origin`. Then it makes a pull request with `gh`.

```
python check.py --commit --message-file build/message.txt --pr --title "Add the arena" --body-file build/body.txt
```

These rules apply:

- The current branch must not be the base branch.
- Without `--commit`, the work tree must have no changes after the format step.
- If the branch has no open pull request, the command must give `--title` and `--body-file`.
- If the branch has an open pull request, the script only pushes the branch.
- A submodule must have no change that is not in a commit of that submodule. The commit of the project holds only the commit of a submodule, thus it cannot contain such a change. This rule applies to `--commit` also.

The script examines these rules before the build starts.

A relative path of `--message-file` or of `--body-file` is a path from the current directory, also with `--root`.

## Tested files

The commit and the pull request contain exactly the files that the check tested. After the format step, the script calculates a hash of the work tree. The script stops in these conditions:

- The work tree changed during the build or the tests.
- The last commit does not contain the files that the check tested.

## Exit status

| Exit status | Meaning |
| --- | --- |
| 0 | The check passed. The script completed the commit and the pull request that the command requested. |
| 1 | A build or a test failed. The script made no commit and no pull request. |
| 2 | The script stopped for a different cause. The message gives the cause. |

With the option `--format-preview`, the exit status is 0 if the format step has no changes to make. If it has changes to make, the exit status is 1.
