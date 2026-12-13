# Platform support policy

This policy is for the Ran SDK and native programs built from Ran. It does not claim that Microsoft or the C_OS project will support a platform for the same period.

## C_OS / Alpine Linux

[C_OS](https://github.com/ehekufa/C_OS/tree/arena/91cca4ba-c-os) is an experimental Alpine Linux distribution, not a new executable or source-file format. Its current image targets x86-64. Ran's C11 SDK and native programs can run there using Alpine's musl toolchain.

- The SDK is supported on C_OS x86-64 when its required shell, Python (for manifests), and C build tools are installed.
- `--target c-os-x86_64` builds an x86-64 executable for the musl C library used by Alpine. On Alpine, it uses `cc` (or `CC`); on another Linux host, set `C_OS_CC` to an x86-64 musl compiler such as `musl-gcc` or `x86_64-alpine-linux-musl-gcc`.
- Raylib and optional Python/LuaJIT add-ons are not included in this target's support claim. They need their own musl-compatible dependencies and CI coverage.
- C_OS is x86-64-only in the referenced branch. Ran's 32-bit Linux target is separate and is not a 32-bit C_OS image.

Example, from an Alpine/C_OS build environment:

```sh
./singularity bootstrap
./singularity check examples/ran_1_0_showcase.rn
./singularity build examples/ran_1_0_showcase.rn --target c-os-x86_64
```

From another Linux host with an x86-64 musl cross-compiler:

```sh
C_OS_CC=x86_64-alpine-linux-musl-gcc \
  ./singularity build examples/ran_1_0_showcase.rn --target c-os-x86_64
```

## 32-bit Linux

The SDK provides `--target linux-i686` for 32-bit x86 Linux executables. It requires an i686-capable GCC toolchain and 32-bit system libraries; on Debian/Ubuntu, install `gcc-multilib` first. Override the compiler with `I686_CC` if needed.

Ran plans to publish and maintain its 32-bit Linux artifacts through **2027-03-09**. After that date, new 32-bit releases and fixes are not promised. This does not imply that the current C_OS image can run 32-bit programs.

## Windows 10

Ran's project policy is to maintain Windows 10 x86-64 compatibility through **2046-11-30** (20 years from the policy date, 2026-11-30). This covers the Ran SDK and native x86-64 programs built with it, subject to the repository's testable feature set. It does not extend Microsoft's operating-system servicing, guarantee support for every Windows 10 edition or driver, or promise compatibility with arbitrary third-party native libraries.

The existing Windows CI checks current Windows runners; those are not Windows 10 machines. A dedicated Windows 10 test environment is still needed before describing Windows 10 as continuously verified. Issues affecting the stated compatibility target should be treated as support bugs while the policy is active.

## CI coverage

The release workflow in `.github/workflows/builds.yml` builds and smoke-tests the Alpine/musl SDK and the 32-bit Linux SDK, then includes both in the downloadable release candidate. Windows CI coverage is defined in the same workflow; it does not currently run on Windows 10 itself.
