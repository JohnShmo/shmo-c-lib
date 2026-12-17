#ifndef SHMO_START_H
#define SHMO_START_H

/**
 * @file
 * The start of an executable that does not use the C runtime library.
 *
 * The start library `shmo_start` defines the entry point `platform_process_start`. It calls
 * `platform_process_run` with `main`. Such an executable defines `main` with the type
 * `platform_main_function`. An executable that uses the C runtime library does not link the start
 * library and does not include this file. Its function `main` is the function of the C runtime.
 */

#include "shmo/base.h"
#include "shmo/platform.h"
#include "shmo/string_utilities.h"

/**
 * Starts the process. The executable uses this function as its entry point. It calls
 * `platform_process_run` with `main`. This function does not return.
 */
COMPILER_NO_RETURN void platform_process_start(void);

/**
 * Runs the program. The start code gives it to `platform_process_run`. Each executable that
 * links the start library defines it.
 *
 * @param args The arguments of the command line in UTF-8. The first argument is usually the
 *        name of the program. The list and its strings stay in memory until the process stops.
 *        A list that has `NULL` data shows that the platform layer could not collect the
 *        arguments. The error code then gives the cause. Refer to `platform_main_function`.
 * @return The exit status of the process. Zero shows success.
 */
i32 main(string_list args);

#endif
