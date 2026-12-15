#ifndef RAN_RUNTIME_H
#define RAN_RUNTIME_H

#include <stdint.h>
#include <stddef.h>
#ifdef _WIN32
#include <windows.h>
typedef HANDLE rn_thread_handle;
#else
#include <pthread.h>
typedef pthread_t rn_thread_handle;
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef void *(*rn_task_fn)(void *);
typedef struct {
    rn_thread_handle thread;
    int started;
} rn_task;

typedef struct rn_i64_array rn_i64_array;
/* Borrowed static view; no heap handle, ownership or reference count. */
typedef struct { const int64_t *values; int64_t length; } rn_frozen_i64;
int64_t rn_frozen_len(rn_frozen_i64 array);
int64_t rn_frozen_get(rn_frozen_i64 array, int64_t index);
#ifdef RN_AMBER_STAGE
/* Host staging only: the view must not outlive its backing array. */
rn_frozen_i64 rn_array_frozen_view(rn_i64_array *array);
#endif

void rn_print_i64(int64_t value);
void rn_i64_overflow(void);
void rn_i64_div_zero(void);
int64_t rn_i64_neg(int64_t value);
int64_t rn_i64_add(int64_t left, int64_t right);
int64_t rn_i64_sub(int64_t left, int64_t right);
int64_t rn_i64_mul(int64_t left, int64_t right);
int64_t rn_i64_div(int64_t left, int64_t right);
void rn_print_f64(double value);
void rn_print_bool(int value);
void rn_print_str(const char *value);
double rn_random_f64(void);
int64_t rn_now_ms(void);
int64_t rn_elapsed_ms(int64_t start_ms);
double rn_delta_seconds(int64_t start_ms);
rn_i64_array *rn_array_literal(size_t length, const int64_t *values);
rn_i64_array *rn_array_alloc(int64_t length);
int64_t rn_array_len(rn_i64_array *array);
int64_t rn_array_get(rn_i64_array *array, int64_t index);
void rn_array_set(rn_i64_array *array, int64_t index, int64_t value);
void rn_array_assign(rn_i64_array **destination, rn_i64_array *source);
void rn_array_take_assign(rn_i64_array **destination, rn_i64_array *source);
/* Retain the handle, not its data: NULL and explicitly freed handles are safe to copy. */
void rn_array_retain(rn_i64_array *array);
void rn_array_release(rn_i64_array *array);
void rn_array_free(rn_i64_array *array);
void rn_array_free_owned(rn_i64_array *array);

/* Fixed-capacity scalar history used by Ran `step` blocks. */
typedef struct {
    void *addresses[64];
    size_t sizes[64];
    unsigned char before[64][8];
    unsigned char states[17][64][8];
    size_t count;
    size_t watch_count;
    size_t transactions;
    size_t cursor;
    int initialized;
    int active;
} rn_history;
void rn_history_begin(rn_history *history);
int rn_history_watch(rn_history *history, void *address, size_t size);
void rn_history_commit(rn_history *history);
int rn_history_undo(rn_history *history);
int rn_history_redo(rn_history *history);

/* Sole-owner buffer; const pointers are temporary read-only borrows. */
typedef struct rn_owned_buffer rn_owned_buffer;
rn_owned_buffer *rn_buffer_create(int64_t length);
void rn_buffer_dispose(rn_owned_buffer *buffer);
int64_t rn_buffer_len(const rn_owned_buffer *buffer);
int64_t rn_buffer_get(const rn_owned_buffer *buffer, int64_t index);
void rn_buffer_set(rn_owned_buffer *buffer, int64_t index, int64_t value);
void rn_buffer_fill(rn_owned_buffer *buffer, int64_t value);
/* Byte-buffer intrinsics called by generated C. The release flag is for owned temporaries. */
int64_t rn_unicode_class(int64_t scalar);
int64_t rn_text_byte_len(const char *text);
int64_t rn_text_copy_bytes(rn_i64_array *buffer, int64_t offset, const char *text, int release_buffer);
int64_t rn_read_bytes_into(const char *path, rn_i64_array *buffer, int release_buffer);
/* Nonnegative byte count; -1 missing, -2 capacity, -3 empty path, -4 I/O, -5 memory. */
int64_t rn_try_read_bytes_into(const char *path, rn_i64_array *buffer);
/* Streaming byte lines: positive open token or -1 missing, -2 limit, -3
 * empty path, -4 I/O, -5 memory. Read: byte count or -1 EOF, -2 oversized,
 * -3 invalid token, -4 I/O. Close consumes the token even on error. */
int64_t rn_open_line_input(const char *path);
int64_t rn_open_line_input_bytes(rn_i64_array *buffer, int64_t length);
int64_t rn_read_line_input(int64_t token, rn_i64_array *buffer);
int rn_close_line_input(int64_t token);
/* Directory iteration uses the line input status codes; open also returns
 * -6 for a non-directory. An oversized entry is skipped, not truncated. */
int64_t rn_open_directory_input(const char *path);
int64_t rn_read_directory_input(int64_t token, rn_i64_array *buffer);
int rn_close_directory_input(int64_t token);
/* Project-relative ASCII path from a byte buffer; returns size, -1 on invalid/unreadable paths or -2 on overflow. */
int64_t rn_read_source_into(rn_i64_array *path_bytes, int64_t length, rn_i64_array *buffer, int64_t offset, int release_mask);
void rn_set_arguments(int argc, char **argv);
int64_t rn_argument_into(int64_t index, rn_i64_array *buffer, int release_buffer);
int64_t rn_source_parent_length(rn_i64_array *entry, int64_t length, int release_buffer);
/* A zero relative length reads entry itself; otherwise resolve under its directory. */
int64_t rn_read_project_into(rn_i64_array *entry, int64_t entry_length, rn_i64_array *path, int64_t length, rn_i64_array *buffer, int64_t offset, int release_mask);
int rn_write_bytes(const char *path, rn_i64_array *buffer, int64_t length, int release_buffer);
/* 0 success; -1 path, -2 length, -3 byte, -4 memory, -5 I/O, -6 no disk space. */
int64_t rn_try_write_bytes(const char *path, rn_i64_array *buffer, int64_t length);
int64_t rn_try_replace_bytes(const char *path, rn_i64_array *buffer, int64_t length);
int rn_spawn(rn_task *task, rn_task_fn function);
int rn_await(rn_task *task);
void *rn_ffi_resolve(const char *library, const char *symbol);
void rn_ffi_abort(void);
void rn_ffi_missing(const char *library, const char *symbol);
void rn_missing_return(const char *function_name);

#ifdef __cplusplus
}
#endif

#endif
