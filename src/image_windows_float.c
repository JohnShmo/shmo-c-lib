/**
 * @file
 * An object that each Windows image needs, if its code uses floating-point numbers.
 *
 * The Microsoft linker looks for the object `_fltused` in each image that has floating-point
 * code. The C runtime library usually supplies it. The object has no other use. The two shared
 * libraries have this file, and the start library gives it to each other image that does not use
 * the C runtime library.
 */

#include "shmo/base.h"

#if PLATFORM_OS_WINDOWS
/** The mark of an image that uses floating-point numbers. */
int _fltused = 1;
#endif
