# shmo

shmo is a base library in C99 for Windows and Linux. A program can use it with or without the C runtime library.

The library gives:

- Primitive types, facts about the C compiler and the platform, and assertions
- Spans, memory operations, and an arena
- Maps with string keys or number keys, a stable sort, and a binary search
- Strings that do not need a terminator, a string builder, and UTF-8
- Integers and floating-point numbers as text, in the two directions
- A JSON parser and a JSON writer
- Input and output through files, with the standard streams as files
- Memory, directories, environment variables, and the path of the program from the operating system
- The start of a program that does not use the C runtime library, with the arguments of the command line in UTF-8
- The functions that the output of the C compiler needs when a program does not use the C runtime library

The source code contains no extensions of the C language. A macro in `include/shmo/compiler.h` gives one name to each feature of a C compiler that the library uses.

## Contents

| Directory | Contents |
| --- | --- |
| `include/shmo/` | The headers |
| `src/` | The source files |
| `tests/` | The tests |
| `cmake/` | The build rules for a project that uses the library |
| `docs/` | The documentation |

## Build

```
cmake --preset clang-debug
cmake --build --preset clang-debug
ctest --preset clang-debug --parallel
```

`python check.py` formats the changed source files, and builds and tests each preset that is available on the computer. Refer to [Build](docs/build.md) and [Check script](docs/check-script.md).

## A small program

```c
#include "shmo/file_io.h"
#include "shmo/start.h"
#include "shmo/string_utilities.h"

i32 main(string_list args) {
    char digits[STRING_NUMBER_SIZE_MAX];

    io_print(STRING_LITERAL("arguments: "));
    io_print(string_from_u64(SPAN_FROM_ARRAY(digits), args.size, 10));
    io_print(STRING_LITERAL("\n"));
    return 0;
}
```

The build of this program uses `shmo_target_link`. Refer to [Build](docs/build.md).

## Documents

| Document | Subject |
| --- | --- |
| [Interface rules](docs/interface-rules.md) | The rules that each function follows: the destination `span`, the `_size` functions, and the error code of the thread |
| [Base layer](docs/base-layer.md) | Platform facts, primitive types, common macros, memory functions, collections, maps, the sort, and the runtime library |
| [Platform layer](docs/platform-layer.md) | The interface to the operating system, the start of a program, and the Linux and Windows details |
| [File input and output](docs/file-io.md) | Files, the standard streams, `io_print`, and `io_scan` |
| [String utilities](docs/string-utilities.md) | The `string` type and its functions, numbers as text, the string builder, and UTF-8 |
| [Command line](docs/command-line.md) | The division of a Windows command line into arguments |
| [JSON](docs/json.md) | The parse of a JSON text into values, the access to the values, and the writer |
| [TOML](docs/toml.md) | The parse of a TOML text into values with their places, and the access to the values |
| [Build](docs/build.md) | The libraries, the use in a project, presets, build rules, tests, and the tool files |
| [Check script](docs/check-script.md) | `check.py`: format, build, tests, commit, and pull request with one command |

## License

MIT. Refer to [LICENSE](LICENSE).
