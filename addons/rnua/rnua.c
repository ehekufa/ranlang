#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>
#include <luajit.h>

enum { done, invalid_path, no_memory, jit_unavailable, init_error, load_error, script_error };

static int open_libraries(lua_State *state) {
    luaL_openlibs(state);
    return 0;
}

static void report_error(lua_State *state, const char *phase) {
    /* Error objects need not be strings. Don't invoke a user conversion. */
    size_t size;
    const char *message = NULL;
    if (lua_type(state, -1) == LUA_TSTRING) message = lua_tolstring(state, -1, &size);
    fprintf(stderr, "rnua: %s: ", phase);
    if (message) fwrite(message, 1, size, stderr);
    else fputs("Lua error (non-string value)", stderr);
    fputc('\n', stderr);
}

static int load_script(lua_State *state, const char *input, int from_file) {
    if (from_file) return luaL_loadfilex(state, input, "t");
    return luaL_loadbufferx(state, input, strlen(input), "=Rnua text", "t");
}

static int64_t run_script(const char *input, int from_file) {
    lua_State *state = luaL_newstate();
    if (!state) return no_memory;

    int result = done;
    if (!luaJIT_setmode(state, 0, LUAJIT_MODE_ENGINE | LUAJIT_MODE_ON)) result = jit_unavailable;
    else if (lua_cpcall(state, open_libraries, NULL) != 0) {
        report_error(state, "initialization");
        result = init_error;
    } else if (load_script(state, input, from_file) != 0) {
        report_error(state, "load");
        result = load_error;
    } else if (lua_pcall(state, 0, 0, 0) != 0) {
        report_error(state, "execution");
        result = script_error;
    }
    lua_close(state);
    return result;
}

int64_t rn_rnua_run_file(const char *path) {
    if (!*path) return invalid_path;
    return run_script(path, 1);
}

int64_t rn_rnua_run_text(const char *source) {
    return run_script(source, 0);
}
