#include "shmo/error_code.h"

static THREAD_LOCAL ErrorCode errorCodeCurrent = ERROR_CODE_NONE;

ErrorCode error_code_get(void) { return errorCodeCurrent; }

void error_code_set(ErrorCode code) { errorCodeCurrent = code; }
