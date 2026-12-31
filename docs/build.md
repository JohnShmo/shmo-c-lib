# Build

shmo is a library in C99. CMake makes the build files. Ninja runs the build.

## Requirements

- Windows or Linux
- CMake 4.0 or a later version
- Ninja
- One C compiler: Clang, GCC, or MSVC

The build stops on a platform that has no platform layer. Refer to [Platform layer](platform-layer.md).

| Operating system | Processors | Compilers |
| --- | --- | --- |
| Windows | x64, 32-bit x86, ARM64 | Clang, GCC, MSVC |
| Linux | x64, 32-bit x86, ARM64, 32-bit ARM, 64-bit RISC-V, 32-bit RISC-V | Clang, GCC |

A 32-bit processor must have instructions for floating-point numbers.

## Libraries

The build makes three libraries.

| Library | Kind | Contents |
| --- | --- | --- |
| `shmo` | Shared | The base layer, the arena, the strings, the command line, JSON, the files, the platform layer, and the remainder of a floating-point division |
| `shmo_runtime` | Shared | The functions that the output of the C compiler needs: the memory functions, the helper functions for 64-bit integers, and on Windows the stack probe function. Refer to [Base layer](base-layer.md). |
| `shmo_start` | Static | The entry point of an executable, and the objects that each Windows image needs. Refer to [Platform layer](platform-layer.md). |
| `shmo_static`, `shmo_runtime_static`, `shmo_start_static` | Static | The same functions as `shmo`, `shmo_runtime`, and `shmo_start`, for a program that needs no library of shmo when it runs. Refer to [Static libraries](#static-libraries). |

On Windows, the files are `shmo.dll` and `shmo_runtime.dll`, with the import libraries `shmo.lib` and `shmo_runtime.lib`. GCC on Windows writes `libshmo.dll` and `libshmo.dll.a`. On Linux, the files are `libshmo.so` and `libshmo_runtime.so`.

`shmo` uses `shmo_runtime`. Each function is in one library only. A shared library exports only the functions of its interface. These are the functions that a header declares with `SHMO_API` or `SHMO_RUNTIME_API`, and the functions that the C compiler calls.

An image is an executable or a shared library. An image that uses shmo has one of two forms:

| Form | Libraries | Start of an executable |
| --- | --- | --- |
| Without the C runtime library | `shmo`, `shmo_runtime`, `shmo_start` | `platform_process_start`. It calls `i32 main(string_list args)`. |
| With the C runtime library | `shmo` | The start code of the C runtime library. It calls the C function `main`. |

An image with the C runtime library does not link `shmo_start` and does not include `shmo/start.h`. The C runtime library then supplies the memory functions and the helper functions to the code of that image. Thus the two libraries do not have objects with the same names in one image.

### Static libraries

The static libraries put the functions of shmo into the program. The program is then one file. It needs no library of shmo when it runs.

| Form | Static libraries |
| --- | --- |
| Without the C runtime library | `shmo_start_static`, `shmo_static`, `shmo_runtime_static` |
| With the C runtime library | `shmo_static` |

These rules apply:

- Each static library defines the macro `SHMO_STATIC` for itself and for each program that links it. A function then has no mark for import or export. Refer to [Base layer](base-layer.md#exported-functions).
- An image that links the static libraries exports no function of them. The helper functions and the stack probe function also have no export.
- Only `shmo_start_static` has the objects that each Windows image needs. A program with the C runtime library gets them from the C runtime library.
- On Windows, `shmo_static` gives `kernel32` to the program.
- MSVC writes the name of a C runtime library into each object. The option `/Zl` keeps it out of the static libraries. Thus the program selects the form of the C runtime library, or uses none.
- The code can go to each address. Thus an executable and a shared library can link the static libraries.
- For Linux on 32-bit x86, the usual static libraries have fixed addresses. A second set is for shared libraries: `shmo_static_pic`, `shmo_runtime_static_pic`, and `shmo_start_static_pic`. `shmo_target_link` selects the set. On that processor, a program with the C runtime library that links `shmo_static` is not position-independent.
- On Linux, a program without the C runtime library has no interpreter, unless it links a shared library: the linker gets `--no-dynamic-linker`. The kernel starts the program, and `platform_process_run` makes its thread-local block. Refer to [Platform layer](platform-layer.md#thread-local-objects-on-linux).
- A GNU linker reads each static library one time. The start library has objects that the other two need on Windows. Thus `shmo_target_link` gives the three libraries to such a linker as one group.

On Windows, the files are `shmo_static.lib`, `shmo_runtime_static.lib`, and `shmo_start_static.lib`. GCC writes `libshmo_static.a` and the two others in the same form. On Linux, the files are `libshmo_static.a`, `libshmo_runtime_static.a`, and `libshmo_start_static.a`.

### A shared library with its own copy

A shared library can link the static libraries. It then has a copy of shmo of its own. It needs no library of shmo when it runs, and it has no entry point. A program with the C runtime library and a program without it can use such a library.

These rules apply:

- Each copy of shmo in a process has its own error code for each thread.
- On Windows, each copy keeps the rest of a line that the console gave. Read the console with one copy only.
- The program can link the library, or it can load the library while it runs.
- On Linux, the copy finds the environment of the process with no start code. Refer to [Platform layer](platform-layer.md#environment-on-linux).
- On Windows, the library with thread-local objects gets their directory from `shmo_start_static`. The linker gets `/NOENTRY`.

### The prefix of the symbols

The linker sees each function of the static libraries in the program. A function of the program with external linkage cannot have the same name. The option `SHMO_STATIC_SYMBOL_PREFIX` gives each function of the static libraries a symbol name with a prefix. Then the program can have its own function `io_write`.

```
set(SHMO_STATIC_SYMBOL_PREFIX tool_ CACHE STRING "The prefix of the symbols of the static libraries.")
add_subdirectory(shmo-c-lib)
```

The symbol of the function `io_write` is then `tool_io_write`. These rules apply:

- The default value is empty: each symbol has the name of its function.
- The prefix must be the start of a C name. It has letters, digits, and `_`, and it does not start with a digit.
- The shared libraries `shmo` and `shmo_runtime` keep their names.
- The option `SHMO_SHARED_SYMBOL_PREFIX` adds a second set of shared libraries whose symbols have a prefix: `shmo_prefixed`, `shmo_runtime_prefixed`, and `shmo_start_prefixed`. With the empty default value, the build has no such set.
- On Linux, the dynamic loader can give a call in a shared library to a function of the program that has the same name. The second set has no such names.
- The source code of the library and of its programs does not change. A program that includes the headers of shmo calls `io_write`.
- The entry point also gets the prefix: `tool_platform_process_start`. `shmo_target_link` gives its name to the linker.
- The functions that the C compiler calls keep their names. Examples are `memcpy`, the helper functions for 64-bit integers, and the stack probe function.
- Code that does not include the headers declares the function with the prefix. An example is the output of a code generator.

The configure step reads the headers of shmo. For each function that a header declares, it writes one macro to the file `shmo/symbol_names.h` in the build directory:

```
#define io_write tool_io_write
```

Each set with a prefix defines the macro `SHMO_SYMBOL_NAMES` for itself and for each program that links it. `compiler.h` then includes the file. The assembler files include `compiler.h` also.

To add a function to a header, write its name on the first line of the declaration. The configure step stops if a line has no name. `SHMO_INTERNAL_FUNCTIONS` in `CMakeLists.txt` has the functions with external linkage that no header declares. The test `symbol_names_have_prefix` finds a function that is absent from the two lists.

## Use in a project

A project that uses shmo includes the file `cmake/shmo.cmake` in its top directory, and then adds the directory of the library.

```
include(shmo-c-lib/cmake/shmo.cmake)
add_subdirectory(shmo-c-lib)

add_executable(tool src/main.c)
shmo_target_link(tool)
```

`cmake/shmo.cmake` enables the languages of the library, and defines two functions. It also sets the start command for the tests of a Linux build on a Windows computer.

| Function | Operation |
| --- | --- |
| `shmo_target_link(target)` | Links `shmo`, `shmo_runtime`, and `shmo_start` to the target, and gives the target the build rules of an image without the C runtime library |
| `shmo_target_link(target C_RUNTIME)` | Links only `shmo` to the target. The target uses the C runtime library. |
| `shmo_target_link(target STATIC)` | Links the three static libraries to the target, and gives it the build rules of an image without the C runtime library |
| `shmo_target_link(target STATIC C_RUNTIME)` | Links only `shmo_static` to the target. The target uses the C runtime library. |
| `shmo_target_link(target STATIC LOADER)` | The same as `STATIC`, for an executable that also links a shared library. On Linux, the dynamic loader starts it. |
| `shmo_target_link(target VARIANT _prefixed)` | Links the set of libraries whose names end with `_prefixed`. `C_RUNTIME` is correct also. |
| `shmo_target_link(target STATIC VARIANT _names)` | The same for static libraries. The tests of shmo have a set `_names` of each kind. |
| `shmo_target_rules(target)` | Gives the target the build rules of an image without the C runtime library, and links no library |
| `shmo_target_rules(target prefix)` | The same rules for a target that links static libraries whose symbols have the prefix |

The option `SHMO_TESTS` adds the tests of shmo. Its default value is `ON` if shmo is the top project, and `OFF` if not.

Each image must be in the same directory as the shared libraries that it uses. On Linux, each image of `shmo_target_link` looks for its libraries in its own directory (`$ORIGIN`).

## Presets

`CMakePresets.json` contains one preset for each compiler and each build type. It also contains two presets that make Linux executables on a Windows computer. A project that uses shmo can include the file in its own presets file.

| Preset | Compiler | Build type |
| --- | --- | --- |
| `clang-debug` | Clang | Debug |
| `clang-release` | Clang | Release |
| `gcc-debug` | GCC | Debug |
| `gcc-release` | GCC | Release |
| `msvc-debug` | MSVC | Debug |
| `msvc-release` | MSVC | Release |
| `linux-x64-debug` | Clang, for Linux on x64 | Debug |
| `linux-x64-release` | Clang, for Linux on x64 | Release |

Each preset puts its build files in `build/<preset>/`. The libraries and the executables are in `build/<preset>/bin/`.

| Executable | Contents |
| --- | --- |
| `shmo_base_test` | The tests of the base layer |
| `shmo_arena_test` | The tests of the arena |
| `shmo_string_test` | The tests of the string utilities |
| `shmo_command_line_test` | The tests of the command line functions |
| `shmo_json_test` | The tests of the JSON parser and of the JSON writer |
| `shmo_toml_test` | The tests of the TOML parser |
| `shmo_utf8_test` | The tests of the UTF-8 functions |
| `shmo_float_text_test` | The tests of the texts of floating-point numbers |
| `shmo_string_builder_test` | The tests of the string builder |
| `shmo_map_test` | The tests of the maps and of the hash functions |
| `shmo_array_test` | The tests of the sort and of the search |
| `shmo_argument_test` | The program that examines the arguments that it receives |
| `shmo_platform_test` | The tests of the files, streams, memory, directories, and process functions |
| `shmo_child_test` | The tests of the functions that find and start other programs |
| `shmo_c_runtime_test` | A program that uses the C runtime library and shmo |
| `shmo_debugger_test` | The tests of `platform_process_has_debugger` |
| `shmo_symbol_names_test` | A program that has a function of its own for each function of the library |
| `shmo_thread_storage_test` | The tests of the thread-local objects of a program whose own objects need an alignment of 4 bytes only |

On Windows, each file name of an executable has the suffix `.exe`.

The MSVC presets are for Windows only. They need the Visual Studio build environment. Use them from a Visual Studio developer command prompt.

The `linux-x64` presets are for Windows only. Refer to [Linux build on a Windows computer](#linux-build-on-a-windows-computer).

## Procedure

1. Make the build files.

   ```
   cmake --preset clang-debug
   ```

2. Build the libraries and the tests.

   ```
   cmake --build --preset clang-debug
   ```

3. Run the tests.

   ```
   ctest --preset clang-debug --parallel
   ```

   The option `--parallel` runs more than one test at the same time. Without a number, CTest runs as many tests as the computer has processors.

The check script does these three steps for each available preset with one command. Refer to [Check script](check-script.md).

## Tests

| Test | Operation |
| --- | --- |
| `base_layer_passes` | Runs the tests of the base layer |
| `arena_functions_pass` | Runs the tests of the arena |
| `string_functions_pass` | Runs the tests of the string utilities |
| `command_line_functions_pass` | Runs the tests of the command line functions |
| `json_functions_pass` | Runs the tests of the JSON functions |
| `toml_functions_pass` | Runs the tests of the TOML functions |
| `utf8_functions_pass` | Runs the tests of the UTF-8 functions |
| `float_text_functions_pass` | Runs the tests of the texts of floating-point numbers |
| `string_builder_functions_pass` | Runs the tests of the string builder |
| `map_functions_pass` | Runs the tests of the maps and of the hash functions |
| `array_functions_pass` | Runs the tests of the sort and of the search |
| `c_runtime_program_passes` | Runs `shmo_c_runtime_test` |
| `debugger_found` | Runs `shmo_debugger_test` |
| `base_layer_static_passes`, `string_functions_static_pass`, `child_functions_static_pass` | Run the same tests in programs that link the static libraries |
| `thread_storage_passes`, `thread_storage_static_passes`, `thread_storage_odd_static_passes` | Run `shmo_thread_storage_test` and its two static programs. The thread-local objects of these programs need an alignment of 4 bytes only. One static program has a thread-local block whose size is not a multiple of 8 bytes. |
| `c_runtime_static_program_passes` | Runs `shmo_c_runtime_test` with `shmo_static` |
| `symbol_names_pass` | Runs `shmo_symbol_names_test`. The program has a function of its own for each function of the library, and it links static libraries with a prefix. |
| `symbol_names_shared_pass` | Runs the same program with shared libraries that have the prefix |
| `symbol_names_have_prefix` | Lists the symbols of these static libraries, and examines the start of each one. A build with no program for this list does not have the test. |
| `c_runtime_names_program_passes` | Runs `shmo_c_runtime_test` with `shmo_static` and a prefix |
| `image_library_passes` | Runs `shmo_image_test` without the C runtime library. It links `shmo_image_library`, a shared library that has its own copy of shmo. |
| `image_library_c_runtime_passes`, `image_library_load_passes` | Run the same checks in two programs with the C runtime library. One links the library, and one loads it while it runs. A second thread has its own error code. |
| `static_libraries_name_no_library` | Reads each static library, and makes sure that no object names a default library. Only a build for Windows has it. |
| `mixed_compilers_pass`, `mixed_compilers_static_pass`, `mixed_compilers_names_pass` | Compile `base_test.c` with MSVC, link it with the libraries that Clang made, and run it. Only a build with Clang for 32-bit x86 on Windows has them. Make its build files in the prompt of Visual Studio, because the tests need `cl` and the variable `LIB`. |
| `child_functions_pass`, `child_streams_inherited` | Run `shmo_child_test`. Refer to [Platform layer](platform-layer.md#tests-of-other-programs). |
| `arguments_<name>_pass` | Starts `shmo_argument_test` with arguments, and tells it which arguments to expect |
| `arguments_<name>_fail` | Makes sure that `shmo_argument_test` finds an argument that is not correct |
| `arguments_at_limit_pass` | Starts `shmo_argument_test` with the largest number of arguments |
| `arguments_over_limit_stop` | Starts `shmo_argument_test` with too many arguments. The program gets a list with no data and the error code `ERROR_CODE_ARGUMENTS_TOO_MANY`. The exit status must be 2, and the program must write no message. |
| `platform_functions_pass` | Runs the tests of the files, streams, memory, directories, and process functions in a new working directory |
| `platform_streams_match` | Compares the bytes of the standard output and error streams of `shmo_platform_test` |
| `platform_input_matches` | Gives a file to the standard input stream of `shmo_platform_test`, and compares the bytes that it reads |
| `platform_pipe_matches` | Gives a text of 200 KB to `shmo_platform_test` through a pipe, and compares the bytes that it writes |
| `platform_pipe_full_stops` | Gives the same text to a read into an arena that is too small |
| `platform_names_match` | Reads and writes files with names that are not ASCII, in `shmo_platform_test` and in CMake |
| `platform_environment_matches` | Gives an environment variable that is not ASCII to `shmo_platform_test` |
| `platform_wait_ends` | Makes sure that a wait with a limited time is not too short |

A test passes if the exit status of its program is zero. The tests of the arguments at and over the limit and the `fail` tests are exceptions.

Each test preset gives a time limit of 60 seconds to each test that does not have the test property `TIMEOUT`. A test that does not stop in its time limit fails. Thus a program that does not stop cannot stop the tests.

The tests can run at the same time. Each test that writes files writes them in a directory that only that test uses. A new test must obey this rule.

`shmo_c_runtime_test` includes `<string.h>` of the C standard library and the headers of shmo in one source file. It reads an environment variable through shmo, and it writes to the standard output stream. A build for a different system has no C runtime library of that system. Thus a Linux build on a Windows computer does not have this test.

Refer to [Platform layer](platform-layer.md) for the tests of the arguments and of the platform functions.

The `platform` tests start their program with the script `tests/platform_run.cmake`. The script makes the working directory of each test in `build/<preset>/tests/platform_work/`.

## Build rules

The build applies these rules to each image of shmo and to each image of `shmo_target_link` without `C_RUNTIME`:

- The language standard is C99, and compiler extensions are off.
- Clang and GCC give an error for source code that the C99 standard does not permit.
- With a preset, a compiler warning stops the build.
- The image does not contain the C standard library or the library of the C compiler. `shmo_runtime` defines the functions that the output of the C compiler needs. Refer to [Base layer](base-layer.md).
- A C source file contains no assembly instructions. The build links the assembly files that the target needs.
- On Linux, the C compiler is also the assembler. With MSVC for x64 and 32-bit x86, the assembler is `ml64` or `ml`.
- With Clang and GCC on Windows, the C compiler is also the assembler.
- The headers are in `include/shmo/`. A source file includes a header with the name of its directory, for example `#include "shmo/string_utilities.h"`. Thus a header of shmo cannot hide a header of the C standard library or of the system.
- The image gets the data that the operating system needs for its thread-local objects. Refer to [Platform layer](platform-layer.md).
- On Windows, an executable reserves 1 MB for its stack. The cache variable `SHMO_STACK_SIZE` gives the size.
- On Windows, a function that has a stack frame of one page or more calls the stack probe function of `shmo_runtime`. Thus the stack can grow one page at a time.
- On Linux, an executable has a fixed address, and a shared library has code that can go to each address. The system dynamic loader starts the executable and loads its libraries.
- The entry point of an executable is the function `platform_process_start`. That function calls the function `main` of the program through `platform_process_run`.
- Each executable defines `main` with the parameter `string_list args`. `shmo/start.h` declares it.
- The image links only the system libraries that the build names.

## Build for 32-bit x86 on Windows

Each preset uses the default target of its compiler. For a 32-bit build, do not use a preset. Use a Visual Studio developer command prompt for x86.

1. Make the build files. For MSVC, use this command.

   ```
   cmake -S . -B build/msvc-x86 -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_C_COMPILER=cl -DCMAKE_COMPILE_WARNING_AS_ERROR=ON
   ```

   For Clang, use this command.

   ```
   cmake -S . -B build/clang-x86 -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_C_COMPILER=clang -DCMAKE_C_COMPILER_TARGET=i686-pc-windows-msvc -DCMAKE_COMPILE_WARNING_AS_ERROR=ON
   ```

2. Build the libraries and the tests.

   ```
   cmake --build build/msvc-x86
   ```

3. Run the tests.

   ```
   ctest --test-dir build/msvc-x86 --output-on-failure --parallel --timeout 60
   ```

   A build without a preset does not get the time limit of the test presets. Thus give it with the option `--timeout`.

## Linux build on a Windows computer

Clang and its linker `lld` can make the Linux images on a Windows computer. The Windows Subsystem for Linux (WSL) can start them. Thus the tests of the Linux platform layer can run on a Windows computer.

The presets `linux-x64-debug` and `linux-x64-release` make images for Linux on an x64 processor. Use them as you use the other presets.

```
cmake --preset linux-x64-debug
cmake --build --preset linux-x64-debug
ctest --preset linux-x64-debug --parallel
```

### Tests in WSL

The tests have these requirements:

- WSL with one Linux distribution that has the dynamic loader of the GNU C library
- Python 3 on the `PATH`

Windows cannot start a Linux executable. Thus each test starts its executable with the script `tests/wsl_run.py`. The script starts the executable in the default distribution of WSL. It gives each argument to the executable with no change, and it gives the exit status of the executable.

A test that needs input gives the script the option `--input` before the executable. The script then reads its standard input stream to the end. The executable gets the same bytes from a pipe. With the option `--input-file` and the path of a file, the executable reads that file directly. Without the option, the script does not read the stream, and the executable gets no input. CTest can give each test a stream that stays open, thus only a test that needs input gives the option.

A computer with little free memory can refuse the start of an executable in WSL. The shell then gives `Invalid argument` or `Cannot fork`. WSL can also lose its connection, and it gives a message with `Error code: Wsl/`. These results do not come from the executable. Thus the script starts it again, five times at most, and it shows the output of the last start only.

WSL can also lose the end of a long output, although the executable ends with no failure. Thus the shell writes a mark after the last byte of each output stream. If a stream has no mark, the script starts the executable again. The script removes the marks from the output.

When CMake makes the build files, it finds Python and sets `CMAKE_CROSSCOMPILING_EMULATOR` to the script. To use a different command, give a value for that variable.

WSL has two versions:

| Version | Function | Executables that it can start |
| --- | --- | --- |
| 1 | Windows does each Linux system call. | x64 |
| 2 | A Linux kernel runs in a virtual machine. | x64 and 32-bit x86 |

Version 2 needs the virtualization function of the processor. The firmware of the computer can have that function set to off.

Without a distribution, the build is possible, but the tests fail.

### Other processors

For a processor that has no preset, give the target to CMake.

1. Make the build files for the Linux target.

   ```
   cmake -S . -B build/linux-arm64 -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=aarch64 -DCMAKE_C_COMPILER=clang -DCMAKE_C_COMPILER_TARGET=aarch64-linux-gnu -DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY -DCMAKE_LINKER_TYPE=LLD -DCMAKE_COMPILE_WARNING_AS_ERROR=ON
   ```

2. Build the libraries and the tests.

   ```
   cmake --build build/linux-arm64
   ```

For a different processor, change `CMAKE_SYSTEM_PROCESSOR` and `CMAKE_C_COMPILER_TARGET`.

This build examines the source code for that processor. WSL cannot start an executable for a processor that is not the processor of the computer. Thus the tests of that build do not run.

## Tool files

These files contain the rules for the tools. The check script copies them into the root of a project that uses shmo as a submodule. Thus the files of shmo are the only source of the rules. Refer to [Check script](check-script.md).

| File | Tool |
| --- | --- |
| `.clang-format` | clang-format |
| `.clang-tidy` | clang-tidy |
| `.clangd` | clangd |

### Naming check

The file `.clang-tidy` contains the naming rules for C source code. Each preset writes `compile_commands.json` into its build directory. To examine a source file, give that directory to clang-tidy.

```
clang-tidy -p build/clang-debug src/string_utilities.c
```

The naming rules are in [Base layer](base-layer.md#names). The option `GlobalVariableIgnoredRegexp` in `.clang-tidy` permits the global names that the Microsoft linker needs.

The check examines each header that is not a system header. The headers of the system and of the C compiler are system headers.

### Source format

The file `.clang-format` contains the format rules for C source code. The rules start from the Google style of clang-format, with these differences:

| Option | Value | Cause |
| --- | --- | --- |
| `IndentWidth` | `4` | One indent level is 4 spaces. |
| `ColumnLimit` | `120` | A line has a maximum of 120 characters. |
| `LineEnding` | `LF` | A line ends with one line feed character. |
| `BreakStringLiterals` | `false` | A pragma operator accepts one string literal only. |

To apply the rules to one file, use clang-format.

```
clang-format -i src/string_utilities.c
```

The check script applies the rules to the C source files that a branch changes. Refer to [Check script](check-script.md).

### clangd

The file `.clangd` contains the configuration for the language server clangd. clangd reads the compile commands from `build/clang-debug/`. Thus, make the build files with the preset `clang-debug` before you start clangd.

In a project that uses shmo as a submodule, `.clangd` of the submodule applies to the files of the submodule. It reads the compile commands from `build/clang-debug/` in the directory of the submodule. Thus, to examine the files of the submodule, make the build files of the submodule with the preset `clang-debug` in its directory.

The compile commands contain only the platform layer and the start code of the system that makes the build. For each of these files, `.clangd` gives the target of its system. Thus, clangd can examine `platform_linux.c` on a Windows computer.

clangd also applies the naming rules in `.clang-tidy` and the format rules in `.clang-format`.
