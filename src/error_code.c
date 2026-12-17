#include "shmo/error_code.h"

static THREAD_LOCAL error_code error_code_current = ERROR_CODE_NONE;

error_code error_code_get(void) { return error_code_current; }

void error_code_set(error_code code) { error_code_current = code; }
