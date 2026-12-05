#pragma once
// run-tests.ps1 runs the --alltests suites as parallel processes. Many suites use the same fixed UDP ports, so
// when MW4_TEST_NETLOCK is set, the first Winsock start-up in a process takes a machine-wide mutex and keeps it
// until the process exits: network suites run one at a time, everything else stays parallel.
// Without the variable (normal play, a plain --alltests run) this does nothing.
#include <windows.h>
#include <cstdlib>

inline void testNetLock() {
    static bool done = false;
    if (done) return;
    done = true;
    const char* on = std::getenv("MW4_TEST_NETLOCK");
    if (!on || !*on || *on == '0') return;
    HANDLE m = CreateMutexA(nullptr, FALSE, "Local\\BREACH_test_network");
    if (m) WaitForSingleObject(m, INFINITE);   // WAIT_ABANDONED (a crashed suite) also grants ownership
    // the handle is intentionally kept open: Windows releases the mutex when the process exits
}
