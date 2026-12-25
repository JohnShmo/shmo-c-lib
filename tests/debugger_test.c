/**
 * @file
 * The test program for `platform_process_has_debugger`.
 *
 * The program uses the C runtime library, because only that library or the system can trace a process. The program
 * starts itself two times: with no debugger, and with itself as the debugger. The exit status of the second process
 * tells what the function gave there. A build for a different system does not have this test.
 */

#include "shmo/platform.h"

#if PLATFORM_OS_WINDOWS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#define _POSIX_C_SOURCE 200809L
#include <sys/ptrace.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include "shmo/error_code.h"

/* The exit statuses of the second process. */
enum { TEST_STATUS_FREE = 42, TEST_STATUS_DEBUGGED = 43, TEST_STATUS_ERROR_CODE = 44 };

/* Gives the exit status of the second process. The function must not change the error code. */
static int test_child_run(void) {
    bool32 debugged;

    error_code_set(ERROR_CODE_RANGE_INVALID);
    debugged = platform_process_has_debugger();
    if (error_code_get() != ERROR_CODE_RANGE_INVALID) {
        return TEST_STATUS_ERROR_CODE;
    }
    return debugged ? TEST_STATUS_DEBUGGED : TEST_STATUS_FREE;
}

#if PLATFORM_OS_WINDOWS
/* Answers the events of a process until it stops. The breakpoint of the start of the process is not a failure. */
static void test_events_answer(void) {
    DEBUG_EVENT event;
    BOOL runs = TRUE;

    while (runs && WaitForDebugEvent(&event, 60000)) {
        DWORD answer = DBG_CONTINUE;

        if (event.dwDebugEventCode == CREATE_PROCESS_DEBUG_EVENT) {
            CloseHandle(event.u.CreateProcessInfo.hFile);
        } else if (event.dwDebugEventCode == LOAD_DLL_DEBUG_EVENT) {
            CloseHandle(event.u.LoadDll.hFile);
        } else if ((event.dwDebugEventCode == EXCEPTION_DEBUG_EVENT) &&
                   (event.u.Exception.ExceptionRecord.ExceptionCode != EXCEPTION_BREAKPOINT)) {
            answer = DBG_EXCEPTION_NOT_HANDLED;
        }
        runs = event.dwDebugEventCode != EXIT_PROCESS_DEBUG_EVENT;
        ContinueDebugEvent(event.dwProcessId, event.dwThreadId, answer);
    }
}

/* Starts the program again, with this process as its debugger or with no debugger. Gives its exit status, or -1. */
static int test_child_start(bool32 debugged) {
    WCHAR path[MAX_PATH];
    WCHAR command[] = L"child --child";
    STARTUPINFOW startup;
    PROCESS_INFORMATION information;
    DWORD status = (DWORD)-1;

    ZeroMemory(&startup, sizeof(startup));
    startup.cb = sizeof(startup);
    if (GetModuleFileNameW(NULL, path, MAX_PATH) == 0) {
        return -1;
    }
    if (!CreateProcessW(path, command, NULL, NULL, FALSE, CREATE_NO_WINDOW | (debugged ? DEBUG_ONLY_THIS_PROCESS : 0u),
                        NULL, NULL, &startup, &information)) {
        return -1;
    }
    if (debugged) {
        test_events_answer();
    }
    if ((WaitForSingleObject(information.hProcess, 60000) != WAIT_OBJECT_0) ||
        !GetExitCodeProcess(information.hProcess, &status)) {
        status = (DWORD)-1;
    }
    CloseHandle(information.hThread);
    CloseHandle(information.hProcess);
    return (int)status;
}
#else
/* Starts a copy of the process that this process traces, or a copy with no debugger. Gives its exit status, or -1. */
static int test_child_start(bool32 debugged) {
    int status = 0;
    pid_t child = fork();

    if (child < 0) {
        return -1;
    }
    if (child == 0) {
        if (debugged && (ptrace(PTRACE_TRACEME, 0, NULL, NULL) != 0)) {
            _exit(1);
        }
        _exit(test_child_run());
    }
    if ((waitpid(child, &status, 0) != child) || !WIFEXITED(status)) {
        return -1;
    }
    return WEXITSTATUS(status);
}
#endif

int main(int argc, char** argv) {
    (void)argv;
    if (argc > 1) {
        return test_child_run();
    }
    if (test_child_start(FALSE) != TEST_STATUS_FREE) {
        return 1;
    }
    if (test_child_start(TRUE) != TEST_STATUS_DEBUGGED) {
        return 2;
    }
    /* The second process does not change the state of the first one. */
    return (test_child_start(FALSE) == TEST_STATUS_FREE) ? 0 : 3;
}
