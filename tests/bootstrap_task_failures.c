/* Generated C redirects its runtime calls here for the failure tests. Real
 * workers still run through the runtime and must be joined. */
#include "ran_runtime.h"

#include <stdio.h>
#include <stdlib.h>

int rn_test_spawn(rn_task *task, rn_task_fn function) {
    static int attempts;
    if (++attempts == 2 && getenv("RAN_TEST_FAIL_SPAWN")) {
        fputs("Ran test: worker launch failed\n", stderr);
        return -1;
    }
    return rn_spawn(task, function);
}

int rn_test_await(rn_task *task) {
    static int joined;
    const int started = task->started;
    const int result = rn_await(task);
    if (started && result == 0) {
        fputs("Ran test: worker joined\n", stderr);
        if (++joined == 1 && getenv("RAN_TEST_FAIL_JOIN")) return -1;
    }
    return result;
}
