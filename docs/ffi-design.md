# Ran FFI design and implementation contract

Ran can call a narrow subset of the C ABI from compiled programs. C11 builds can dynamically load a named native library. The former C API for executing Ran source in a host was removed with the VM.

## Goals

- Call existing C libraries from Ran on desktop and Android without moving application/game logic into Java or C glue.
- Export selected Ran functions through a stable C ABI so C, C++, Java/JNI, and other runtimes can call them.
- Keep declarations portable and explicit; make ownership, nullability, and unsafe operations visible in source.
- Use one declaration model for the CLI/native backend and Android runtime. Unsupported ABI combinations must fail with a compile-time diagnostic, not silently change behavior.

## Proposed source syntax

The syntax accepted by the current prototype is limited to `i64` values and NUL-terminated C strings (`*const u8`); declarations must precede `fn main`, calls must appear inside an `unsafe { ... }` expression, and symbols can be resolved from the process/system runtime or a named shared library:

```rn
unsafe extern "C" {
    fn llabs(value: i64) -> i64;
}

unsafe extern "C" from "./libtext.so" {
    fn ran_text_length(value: *const u8) -> i64;
}

fn main() {
    let magnitude = unsafe { llabs(-17) };
    let length = unsafe { strlen("Ran FFI") };
    print(magnitude);
    print(length);
}
```

Singularity supports up to six arguments (`i64` or `*const u8`), `i64`
return values and 64-bit C ABIs. Without `from`, the system linker resolves
symbols; with `from`, the C runtime uses the host's dynamic loader. Supply
`--c-source` to compile another translation unit or `--link-lib` and
`--link-search` for native libraries. Only call trusted symbols with the exact
declared signature. FFI is unsafe, not a sandbox.

A later project-manifest mechanism may select and package libraries. The exact syntax is provisional until the project/package format exists. A raw symbol is never guessed from a C header; an explicit declaration must provide its ABI signature.

## ABI support boundaries

The goal is a practical middle ground between C's directness and C++'s richer organization: common scalar bindings should stay lightweight, while ABI-sensitive features remain explicit rather than being inferred from C/C++ headers. Planned support boundaries are:

- `f32`/`f64`: direct C ABI scalars only after target-specific calling-convention tests; no implicit widening, varargs, or platform-dependent `long double` in the initial extension.
- Pointers: explicit typed raw pointers, nullable only where declared, and callable only in `unsafe`; C strings remain distinct from arbitrary byte pointers. Ownership and deallocation must be stated by wrappers, not guessed by the FFI.
- Structs: C-compatible layout only when explicitly marked and tested; ordinary Ran structs/methods are not automatically ABI-compatible. No C++ classes, constructors, exceptions, vtables, or name mangling.
- Callbacks: defer until callback lifetime, thread affinity, panic/error propagation, and Android/JNI teardown rules can be represented and tested. No implicit closure-to-function-pointer conversion.

## Next ABI expansion

Next, implement end-to-end:

- Project-manifest library selection and target packaging; the CLI link flags and explicit `from` paths are manual build/runtime interfaces today.
- `void`, fixed-width integer, `usize`, `f32`/`f64`, and explicitly typed pointer parameters/returns with correct per-target calling conventions.
- C-compatible `#[repr(C)]` records after record layout has a specification.
- Using the same declared native bindings from Android's shared runtime.
- Exporting selected Ran functions as unmangled `extern "C"` symbols and calling them from a C test harness.
- Header/binding generation as a separate tool step; no text-based or regex-based source rewriting.

Variadic functions, C++ name mangling/classes/exceptions, callbacks, async callbacks across JNI, and ownership of foreign allocations are out of the initial subset. They require explicit extensions and separate safety tests.

## Safety and portability rules

- Compiler implementation details never define the public ABI by accident: the ABI is explicitly `C`, and exported names/layouts are tested from C.
- Raw pointers cannot be dereferenced in safe Ran code. `unsafe` is required for raw FFI calls unless wrapped by a checked safe API.
- Strings are not implicitly interchangeable with C strings. `CString`/`CStr`-style conversion must state encoding, termination, nullability, and who frees memory.
- A foreign function's declared signature must match the linked symbol. A mismatch is undefined behavior; the compiler can validate syntax/types, while integration tests validate known bindings.

## Acceptance tests

Current acceptance tests in `examples/backend_conformance.rn`, `examples/ffi_linked.rn`, and CI:

- Run the same `let mut`/`if`/`while`/boolean/FFI sample through Linux Singularity and C11 builds; compare output.
- Compile a tiny static C library and call it from both native `rn build` and `rn emit-c` builds using explicit link search/library options.
- Reject FFI calls outside `unsafe`, wrong argument counts/types, unsupported declarations, and missing symbols with clear errors.

Before general FFI is considered complete:

1. Test integer, float, pointer, string conversion, null/error, and exported-symbol cases.
2. Build and invoke an Android/JNI test binding against the same declaration and verify results on supported ABIs.
3. Verify runtime library loading, mismatched signatures where detectable, and unsupported targets produce clear diagnostics.
4. Run memory-safety tests for ownership wrappers; raw pointer calls stay explicitly unsafe.
