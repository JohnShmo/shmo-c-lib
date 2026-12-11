/**
 * @file
 * The entry point of an executable on Windows. It is part of the start library.
 *
 * Windows starts the executable at `platform_process_start` after it loads the libraries of
 * the executable. Windows gives the arguments as one text, thus the entry point gives no
 * stack address to `platform_process_run`.
 */

#include "shmo/start.h"

void platform_process_start(void) { platform_process_run(main, NULL); }

#if COMPILER_HAS_MAIN_START
/**
 * The compiler calls this function at the start of `main`. The C runtime library uses the
 * call to prepare the objects of other languages. The executable has no such objects.
 */
void COMPILER_MAIN_START(void);

void COMPILER_MAIN_START(void) {}
#endif
