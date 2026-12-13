# «It’s Time!» — Amber Memory

`amber` declares a static read-only table. The simplest form is a literal:

```ran
amber table = [21, 42];

fn main() {
    for value in table {
        print(value);
    }
}
```

Ran infers `frozen [i64]`. The literal must contain at least one signed decimal
integer literal; negative values and a trailing comma are allowed. It is
embedded directly in C11; no host builder, runtime allocation, or C compiler
for `emit-c` is needed. `for value in table` visits each element in order.

## Compute a table when it is not already known

If the values have to be computed, use an Amber builder. The type annotation
is optional here too:

```ran
amber squares = build_squares(8);

amber fn build_squares(out: [i64]) {
    for (let mut i = 0; i < array_len(out); i = i + 1) {
        out[i] = i * i;
    }
}

fn first_nonzero(table: frozen [i64]) -> i64 {
    return table[1];
}

fn main() {
    print(first_nonzero(squares));
}
```

An Amber declaration goes with the project's global declarations, before the
function bodies in its file. The computed initializer spells `builder(N)`, where `N`
is a positive integer literal, **not** an ordinary function call. The builder
has exactly one `[i64]` parameter and no return value. Singularity owns its
zero-initialized output buffer; the builder may fill it but cannot free or
return it. No new ownership rules for ordinary `[i64]` returns are needed.
Unwritten cells stay zero. Imported Ran sources may declare Amber values and
builders.

## «Пломба» (`fuse`): a contract on the generated data

Attach a named predicate to the declaration if the output must satisfy a
structural invariant before it can be embedded:

```ran
amber squares = [0, 1, 4, 9] fuse strictly_increasing;

amber fn strictly_increasing(table: frozen [i64]) -> bool {
    for (let mut i = 1; i < array_len(table); i = i + 1) {
        if (table[i - 1] >= table[i]) { return false; }
    }
    return true;
}
```

The predicate is an `amber fn` with exactly one `frozen [i64]` parameter.
It runs on the finished cells (from a literal or builder) before target
compilation and shares the existing Amber step budget. A literal with a fuse
requires a host compiler to execute the predicate. Supported result types:

- `bool`: `true` accepts the table; `false` rejects it. Existing predicates
  do not need to change.
- `i64`: `-1` accepts; `-2` rejects the whole table without a cell location;
  an in-range zero-based index rejects the table and prints that cell's
  index and value. Any other result is a predicate error, not an access to
  an out-of-bounds cell.

For example, an extra unfilled row in Cloudline’s Skybound table is reported
by its width cell: `Amber fuse blown: sky (fuse valid_platforms): cell[66] = 0`.
On rejection, Singularity leaves any previous artifact untouched. `check`
validates the signature without running the predicate. Neither the predicate
nor a runtime check is included in the materialized C11.

## Reading and copying

Use `for value in table` for sequential reads, `table[i]` (bounds checked)
for a specific cell, and `array_len(table)` for the length. A function expecting
`frozen [i64]` receives a read-only view; copying the view does not copy the
payload. An Amber binding cannot be reassigned. A frozen value cannot be
changed through a local alias, passed as a mutable `[i64]`, or passed to
`free`. To edit the data at runtime, explicitly allocate a mutable array,
copy the desired cells, and free that allocation when done. There is no
implicit conversion or `thaw` in this version.

## Builder restrictions and limits

- Builders and helpers are marked `amber fn`. They use checked integer
  arithmetic, booleans, local bindings, arrays from literals or parameters,
  and normal branching/loops. Parameters may also be read-only frozen views. Calls may target `array_len` or earlier
  `amber fn` definitions in project declaration order. No recursion or calls
  into ordinary Ran functions. Runtime Ran functions cannot call builders.
- Builders cannot access ordinary globals or other Amber values. No clock,
  random source, I/O, `print`, `spawn`, `defer`, explicit heap allocation,
  FFI/Raylib, floating point, strings, or aggregate/match expressions. In this
  slice array literal elements in builders cannot contain function calls.
- At most 32 Amber values and 32 builder/helper definitions per project,
  with at most 16,384 output cells total. The host executable has a shared
  200,000-step budget (including each loop iteration). Build-time integer
  overflow, out-of-bounds access, or exhaustion fails the build instead of
  publishing partial data. This is a language restriction, not an OS sandbox
  for running arbitrary untrusted build toolchains.

## Two phases for builders and fuses, no VM

1. Singularity checks the project and emits a private C11 staging template.
   `check` stops here and requires no C compiler. The driver compiles and
   runs only the restricted builders and fuses as a temporary native **host** executable.
   It does not link project C files or run ordinary globals, `main`, or any
   target code. The stage emits signed integer values, including `INT64_MIN`,
   not host pointers, padding, or raw bytes.
2. `emit-c` writes the materialized C11 with `static const int64_t` payloads
   and bounds-checked static views. The builders and their staging entry point
   are removed. `build`/`run` link ordinary target code and C libraries from
   there. Android builds run the stage on the desktop, then compile the
   materialized C with NDK Clang for the chosen ABI.

Set `HOST_CC` to a GCC/Clang-compatible host compiler when needed. For native
builds it defaults to `CC`, or `cc` (`gcc` on Windows) if `CC` is unset. For
`build --target android-*` it defaults to the host compiler regardless of
`CC`. If cross-compiling materialized C yourself with `emit-c`, set `HOST_CC`
explicitly when `CC` is a cross-compiler. `check` never invokes a C compiler;
`emit-c` only does so when a project has a builder or fuse. Strings and object graphs are future work.

## Cloudline

The editable layouts in root `main.rn` now generate four collision limits
per platform at build time. A shared `fuse valid_platforms` rejects missing
rows, nonpositive dimensions, and inconsistent bounds. The physics loop reads those limits directly;
no platform table is allocated, unpacked or rebuilt at runtime. Lighting,
rendering, audio, and window initialization are separate. The two tables each
hold 63 cells (1,008 bytes total, including 448 bytes of derived collision
limits); this is payload size, not an APK-size or startup-time estimate.

Try the short example with `./singularity run examples/amber_quick.rn`, or
`./singularity run examples/amber.rn` for a computed table with a fuse.
