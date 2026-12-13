#include <stdint.h>
#include <string.h>

int64_t ran_ffi_mixed(int64_t a, const char *first, int64_t b,
                      int64_t c, const char *second, int64_t d) {
    return a + b * 2 + c * 3 + d * 4 + (int64_t)strlen(first)
           + (int64_t)strlen(second) * 5;
}

int64_t ran_ffi_answer(void) {
    return 67;
}
