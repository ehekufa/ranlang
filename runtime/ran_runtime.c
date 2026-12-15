#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#ifdef __APPLE__
// Darwin hides O_NOFOLLOW under strict POSIX mode.
#define _DARWIN_C_SOURCE
#endif
#endif

#include "ran_runtime.h"

#include <errno.h>
#include <stdatomic.h>
#include <time.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct rn_i64_array {
    int64_t *values;
    size_t length;
    size_t references;
    int manual;
    int freed;
};

#ifdef _WIN32
#include <windows.h>
#include <wchar.h>
#else
#include <dirent.h>
#include <dlfcn.h>
#include <pthread.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

typedef struct rn_ffi_library { struct rn_ffi_library *next; char *path; void *handle; } rn_ffi_library;
static rn_ffi_library *rn_ffi_libraries;
#ifdef _WIN32
static SRWLOCK rn_ffi_lock = SRWLOCK_INIT;
#define RN_FFI_LOCK() AcquireSRWLockExclusive(&rn_ffi_lock)
#define RN_FFI_UNLOCK() ReleaseSRWLockExclusive(&rn_ffi_lock)
#else
static pthread_mutex_t rn_ffi_lock = PTHREAD_MUTEX_INITIALIZER;
#define RN_FFI_LOCK() pthread_mutex_lock(&rn_ffi_lock)
#define RN_FFI_UNLOCK() pthread_mutex_unlock(&rn_ffi_lock)
#endif

void rn_ffi_abort(void) {
    fputs("Ran FFI: unable to resolve symbol\n", stderr);
    abort();
}

_Noreturn void rn_ffi_missing(const char *library, const char *symbol) {
    fprintf(stderr, "Ran FFI: unable to resolve `%s` from `%s`\n", symbol, library);
    exit(1);
}

void rn_missing_return(const char *function_name) {
    fprintf(stderr, "Ran function `%s` ended without returning a value\n", function_name ? function_name : "?");
    exit(1);
}

void *rn_ffi_resolve(const char *library, const char *symbol) {
    if (library == NULL || symbol == NULL) return NULL;
    RN_FFI_LOCK();
    void *handle = NULL;
    for (rn_ffi_library *item = rn_ffi_libraries; item != NULL; item = item->next) {
        if (strcmp(item->path, library) == 0) {
            handle = item->handle;
            break;
        }
    }
    if (handle == NULL) {
#ifdef _WIN32
        handle = (void *)LoadLibraryA(library);
#else
        handle = dlopen(library, RTLD_NOW | RTLD_LOCAL);
#endif
        if (handle != NULL) {
            rn_ffi_library *item = (rn_ffi_library *)malloc(sizeof(*item));
            const size_t length = strlen(library) + 1;
            char *path_copy = (char *)malloc(length);
            if (item == NULL || path_copy == NULL) {
                free(item);
                free(path_copy);
#ifdef _WIN32
                FreeLibrary((HMODULE)handle);
#else
                dlclose(handle);
#endif
                handle = NULL;
            } else {
                memcpy(path_copy, library, length);
                item->path = path_copy;
                item->handle = handle;
                item->next = rn_ffi_libraries;
                rn_ffi_libraries = item;
            }
        }
    }
    void *address = NULL;
    if (handle != NULL) {
#ifdef _WIN32
        address = (void *)GetProcAddress((HMODULE)handle, symbol);
#else
        address = dlsym(handle, symbol);
#endif
    }
    RN_FFI_UNLOCK();
    return address;
}

_Noreturn void rn_i64_overflow(void) {
    fputs("Singularity runtime: i64 overflow\n", stderr);
    exit(1);
}

_Noreturn void rn_i64_div_zero(void) {
    fputs("Singularity runtime: i64 division by zero\n", stderr);
    exit(1);
}

int64_t rn_i64_neg(int64_t value) {
    if (value == INT64_MIN) rn_i64_overflow();
    return -value;
}

int64_t rn_i64_add(int64_t left, int64_t right) {
    if ((right > 0 && left > INT64_MAX - right) || (right < 0 && left < INT64_MIN - right)) rn_i64_overflow();
    return left + right;
}

int64_t rn_i64_sub(int64_t left, int64_t right) {
    if ((right < 0 && left > INT64_MAX + right) || (right > 0 && left < INT64_MIN + right)) rn_i64_overflow();
    return left - right;
}

int64_t rn_i64_mul(int64_t left, int64_t right) {
    if ((left > 0 && ((right > 0 && left > INT64_MAX / right) || (right < 0 && right < INT64_MIN / left))) ||
        (left < 0 && ((right > 0 && left < INT64_MIN / right) || (right < 0 && left < INT64_MAX / right)))) rn_i64_overflow();
    return left * right;
}

int64_t rn_i64_div(int64_t left, int64_t right) {
    if (right == 0) rn_i64_div_zero();
    if (left == INT64_MIN && right == -1) rn_i64_overflow();
    return left / right;
}

void rn_print_i64(int64_t value) {
    printf("%" PRId64 "\n", value);
}

void rn_print_f64(double value) {
    char text[64];
    uint64_t original_bits;
    memcpy(&original_bits, &value, sizeof(original_bits));
    for (int precision = 1; precision <= 17; ++precision) {
        if (snprintf(text, sizeof(text), "%.*g", precision, value) < 0) break;
        char *end = NULL;
        double parsed = strtod(text, &end);
        uint64_t parsed_bits;
        memcpy(&parsed_bits, &parsed, sizeof(parsed_bits));
        if (end != text && *end == '\0' && parsed_bits == original_bits) {
            puts(text);
            return;
        }
    }
    printf("%.17g\n", value);
}

void rn_print_bool(int value) {
    puts(value ? "true" : "false");
}

static int64_t rn_clock_raw_ms(void) {
#ifdef _WIN32
    LARGE_INTEGER counter, frequency;
    if (!QueryPerformanceFrequency(&frequency) || !QueryPerformanceCounter(&counter) || frequency.QuadPart <= 0) return 0;
    return (int64_t)((counter.QuadPart / frequency.QuadPart) * 1000 +
                     ((counter.QuadPart % frequency.QuadPart) * 1000) / frequency.QuadPart);
#else
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) return 0;
    return (int64_t)now.tv_sec * 1000 + (int64_t)now.tv_nsec / 1000000;
#endif
}

int64_t rn_now_ms(void) {
    static atomic_int_fast64_t start_ms = ATOMIC_VAR_INIT(-1);
    const int64_t now = rn_clock_raw_ms();
    int_fast64_t expected = -1;
    atomic_compare_exchange_strong(&start_ms, &expected, now);
    const int64_t start = atomic_load(&start_ms);
    return now >= start ? now - start : 0;
}

int64_t rn_elapsed_ms(int64_t start_ms) {
    const int64_t now = rn_now_ms();
    if (start_ms >= now) return 0;
    if (start_ms < 0 && now > INT64_MAX + start_ms) return INT64_MAX;
    return now - start_ms;
}

double rn_delta_seconds(int64_t start_ms) {
    return (double)rn_elapsed_ms(start_ms) / 1000.0;
}

double rn_random_f64(void) {
    static atomic_uint_fast64_t state = ATOMIC_VAR_INIT(0);
    uint_fast64_t current = atomic_load(&state);
    for (;;) {
        if (current == 0) {
            uint_fast64_t seed = (uint_fast64_t)rn_clock_raw_ms() ^ (uint_fast64_t)(uintptr_t)&state;
            if (seed == 0) seed = UINT64_C(0x9e3779b97f4a7c15);
            if (atomic_compare_exchange_weak(&state, &current, seed)) current = seed;
            continue;
        }
        uint_fast64_t next = current;
        next ^= next << 13;
        next ^= next >> 7;
        next ^= next << 17;
        if (atomic_compare_exchange_weak(&state, &current, next))
            return (double)(next >> 11) / 9007199254740992.0;
    }
}

static atomic_size_t rn_live_manual_arrays = ATOMIC_VAR_INIT(0);
static atomic_size_t rn_live_owned_buffers = ATOMIC_VAR_INIT(0);
static atomic_int rn_leak_hook_installed = ATOMIC_VAR_INIT(0);

static void rn_check_leaks_on_exit(void) {
    const char *flag = getenv("RAN_CHECK_LEAKS");
    if (!flag || strcmp(flag, "1") != 0) return;
    const size_t leaked = atomic_load(&rn_live_manual_arrays);
    if (leaked > 0) {
        fprintf(stderr, "Ran leak detector: %zu unfreed alloc_array allocation(s) — add free(...) or defer free(...)\n", leaked);
    }
    const size_t buffers = atomic_load(&rn_live_owned_buffers);
    if (buffers > 0) fprintf(stderr, "Ran leak detector: %zu live owned buffer(s)\n", buffers);
    if (leaked > 0 || buffers > 0) _Exit(1);
}

static void rn_array_abort(const char *message) {
    fprintf(stderr, "Ran array: %s\n", message);
    exit(1);
}

static rn_i64_array *rn_array_create(size_t length, const int64_t *values, int manual) {
    rn_i64_array *array = (rn_i64_array *)calloc(1, sizeof(*array));
    if (!array) rn_array_abort("не удалось выделить заголовок массива");
    if (length > 0) {
        array->values = (int64_t *)calloc(length, sizeof(*array->values));
        if (!array->values) { free(array); rn_array_abort("не удалось выделить память массива"); }
        if (values) memcpy(array->values, values, length * sizeof(*values));
    }
    array->length = length;
    array->references = 1;
    array->manual = manual;
    return array;
}

rn_i64_array *rn_array_literal(size_t length, const int64_t *values) {
    if (length > 4096) rn_array_abort("литерал массива превышает 4096 элементов");
    return rn_array_create(length, values, 0);
}

rn_i64_array *rn_array_alloc(int64_t length) {
    if (length < 0 || length > 1000000) rn_array_abort("длина должна быть в диапазоне 0..1000000");
    if (atomic_exchange(&rn_leak_hook_installed, 1) == 0) {
        atexit(rn_check_leaks_on_exit);
    }
    rn_i64_array *array = rn_array_create((size_t)length, NULL, 1);
    atomic_fetch_add(&rn_live_manual_arrays, 1);
    return array;
}

static rn_i64_array *rn_array_checked(rn_i64_array *array) {
    if (!array) rn_array_abort("нулевой указатель на массив");
    if (array->freed) rn_array_abort("обращение к освобождённому массиву");
    return array;
}

int64_t rn_array_len(rn_i64_array *array) {
    return (int64_t)rn_array_checked(array)->length;
}

int64_t rn_array_get(rn_i64_array *array, int64_t index) {
    array = rn_array_checked(array);
    if (index < 0 || (uint64_t)index >= array->length) rn_array_abort("индекс вне границ массива");
    return array->values[index];
}

#ifdef RN_AMBER_STAGE
rn_frozen_i64 rn_array_frozen_view(rn_i64_array *array) {
    array = rn_array_checked(array);
    return (rn_frozen_i64){ array->values, (int64_t)array->length };
}
#endif

int64_t rn_frozen_len(rn_frozen_i64 array) { return array.length; }

int64_t rn_frozen_get(rn_frozen_i64 array, int64_t index) {
    if (index < 0 || index >= array.length) rn_array_abort("индекс вне границ frozen массива");
    return array.values[index];
}

void rn_array_set(rn_i64_array *array, int64_t index, int64_t value) {
    array = rn_array_checked(array);
    if (index < 0 || (uint64_t)index >= array->length) rn_array_abort("индекс вне границ массива");
    array->values[index] = value;
}

void rn_array_release(rn_i64_array *array) {
    if (!array) return;
    if (array->references == 0) rn_array_abort("повторное освобождение массива");
    if (--array->references == 0) {
        free(array->values);
        free(array);
    }
}

void rn_array_retain(rn_i64_array *array) {
    if (!array) return;
    if (array->references == SIZE_MAX) rn_array_abort("переполнение счётчика ссылок массива");
    ++array->references;
}

void rn_array_assign(rn_i64_array **destination, rn_i64_array *source) {
    if (!destination) rn_array_abort("нулевой адрес переменной массива");
    rn_array_retain(rn_array_checked(source));
    rn_array_release(*destination);
    *destination = source;
}

void rn_array_take_assign(rn_i64_array **destination, rn_i64_array *source) {
    if (!destination) rn_array_abort("нулевой адрес переменной массива");
    source = rn_array_checked(source);
    rn_array_release(*destination);
    *destination = source;
}

void rn_array_free(rn_i64_array *array) {
    array = rn_array_checked(array);
    if (!array->manual) rn_array_abort("free принимает только alloc_array");
    atomic_fetch_sub(&rn_live_manual_arrays, 1);
    free(array->values);
    array->values = NULL;
    array->length = 0;
    array->freed = 1;
}

void rn_array_free_owned(rn_i64_array *array) {
    rn_array_free(array);
    rn_array_release(array);
}

static _Noreturn void rn_history_abort(const char *message) {
    fprintf(stderr, "Ran step history: %s\n", message);
    abort();
}

void rn_history_begin(rn_history *history) {
    if (!history) rn_history_abort("null history");
    if (history->active) rn_history_abort("nested transaction");
    history->watch_count = 0;
    history->active = 1;
}

int rn_history_watch(rn_history *history, void *address, size_t size) {
    if (!history || !history->active || !address || size == 0 || size > 8 || history->watch_count >= 64)
        rn_history_abort("invalid watched scalar");
    const size_t index = history->watch_count++;
    if (history->initialized) {
        if (index >= history->count || history->addresses[index] != address || history->sizes[index] != size)
            rn_history_abort("step declarations watch different state");
    } else {
        history->addresses[index] = address;
        history->sizes[index] = size;
    }
    memcpy(history->before[index], address, size);
    return 1;
}

void rn_history_commit(rn_history *history) {
    if (!history || !history->active) rn_history_abort("commit without begin");
    if (history->initialized && history->watch_count != history->count)
        rn_history_abort("step declarations watch different state");
    if (!history->initialized) {
        history->count = history->watch_count;
        for (size_t i = 0; i < history->count; ++i)
            memcpy(history->states[0][i], history->before[i], history->sizes[i]);
        history->initialized = 1;
    }

    /* A new commit after undo discards the redo branch. */
    history->transactions = history->cursor;
    if (history->transactions == 16) {
        for (size_t state = 0; state < 16; ++state)
            for (size_t i = 0; i < history->count; ++i)
                memcpy(history->states[state][i], history->states[state + 1][i], history->sizes[i]);
        history->transactions = 15;
        history->cursor = 15;
    }
    const size_t next = history->transactions + 1;
    for (size_t i = 0; i < history->count; ++i)
        memcpy(history->states[next][i], history->addresses[i], history->sizes[i]);
    history->transactions = next;
    history->cursor = next;
    history->active = 0;
}

int rn_history_undo(rn_history *history) {
    if (!history || history->active || history->cursor == 0) return 0;
    --history->cursor;
    for (size_t i = 0; i < history->count; ++i)
        memcpy(history->addresses[i], history->states[history->cursor][i], history->sizes[i]);
    return 1;
}

int rn_history_redo(rn_history *history) {
    if (!history || history->active || history->cursor >= history->transactions) return 0;
    ++history->cursor;
    for (size_t i = 0; i < history->count; ++i)
        memcpy(history->addresses[i], history->states[history->cursor][i], history->sizes[i]);
    return 1;
}

struct rn_owned_buffer {
    size_t length;
    int tracked;
    int64_t values[];
};

static _Noreturn void rn_buffer_abort(const char *message) {
    fprintf(stderr, "Ran buffer: %s\n", message);
    exit(1);
}

rn_owned_buffer *rn_buffer_create(int64_t length) {
    if (length < 0 || length > 1000000 ||
        (uint64_t)length > (SIZE_MAX - sizeof(rn_owned_buffer)) / sizeof(int64_t)) {
        rn_buffer_abort("length must be within 0..1000000");
    }
    rn_owned_buffer *buffer = calloc(1, sizeof(*buffer) + (size_t)length * sizeof(int64_t));
    if (!buffer) rn_buffer_abort("allocation failed");
    buffer->length = (size_t)length;
    const char *flag = getenv("RAN_CHECK_LEAKS");
    buffer->tracked = flag && strcmp(flag, "1") == 0;
    if (buffer->tracked) {
        if (atomic_exchange(&rn_leak_hook_installed, 1) == 0) atexit(rn_check_leaks_on_exit);
        atomic_fetch_add(&rn_live_owned_buffers, 1);
    }
    return buffer;
}

void rn_buffer_dispose(rn_owned_buffer *buffer) {
    if (buffer->tracked) atomic_fetch_sub(&rn_live_owned_buffers, 1);
    free(buffer);
}

int64_t rn_buffer_len(const rn_owned_buffer *buffer) { return (int64_t)buffer->length; }

static size_t rn_buffer_index(const rn_owned_buffer *buffer, int64_t index) {
    if (index < 0 || (uint64_t)index >= buffer->length) rn_buffer_abort("index out of bounds");
    return (size_t)index;
}

int64_t rn_buffer_get(const rn_owned_buffer *buffer, int64_t index) {
    return buffer->values[rn_buffer_index(buffer, index)];
}

void rn_buffer_set(rn_owned_buffer *buffer, int64_t index, int64_t value) {
    buffer->values[rn_buffer_index(buffer, index)] = value;
}

void rn_buffer_fill(rn_owned_buffer *buffer, int64_t value) {
    for (size_t i = 0; i < buffer->length; ++i) buffer->values[i] = value;
}

static _Noreturn void rn_byte_error(const char *operation, const char *reason) {
    fprintf(stderr, "%s: %s\n", operation, reason);
    exit(1);
}

static _Noreturn void rn_byte_io_error(const char *operation, const char *path, int cause) {
    fprintf(stderr, "%s `%s`: %s\n", operation, path, strerror(cause ? cause : EIO));
    exit(1);
}

#ifdef _WIN32
static wchar_t *rn_wide_path(const char *path) {
    int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, NULL, 0);
    if (length <= 0) { errno = EINVAL; return NULL; }
    if ((size_t)length > SIZE_MAX / sizeof(wchar_t)) { errno = ENOMEM; return NULL; }
    wchar_t *wide = (wchar_t *)malloc((size_t)length * sizeof(*wide));
    if (!wide) { errno = ENOMEM; return NULL; }
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, length)) {
        free(wide);
        errno = EINVAL;
        return NULL;
    }
    return wide;
}
#endif

static FILE *rn_open_bytes(const char *path, int writing) {
#ifdef _WIN32
    wchar_t *wide = rn_wide_path(path);
    if (!wide) return NULL;
    FILE *file = _wfopen(wide, writing ? L"wb" : L"rb");
    const int cause = errno;
    free(wide);
    errno = cause;
    return file;
#else
    return fopen(path, writing ? "wb" : "rb");
#endif
}

static const struct { uint32_t first, last; uint8_t kind; } rn_unicode_ranges[] = {
#include "unicode_class.inc"
};

int64_t rn_unicode_class(int64_t scalar) {
    if (scalar < 0 || scalar > 0x10FFFF) return 0;
    size_t first = 0;
    size_t end = sizeof rn_unicode_ranges / sizeof rn_unicode_ranges[0];
    while (first < end) {
        const size_t mid = first + (end - first) / 2;
        if (scalar < rn_unicode_ranges[mid].first) end = mid;
        else if (scalar > rn_unicode_ranges[mid].last) first = mid + 1;
        else return rn_unicode_ranges[mid].kind;
    }
    return 0;
}

int64_t rn_text_byte_len(const char *text) {
    return (int64_t)strlen(text);
}

int64_t rn_text_copy_bytes(rn_i64_array *buffer, int64_t offset, const char *text, int release_buffer) {
    buffer = rn_array_checked(buffer);
    const size_t size = strlen(text);
    if (offset < 0 || (uint64_t)offset > buffer->length || size > buffer->length - (size_t)offset)
        rn_byte_error("text_copy_bytes", "недостаточно места в буфере");
    for (size_t i = 0; i < size; ++i) buffer->values[(size_t)offset + i] = (unsigned char)text[i];
    if (release_buffer) rn_array_release(buffer);
    return offset + (int64_t)size;
}

enum rn_read_status {
    RN_READ_NOT_FOUND = -1,
    RN_READ_TOO_LARGE = -2,
    RN_READ_INVALID_PATH = -3,
    RN_READ_IO_ERROR = -4,
    RN_READ_NO_MEMORY = -5,
};

/* Stage bytes before committing so every failure leaves the caller's buffer
 * unchanged, including file growth beyond the capacity and close errors. */
static int64_t rn_read_byte_prefix(const char *path, rn_i64_array *buffer, int *cause) {
    if (!path[0]) return RN_READ_INVALID_PATH;
    buffer = rn_array_checked(buffer);
    const size_t capacity = buffer->length;
    unsigned char *bytes = (unsigned char *)malloc(capacity + 1);
    if (!bytes) return RN_READ_NO_MEMORY;
    FILE *file = rn_open_bytes(path, 0);
    if (!file) {
        *cause = errno ? errno : EIO;
        free(bytes);
        if (*cause == ENOENT || *cause == ENOTDIR) return RN_READ_NOT_FOUND;
        if (*cause == ENOMEM) return RN_READ_NO_MEMORY;
        return RN_READ_IO_ERROR;
    }
    const size_t length = fread(bytes, 1, capacity + 1, file);
    const int read_error = ferror(file) ? (errno ? errno : EIO) : 0;
    const int close_failed = fclose(file);
    if (read_error || close_failed) {
        *cause = read_error ? read_error : (errno ? errno : EIO);
        free(bytes);
        return RN_READ_IO_ERROR;
    }
    if (length > capacity) { free(bytes); return RN_READ_TOO_LARGE; }
    for (size_t i = 0; i < length; ++i) buffer->values[i] = bytes[i];
    free(bytes);
    return (int64_t)length;
}

int64_t rn_try_read_bytes_into(const char *path, rn_i64_array *buffer) {
    int cause = 0;
    return rn_read_byte_prefix(path, buffer, &cause);
}

int64_t rn_read_bytes_into(const char *path, rn_i64_array *buffer, int release_buffer) {
    const char *operation = "read_bytes_into";
    int cause = 0;
    const int64_t result = rn_read_byte_prefix(path, buffer, &cause);
    if (result == RN_READ_INVALID_PATH) rn_byte_error(operation, "путь пуст");
    if (result == RN_READ_NO_MEMORY && !cause) rn_byte_error(operation, "не удалось выделить память");
    if (result == RN_READ_TOO_LARGE) rn_byte_error(operation, "недостаточно места в буфере");
    if (result < 0) rn_byte_io_error(operation, path, cause);
    if (release_buffer) rn_array_release(buffer);
    return result;
}

/* Stream tokens never repeat, even when a table slot is reused. These
 * operations are not available in Ran workers or Amber. */
#define RN_LINE_FILE_CAP 32
static struct { FILE *file; int64_t token; } rn_line_files[RN_LINE_FILE_CAP];
static int64_t rn_last_fs_token;

static size_t rn_line_slot(int64_t token) {
    if (token > 0) {
        for (size_t i = 0; i < RN_LINE_FILE_CAP; ++i) {
            if (rn_line_files[i].token == token) return i;
        }
    }
    return RN_LINE_FILE_CAP;
}

int64_t rn_open_line_input(const char *path) {
    if (!path[0]) return -3;
    size_t i = 0;
    while (i < RN_LINE_FILE_CAP && rn_line_files[i].file) ++i;
    if (i == RN_LINE_FILE_CAP || rn_last_fs_token == INT64_MAX) return -2;
    FILE *file = rn_open_bytes(path, 0);
    if (!file) {
        if (errno == ENOENT || errno == ENOTDIR) return -1;
        if (errno == ENOMEM) return -5;
        return -4;
    }
    rn_line_files[i].file = file;
    rn_line_files[i].token = ++rn_last_fs_token;
    return rn_line_files[i].token;
}

int64_t rn_open_line_input_bytes(rn_i64_array *buffer, int64_t length) {
    buffer = rn_array_checked(buffer);
    if (length <= 0 || (uint64_t)length > buffer->length) return -3;
    for (size_t i = 0; i < (size_t)length; ++i) {
        if (buffer->values[i] < 1 || buffer->values[i] > 255) return -3;
    }
    /* Temporary NUL-terminated OS path; the stream does not retain it. */
    unsigned char *path = malloc((size_t)length + 1);
    if (!path) return -5;
    for (size_t i = 0; i < (size_t)length; ++i) path[i] = (unsigned char)buffer->values[i];
    path[length] = 0;
    const int64_t result = rn_open_line_input((const char *)path);
    free(path);
    return result;
}

int64_t rn_read_line_input(int64_t token, rn_i64_array *buffer) {
    const size_t i = rn_line_slot(token);
    if (i == RN_LINE_FILE_CAP) return -3;
    FILE *file = rn_line_files[i].file;
    if (ferror(file)) return -4;
    buffer = rn_array_checked(buffer);
    size_t used = 0;
    int oversized = 0;
    for (;;) {
        const int byte = fgetc(file);
        if (byte == EOF) {
            if (ferror(file)) return -4;
            if (used == 0 && !oversized) return -1;
            break;
        }
        if (byte == '\n') break;
        if (used < buffer->length) buffer->values[used++] = byte;
        else oversized = 1;
    }
    return oversized ? -2 : (int64_t)used;
}

int rn_close_line_input(int64_t token) {
    const size_t i = rn_line_slot(token);
    if (i == RN_LINE_FILE_CAP) return 0;
    FILE *file = rn_line_files[i].file;
    rn_line_files[i].file = NULL;
    rn_line_files[i].token = 0;
    return fclose(file) == 0;
}

#define RN_DIRECTORY_CAP 32
struct rn_directory {
    int64_t token;
#ifdef _WIN32
    HANDLE search;
    WIN32_FIND_DATAW entry;
    int pending;
#else
    DIR *search;
#endif
    int done;
};
static struct rn_directory rn_directories[RN_DIRECTORY_CAP];

static struct rn_directory *rn_directory_slot(int64_t token) {
    if (token > 0) {
        for (size_t i = 0; i < RN_DIRECTORY_CAP; ++i) {
            if (rn_directories[i].token == token) return &rn_directories[i];
        }
    }
    return NULL;
}

#ifdef _WIN32
static int64_t rn_directory_open_error(DWORD error) {
    if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) return -1;
    if (error == ERROR_DIRECTORY) return -6;
    if (error == ERROR_NOT_ENOUGH_MEMORY || error == ERROR_OUTOFMEMORY) return -5;
    return -4;
}
#endif

int64_t rn_open_directory_input(const char *path) {
    if (!path[0]) return -3;
    size_t slot = 0;
    while (slot < RN_DIRECTORY_CAP && rn_directories[slot].token) ++slot;
    if (slot == RN_DIRECTORY_CAP || rn_last_fs_token == INT64_MAX) return -2;
    struct rn_directory *dir = &rn_directories[slot];
#ifdef _WIN32
    wchar_t *wide = rn_wide_path(path);
    if (!wide) return errno == ENOMEM ? -5 : -3;
    const DWORD attributes = GetFileAttributesW(wide);
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        const DWORD error = GetLastError();
        free(wide);
        return rn_directory_open_error(error);
    }
    if (!(attributes & FILE_ATTRIBUTE_DIRECTORY)) { free(wide); return -6; }
    size_t length = wcslen(wide);
    if (length > SIZE_MAX / sizeof(*wide) - 3) { free(wide); return -5; }
    wchar_t *pattern = (wchar_t *)realloc(wide, (length + 3) * sizeof(*wide));
    if (!pattern) { free(wide); return -5; }
    const wchar_t last = pattern[length - 1];
    if (last != L'/' && last != L'\\' && last != L':') pattern[length++] = L'\\';
    pattern[length++] = L'*';
    pattern[length] = L'\0';
    dir->search = FindFirstFileW(pattern, &dir->entry);
    const DWORD error = dir->search == INVALID_HANDLE_VALUE ? GetLastError() : ERROR_SUCCESS;
    free(pattern);
    if (error != ERROR_SUCCESS && error != ERROR_FILE_NOT_FOUND) return rn_directory_open_error(error);
    dir->pending = error == ERROR_SUCCESS;
    dir->done = !dir->pending;
#else
    dir->search = opendir(path);
    if (!dir->search) {
        if (errno == ENOENT) return -1;
        if (errno == ENOTDIR) return -6;
        if (errno == ENOMEM) return -5;
        return -4;
    }
    dir->done = 0;
#endif
    dir->token = ++rn_last_fs_token;
    return dir->token;
}

int64_t rn_read_directory_input(int64_t token, rn_i64_array *buffer) {
    struct rn_directory *dir = rn_directory_slot(token);
    if (!dir) return -3;
    if (dir->done) return -1;
    buffer = rn_array_checked(buffer);
    for (;;) {
#ifdef _WIN32
        if (dir->pending) dir->pending = 0;
        else if (!FindNextFileW(dir->search, &dir->entry)) {
            if (GetLastError() != ERROR_NO_MORE_FILES) return -4;
            dir->done = 1;
            return -1;
        }
        const wchar_t *wide = dir->entry.cFileName;
        if (wcscmp(wide, L".") == 0 || wcscmp(wide, L"..") == 0) continue;
        char utf8[3 * MAX_PATH];
        const int converted = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS,
            wide, -1, utf8, sizeof utf8, NULL, NULL);
        if (!converted) return -4;
        const size_t length = (size_t)(converted - 1);
        const char *name = utf8;
#else
        errno = 0;
        const struct dirent *entry = readdir(dir->search);
        if (!entry) {
            if (errno) return -4;
            dir->done = 1;
            return -1;
        }
        const char *name = entry->d_name;
        if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) continue;
        const size_t length = strlen(name);
#endif
        if (length > buffer->length) return -2;
        for (size_t i = 0; i < length; ++i) buffer->values[i] = (unsigned char)name[i];
        return (int64_t)length;
    }
}

int rn_close_directory_input(int64_t token) {
    struct rn_directory *dir = rn_directory_slot(token);
    if (!dir) return 0;
    dir->token = 0;
#ifdef _WIN32
    return dir->search == INVALID_HANDLE_VALUE || FindClose(dir->search);
#else
    return closedir(dir->search) == 0;
#endif
}

#define RN_ENTRY_CAP 4096
#define RN_IMPORT_CAP 240

static int rn_argc;
static char **rn_argv;

void rn_set_arguments(int argc, char **argv) {
    rn_argc = argc;
    rn_argv = argv;
}

int64_t rn_argument_into(int64_t index, rn_i64_array *buffer, int release_buffer) {
    buffer = rn_array_checked(buffer);
    int64_t result = -1;
    if (index >= 0 && index < rn_argc - 1) {
#ifdef _WIN32
        // The CRT's narrow argv may depend on the active Windows code page.
        HMODULE shell = LoadLibraryExW(L"shell32.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (shell) {
            typedef LPWSTR *(WINAPI *parse_fn)(LPCWSTR, int *);
            FARPROC symbol = GetProcAddress(shell, "CommandLineToArgvW");
            parse_fn parse = NULL;
            memcpy(&parse, &symbol, sizeof(parse));
            int count = 0;
            LPWSTR *argv = parse ? parse(GetCommandLineW(), &count) : NULL;
            if (argv && index < count - 1) {
                const wchar_t *arg = argv[index + 1];
                const int bytes = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, arg, -1, NULL, 0, NULL, NULL);
                result = -2;
                if (bytes > 0 && (size_t)(bytes - 1) <= buffer->length) {
                    char *utf8 = (char *)malloc((size_t)bytes);
                    if (utf8) {
                        if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, arg, -1, utf8, bytes, NULL, NULL)) {
                            for (int i = 0; i < bytes - 1; ++i) buffer->values[i] = (unsigned char)utf8[i];
                            result = bytes - 1;
                        }
                        free(utf8);
                    }
                }
            }
            if (argv) LocalFree(argv);
            FreeLibrary(shell);
        }
#else
        const unsigned char *arg = (const unsigned char *)rn_argv[index + 1];
        const size_t count = strlen((const char *)arg);
        result = -2;
        if (count <= buffer->length) {
            for (size_t i = 0; i < count; ++i) buffer->values[i] = arg[i];
            result = (int64_t)count;
        }
#endif
    }
    if (release_buffer) rn_array_release(buffer);
    return result;
}

#ifdef _WIN32
static DWORD rn_source_attributes(const char *path) {
    wchar_t *wide = rn_wide_path(path);
    if (!wide) return INVALID_FILE_ATTRIBUTES;
    const DWORD attrs = GetFileAttributesW(wide);
    free(wide);
    return attrs;
}
#else
static FILE *rn_source_stream(int fd) {
    if (fd < 0) return NULL;
    struct stat info;
    FILE *file = NULL;
    if (fstat(fd, &info) == 0 && S_ISREG(info.st_mode)) file = fdopen(fd, "rb");
    if (!file) close(fd);
    return file;
}
#endif

static FILE *rn_open_entry(const char *path) {
#ifdef _WIN32
    const DWORD attrs = rn_source_attributes(path);
    if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DEVICE | FILE_ATTRIBUTE_DIRECTORY))) return NULL;
    return rn_open_bytes(path, 0);
#else
    return rn_source_stream(open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK));
#endif
}

/* The caller's explicit entry path selects the root. Paths from Ran source
 * are limited to relative regular files and cannot traverse links. */
static FILE *rn_open_source(const char *root, char *path) {
#ifdef _WIN32
    char full[RN_ENTRY_CAP + RN_IMPORT_CAP + 1];
    const size_t base = strlen(root);
    memcpy(full, root, base);
    strcpy(full + base, path);
    for (char *cursor = full + base; ; ++cursor) {
        if (*cursor != '/' && *cursor != '\0') continue;
        const char saved = *cursor;
        *cursor = '\0';
        const DWORD attrs = rn_source_attributes(full);
        *cursor = saved;
        if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DEVICE))) return NULL;
        if (((attrs & FILE_ATTRIBUTE_DIRECTORY) != 0) != (saved == '/')) return NULL;
        if (!saved) return rn_open_bytes(full, 0);
    }
#else
    int parent = AT_FDCWD;
    if (*root) {
        parent = open(root, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        if (parent < 0) return NULL;
    }
    char *component = path;
    for (char *cursor = path; ; ++cursor) {
        if (*cursor != '/' && *cursor != '\0') continue;
        const char saved = *cursor;
        *cursor = '\0';
        const int flags = O_RDONLY | O_NOFOLLOW | O_CLOEXEC | (saved ? O_DIRECTORY : O_NONBLOCK);
        const int opened = openat(parent, component, flags);
        *cursor = saved;
        if (parent != AT_FDCWD) close(parent);
        if (opened < 0) return NULL;
        if (!saved) return rn_source_stream(opened);
        parent = opened;
        component = cursor + 1;
    }
#endif
}

static int rn_import_path(rn_i64_array *path_bytes, int64_t length, char *path) {
    if (length < 1 || length > RN_IMPORT_CAP || (uint64_t)length > path_bytes->length) return 0;
    size_t segment = 0;
    for (int64_t i = 0; i < length; ++i) {
        const int64_t c = path_bytes->values[i];
        const int letter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        if (c == '/') {
            if (segment == 0 || path[i - 1] == '.') return 0;
            segment = 0;
        } else {
            if (!letter && !(c >= '0' && c <= '9') && c != '_' && c != '-' && c != '.') return 0;
            if (segment == 0 && c == '.') return 0;
            ++segment;
        }
        path[i] = (char)c;
    }
    if (segment == 0 || path[length - 1] == '.') return 0;
    path[length] = '\0';
    return 1;
}

static int64_t rn_source_read(FILE *file, rn_i64_array *buffer, size_t offset) {
    if (!file) return -1;
    int64_t result = -1;
    const size_t capacity = buffer->length - offset;
    unsigned char *bytes = (unsigned char *)malloc(capacity + 1);
    if (bytes) {
        const size_t count = fread(bytes, 1, capacity + 1, file);
        const int failed = ferror(file);
        const int close_failed = fclose(file);
        if (!failed && !close_failed) {
            if (count > capacity) result = -2;
            else {
                for (size_t i = 0; i < count; ++i) buffer->values[offset + i] = bytes[i];
                result = (int64_t)count;
            }
        }
        free(bytes);
    } else fclose(file);
    return result;
}

static int64_t rn_read_source(const char *root, rn_i64_array *path_bytes, int64_t length, rn_i64_array *buffer, int64_t offset) {
    char path[RN_IMPORT_CAP + 1];
    if (!rn_import_path(path_bytes, length, path)) return -1;
    if (offset < 0 || (uint64_t)offset > buffer->length) return -2;
    return rn_source_read(rn_open_source(root, path), buffer, (size_t)offset);
}

int64_t rn_read_source_into(rn_i64_array *path_bytes, int64_t length, rn_i64_array *buffer, int64_t offset, int release_mask) {
    const int64_t result = rn_read_source("", rn_array_checked(path_bytes), length, rn_array_checked(buffer), offset);
    if (release_mask & 1) rn_array_release(path_bytes);
    if (release_mask & 2) rn_array_release(buffer);
    return result;
}

static int64_t rn_source_parent(rn_i64_array *entry, int64_t length) {
    if (length < 1 || length > RN_ENTRY_CAP || (uint64_t)length > entry->length) return 0;
    int64_t parent = 0;
    for (int64_t i = 0; i < length; ++i) {
        const int64_t byte = entry->values[i];
        if (byte == '/') parent = i + 1;
#ifdef _WIN32
        if (byte == '\\' || (byte == ':' && i == 1)) parent = i + 1;
#endif
    }
    return parent;
}

int64_t rn_source_parent_length(rn_i64_array *entry, int64_t length, int release_buffer) {
    const int64_t parent = rn_source_parent(rn_array_checked(entry), length);
    if (release_buffer) rn_array_release(entry);
    return parent;
}

int64_t rn_read_project_into(rn_i64_array *entry, int64_t entry_length, rn_i64_array *path, int64_t length, rn_i64_array *buffer, int64_t offset, int release_mask) {
    entry = rn_array_checked(entry);
    path = rn_array_checked(path);
    buffer = rn_array_checked(buffer);
    int64_t result = -1;
    char root[RN_ENTRY_CAP + 1];
    if (entry_length < 1 || entry_length > RN_ENTRY_CAP || (uint64_t)entry_length > entry->length) goto done;
    for (int64_t i = 0; i < entry_length; ++i) {
        const int64_t byte = entry->values[i];
        if (byte < 1 || byte > 255) goto done;
        root[i] = (char)byte;
    }
    if (length == 0) {
        root[entry_length] = '\0';
        if (offset < 0 || (uint64_t)offset > buffer->length) result = -2;
        else result = rn_source_read(rn_open_entry(root), buffer, (size_t)offset);
    } else {
        root[rn_source_parent(entry, entry_length)] = '\0';
        result = rn_read_source(root, path, length, buffer, offset);
    }
done:
    if (release_mask & 1) rn_array_release(entry);
    if (release_mask & 2) rn_array_release(path);
    if (release_mask & 4) rn_array_release(buffer);
    return result;
}

enum rn_write_status {
    RN_WRITE_OK = 0,
    RN_WRITE_INVALID_PATH = -1,
    RN_WRITE_INVALID_LENGTH = -2,
    RN_WRITE_INVALID_BYTE = -3,
    RN_WRITE_NO_MEMORY = -4,
    RN_WRITE_IO_ERROR = -5,
    RN_WRITE_NO_SPACE = -6,
};

static int64_t rn_prepare_file_bytes(rn_i64_array *buffer, int64_t length, unsigned char **out) {
    buffer = rn_array_checked(buffer);
    if (length < 0 || (uint64_t)length > buffer->length) return RN_WRITE_INVALID_LENGTH;
    const size_t size = (size_t)length;
    unsigned char *bytes = malloc(size ? size : 1);
    if (!bytes) return RN_WRITE_NO_MEMORY;
    for (size_t i = 0; i < size; ++i) {
        const int64_t value = buffer->values[i];
        if (value < 0 || value > 255) { free(bytes); return RN_WRITE_INVALID_BYTE; }
        bytes[i] = (unsigned char)value;
    }
    *out = bytes;
    return RN_WRITE_OK;
}

static int64_t rn_write_byte_prefix(const char *path, rn_i64_array *buffer, int64_t length, int *cause) {
    if (!path[0]) return RN_WRITE_INVALID_PATH;
    unsigned char *bytes;
    const int64_t status = rn_prepare_file_bytes(buffer, length, &bytes);
    if (status != RN_WRITE_OK) return status;
    const size_t size = (size_t)length;
    FILE *file = rn_open_bytes(path, 1);
    if (!file) {
        *cause = errno ? errno : EIO;
        free(bytes);
        return *cause == ENOSPC ? RN_WRITE_NO_SPACE : RN_WRITE_IO_ERROR;
    }
    const int write_error = fwrite(bytes, 1, size, file) != size ? (errno ? errno : EIO) : 0;
    const int close_failed = fclose(file);
    const int error = write_error ? write_error : (close_failed ? (errno ? errno : EIO) : 0);
    free(bytes);
    if (!error) return RN_WRITE_OK;
    *cause = error;
    return error == ENOSPC ? RN_WRITE_NO_SPACE : RN_WRITE_IO_ERROR;
}

int64_t rn_try_write_bytes(const char *path, rn_i64_array *buffer, int64_t length) {
    int cause = 0;
    return rn_write_byte_prefix(path, buffer, length, &cause);
}

int rn_write_bytes(const char *path, rn_i64_array *buffer, int64_t length, int release_buffer) {
    const char *operation = "write_bytes";
    int cause = 0;
    const int64_t result = rn_write_byte_prefix(path, buffer, length, &cause);
    if (result == RN_WRITE_INVALID_PATH) rn_byte_error(operation, "путь пуст");
    if (result == RN_WRITE_INVALID_LENGTH) rn_byte_error(operation, "длина вне буфера");
    if (result == RN_WRITE_INVALID_BYTE) rn_byte_error(operation, "байт вне диапазона 0..255");
    if (result == RN_WRITE_NO_MEMORY) rn_byte_error(operation, "не удалось выделить память");
    if (result < 0) rn_byte_io_error(operation, path, cause);
    if (release_buffer) rn_array_release(buffer);
    return 1;
}

#ifdef _WIN32
static int64_t rn_replace_error(DWORD error) {
    if (error == ERROR_DISK_FULL || error == ERROR_HANDLE_DISK_FULL) return RN_WRITE_NO_SPACE;
    if (error == ERROR_NOT_ENOUGH_MEMORY || error == ERROR_OUTOFMEMORY) return RN_WRITE_NO_MEMORY;
    return RN_WRITE_IO_ERROR;
}

static int64_t rn_publish_bytes(const char *path, const unsigned char *bytes, size_t length) {
    wchar_t *target = rn_wide_path(path);
    if (!target) return errno == ENOMEM ? RN_WRITE_NO_MEMORY : RN_WRITE_INVALID_PATH;
    size_t prefix = target[1] == L':' ? 2 : 0;
    for (size_t i = prefix; target[i]; ++i) {
        if (target[i] == L'/' || target[i] == L'\\') prefix = i + 1;
    }
    if (!target[prefix]) { free(target); return RN_WRITE_INVALID_PATH; }
    const DWORD attributes = GetFileAttributesW(target);
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        const DWORD error = GetLastError();
        if (error != ERROR_FILE_NOT_FOUND) { free(target); return rn_replace_error(error); }
    } else if (attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_DEVICE | FILE_ATTRIBUTE_REPARSE_POINT)) {
        free(target);
        return RN_WRITE_IO_ERROR;
    }
    const char *stem = target[prefix] == L'.' ? "ran-tmp-" : ".ran-tmp-";
    enum { suffix_cap = 64 };
    if (prefix > SIZE_MAX / sizeof(wchar_t) - suffix_cap) { free(target); return RN_WRITE_NO_MEMORY; }
    wchar_t *temp = malloc((prefix + suffix_cap) * sizeof(*temp));
    if (!temp) { free(target); return RN_WRITE_NO_MEMORY; }
    memcpy(temp, target, prefix * sizeof(*temp));
    HANDLE file = INVALID_HANDLE_VALUE;
    DWORD error = ERROR_FILE_EXISTS;
    const unsigned long long tick = (unsigned long long)GetTickCount64();
    for (unsigned attempt = 0; attempt < 64; ++attempt) {
        char suffix[suffix_cap];
        const int n = snprintf(suffix, sizeof suffix, "%s%08lx-%016llx-%u", stem,
            (unsigned long)GetCurrentProcessId(), tick, attempt);
        if (n < 0 || (size_t)n >= sizeof suffix) { error = ERROR_INVALID_NAME; break; }
        for (int i = 0; i <= n; ++i) temp[prefix + (size_t)i] = (wchar_t)suffix[i];
        file = CreateFileW(temp, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
        if (file != INVALID_HANDLE_VALUE) { error = ERROR_SUCCESS; break; }
        error = GetLastError();
        if (error != ERROR_FILE_EXISTS && error != ERROR_ALREADY_EXISTS) break;
    }
    if (file != INVALID_HANDLE_VALUE) {
        /* The checked Ran array cap is below DWORD_MAX. */
        DWORD written = 0;
        if (length && !WriteFile(file, bytes, (DWORD)length, &written, NULL)) error = GetLastError();
        else if (written != length) error = ERROR_WRITE_FAULT;
        if (!CloseHandle(file) && error == ERROR_SUCCESS) error = GetLastError();
        if (error == ERROR_SUCCESS && !MoveFileExW(temp, target, MOVEFILE_REPLACE_EXISTING)) error = GetLastError();
        if (error != ERROR_SUCCESS) DeleteFileW(temp);
    }
    free(temp);
    free(target);
    return error == ERROR_SUCCESS ? RN_WRITE_OK : rn_replace_error(error);
}
#else
static int64_t rn_publish_bytes(const char *path, const unsigned char *bytes, size_t length) {
    const char *slash = strrchr(path, '/');
    const size_t prefix = slash ? (size_t)(slash - path + 1) : 0;
    if (!path[prefix]) return RN_WRITE_INVALID_PATH;
    struct stat info;
    if (lstat(path, &info) == 0) {
        if (!S_ISREG(info.st_mode)) return RN_WRITE_IO_ERROR;
    } else if (errno != ENOENT) return RN_WRITE_IO_ERROR;
    const char *suffix = path[prefix] == '.' ? "ran-tmp-XXXXXX" : ".ran-tmp-XXXXXX";
    const size_t suffix_size = strlen(suffix) + 1;
    if (prefix > SIZE_MAX - suffix_size) return RN_WRITE_NO_MEMORY;
    char *temp = malloc(prefix + suffix_size);
    if (!temp) return RN_WRITE_NO_MEMORY;
    memcpy(temp, path, prefix);
    memcpy(temp + prefix, suffix, suffix_size);
    const int fd = mkstemp(temp);
    if (fd < 0) {
        const int error = errno;
        free(temp);
        if (error == ENOMEM) return RN_WRITE_NO_MEMORY;
        return error == ENOSPC ? RN_WRITE_NO_SPACE : RN_WRITE_IO_ERROR;
    }
    int error = 0;
    size_t offset = 0;
    while (offset < length) {
        const ssize_t count = write(fd, bytes + offset, length - offset);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) { error = count < 0 ? errno : EIO; break; }
        offset += (size_t)count;
    }
    if (close(fd) != 0 && !error) error = errno;
    if (!error && rename(temp, path) != 0) error = errno;
    if (error) unlink(temp);
    free(temp);
    if (!error) return RN_WRITE_OK;
    return error == ENOSPC ? RN_WRITE_NO_SPACE : RN_WRITE_IO_ERROR;
}
#endif

int64_t rn_try_replace_bytes(const char *path, rn_i64_array *buffer, int64_t length) {
    if (!path[0]) return RN_WRITE_INVALID_PATH;
    unsigned char *bytes;
    const int64_t status = rn_prepare_file_bytes(buffer, length, &bytes);
    if (status != RN_WRITE_OK) return status;
    const int64_t result = rn_publish_bytes(path, bytes, (size_t)length);
    free(bytes);
    return result;
}

void rn_print_str(const char *value) {
    puts(value != NULL ? value : "null");
}

#ifdef _WIN32

typedef struct { rn_task_fn function; } rn_start_data;

static DWORD WINAPI rn_thread_entry(LPVOID context) {
    rn_start_data *start = (rn_start_data *)context;
    rn_task_fn function = start->function;
    free(start);
    function(NULL);
    return 0;
}

int rn_spawn(rn_task *task, rn_task_fn function) {
    if (task == NULL || function == NULL) {
        errno = EINVAL;
        perror("Ran spawn");
        return -1;
    }
    rn_start_data *start = (rn_start_data *)malloc(sizeof(rn_start_data));
    if (start == NULL) return -1;
    start->function = function;
    task->thread = CreateThread(NULL, 0, rn_thread_entry, start, 0, NULL);
    if (task->thread == NULL) {
        free(start);
        errno = EAGAIN;
        perror("Ran spawn");
        return -1;
    }
    task->started = 1;
    return 0;
}

int rn_await(rn_task *task) {
    if (task == NULL || !task->started) return 0;
    const DWORD result = WaitForSingleObject(task->thread, INFINITE);
    const BOOL closed = CloseHandle(task->thread);
    task->started = 0;
    if (result != WAIT_OBJECT_0 || !closed) {
        errno = EIO;
        perror("Ran await");
        return -1;
    }
    return 0;
}

#else

int rn_spawn(rn_task *task, rn_task_fn function) {
    if (task == NULL || function == NULL) {
        errno = EINVAL;
        perror("Ran spawn");
        return -1;
    }
    const int error = pthread_create(&task->thread, NULL, function, NULL);
    if (error != 0) {
        errno = error;
        perror("Ran spawn");
        return -1;
    }
    task->started = 1;
    return 0;
}

int rn_await(rn_task *task) {
    if (task == NULL || !task->started) return 0;
    const int error = pthread_join(task->thread, NULL);
    if (error != 0) {
        errno = error;
        perror("Ran await");
        return -1;
    }
    task->started = 0;
    return 0;
}

#endif
