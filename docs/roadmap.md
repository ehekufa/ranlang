# Ran roadmap

## Direction: a general-purpose native language

Ran should serve systems tools, libraries, games and applications with the
same core language. Cloudline is an integration test, not the intended limit
of the language. Use C libraries through an explicit ABI rather than cloning
all of C or C++. Keep `.rnc` extensions optional; an ordinary `.rn` program
should not need classes, a VM, or a package manager to build.

Borrow ideas, not syntax or legacy behavior: the small ABI boundary and
predictable representation of C, explicit allocation and resource cleanup
from Zig and Odin, and organization of code through types and names from
C++ without requiring its object model or runtime.

## Current foundation

- Singularity is written in Ran, emits C11, and builds byte-identical
  generations of itself. A Bash launcher and a C toolchain are required;
  Cargo, Rust, C++ and a VM are not.
- Cloudline is native on Linux, Windows, and Android. Game logic is in Ran;
  Raylib and platform presentation stay in C. Native application logic can
  already call a small, explicitly declared subset of the C ABI.
- Amber provides immutable build-time `i64` tables. `.rnc` adds small opt-in
  value-class libraries. Neither is a prerequisite for systems programming.
- Native support is not full C compatibility: typed raw pointers, an explicit
  C record layout, and calling Ran from C are not yet supported as a public
  ABI. Existing ordinary arrays still use the current reference-counted
  descriptor; their ownership semantics are not silently changed.

## Order of work

| Milestone | Proof that it works |
| --- | --- |
| **Ship the tested baseline.** Freeze behavior of the release candidate. Only fix issues that stop a supported build or download from working. | Download, unpack, and run the actual game and SDK packages. Re-run the [release checks](release.md) on the exact commit to be published. |
| **1. Make the C boundary useful.** Add fixed-width ABI integers (start with `i32`), `void` returns, host-sized lengths, and explicit opaque handles in `unsafe` calls. Implement linked C calls before extending dynamic loading. | A small Ran program opens a database through SQLite's C API, runs a statement, handles a failure, and closes the handle with `defer`. A C harness verifies the types and calling convention; no application-specific C wrapper. Test on each claimed ABI before advertising it. |
| **2. Make data and memory predictable.** Specify which values contain data and which borrow a buffer. Add fixed arrays and borrowed slices with explicit lifetime rules, then allocator-backed buffers and arenas. Do not add tracing GC or implicit reference counting to those types. | A native file/packet utility uses a caller-provided buffer, handles malformed input, and performs no per-packet allocation. Negative tests cover out-of-bounds access and invalidating a borrow. Changes to old `[i64]` behavior require a separate migration plan. |
| **3. Build dependable native libraries and tools.** Define a C export and record layout, byte/text I/O, and a small declarative recipe for linking several targets. | A C executable links a Ran library and calls it through a documented header. A command-line program builds in a clean directory and passes end-to-end tests for files, exit codes and diagnostics. |
| **4. Grow real use cases.** Add networking, threads, and platform bindings as reusable libraries, with exceptions or dynamic object systems out of the core unless a concrete use case justifies them. | Keep three independent projects healthy: a command-line tool, a C-linked library, and Cloudline. Publish measured build times and package sizes for named targets rather than universal claims. |

Start milestone 1 with one coherent feature: linked `i32` parameters and
results plus `void` results, with a C ABI test harness. Opaque handles and
SQLite are the acceptance test for the complete milestone, not claims about
what the compiler already supports.

[Current subset and tests](bootstrap.md) · [C ABI design](ffi-design.md) ·
[Zig and Odin influences](zig-odin-direction.md) · [Release checks](release.md)

## Graphics and native libraries

Prefer reusable libraries in Ran over moving platform-specific driver code
into the language. [Graphics experiments](graphics.md) start with a Ran
software canvas and optional Vulkan and Metal adapters. Cloudline remains
on Raylib until a replacement can run the same gameplay and presentation
tests. FFI remains the boundary for system APIs and existing libraries.
