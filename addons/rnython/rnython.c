#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <inttypes.h>
#include <spawn.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>

extern char **environ;

enum { invalid_path = -1, interpreter_not_found = -2, spawn_failed = -3, wait_failed = -4 };

static int64_t run_python(const char *python, const char *script, char *left, char *right) {
    /* Reject Python's special stdin selector. -- protects filenames that
     * begin with a dash; strings are not re-parsed by a shell. */
    if (!*python || !*script || strcmp(script, "-") == 0) return invalid_path;
    char *argv[] = {(char *)python, "--", (char *)script, left, right, NULL};
    pid_t child;
    const int result = posix_spawnp(&child, python, NULL, NULL, argv, environ);
    if (result) return result == ENOENT ? interpreter_not_found : spawn_failed;

    int status;
    pid_t waited;
    do { waited = waitpid(child, &status, 0); } while (waited == -1 && errno == EINTR);
    if (waited != child) return wait_failed;
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    if (WIFSIGNALED(status)) return 256 + WTERMSIG(status);
    return wait_failed;
}

int64_t rn_rnython_run(const char *python, const char *script) {
    return run_python(python, script, NULL, NULL);
}

int64_t rn_rnython_run_i64(const char *python, const char *script, int64_t left, int64_t right) {
    char a[21], b[21]; /* 20 decimal characters for INT64_MIN, plus NUL. */
    snprintf(a, sizeof a, "%" PRId64, left);
    snprintf(b, sizeof b, "%" PRId64, right);
    return run_python(python, script, a, b);
}
