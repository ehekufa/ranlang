# Ran / Singularity — release checklist

For the December 10 release, prefer a small tested compiler and complete
native downloads to new language features. Treat `.rnc` and Amber as explicit
opt-ins. Do not change ordinary array ownership or add hot reload on the
release branch; those are separate changes with compatibility costs.

**1.0 feature freeze:** the bundled `std:` modules, explicit protected calls,
Amber and `.rnc` value classes are in scope. Vulkan and Metal adapters remain
experimental examples, not release SDK dependencies. After the freeze, take
only release blockers and documentation/packaging fixes. See the
[release notes draft](release-notes-1.0.md).

## 1. Build a complete candidate

Use a **fresh full** cross-platform workflow run for the intended `main`
commit (not a job-only rerun). Wait for all jobs, including **Validate
complete release candidate** and both **Verify downloaded Cloudline** jobs,
then download `ran-release-candidate`. Its contents are ready to attach individually to a GitHub release; do not upload
the enclosing Actions ZIP. `COMMIT.txt` identifies the tested commit. Run
`sha256sum -c SHA256SUMS` from the extracted candidate on Linux, or
`shasum -a 256 -c SHA256SUMS` on macOS. The staging job does not publish a tag
or a release.

| Want to… | File |
| --- | --- |
| Play Cloudline on Windows x86-64 | `cloudline-windows-x64.tar.gz` |
| Play Cloudline on Linux x86-64 | `cloudline-linux-x64.tar.gz` |
| Test Cloudline on Android | `cloudline-android-debug.apk` |
| Use just the compiler | `singularity-sdk-{linux-x64,windows-x64,macos}.tar.gz` |
| Use the compiler on C_OS / Alpine x86-64 | `singularity-sdk-c-os-x86_64.tar.gz` (includes a Ran demo executable) |
| Use the 32-bit Linux compiler | `singularity-sdk-linux-i686.tar.gz` (supported through 2027-03-09) |
| Run the Android console demo (including `step`/`undo`/`redo`) | `singularity-android-aot-debug.apk` |
| Compile the standalone undo/redo example | `step-undo-example.rn` |
| Install editor highlighting | `ran-lang.vsix` |

Cloudline desktop archives include the SDK. The macOS archive is **SDK
only**. Both Android packages are debug-signed sideload builds, not Play
Store uploads. There is no claim of macOS Cloudline support or release-signed
Android packages in this candidate. The existing Linux/Windows size gate
applies to the unpacked game and SDK, not the compressed download.

### Compatibility gate (required checks)

| Target | What CI verifies on this commit |
| --- | --- |
| Linux x86-64 | Packages SDK and Cloudline on Ubuntu 22.04; exercises both worlds under OpenGL. On a current Ubuntu runner, the extracted SDK runs mixed Ran/C and `.rnc` examples using GCC and Clang, and both compilers produce matching Amber output. |
| Windows x86-64 | Current Windows runner with MinGW GCC and Git Bash; portable SDK, mixed Ran/C, and Cloudline smoke tests. The project policy targets Windows 10 compatibility through 2046-11-30, but the hosted runner is not Windows 10 itself. |
| macOS | SDK self-build and regression tests on the `macos-latest` runner; no Cloudline package. |
| C_OS / Alpine x86-64 | SDK bootstrap, Ran app compilation, and extracted SDK/demo smoke test in Alpine 3.25 with musl. |
| Linux i686 | 32-bit SDK bootstrap, 32-bit program build/run, and extracted SDK smoke test with GCC multilib. 32-bit releases are planned through 2027-03-09. |
| Android | APKs declare API 23+ and include `arm64-v8a` and `x86_64`. CI drives Cloudline and the console demo on API 35 x86-64 and starts the console demo on API 28 x86-64. Static APK inspection does not substitute for a physical ARM64 run. |

The Windows and Linux download jobs independently verify the candidate's
checksums, extract the game bundle into a directory with spaces, check Ran
source with the bundled SDK, and complete both worlds without a repository
checkout. These are headless package checks, separate from the Linux OpenGL
and Android touch tests.

This is a matrix of checks, not a promise about every OS release or every C11
compiler. The C interop contract is the [supported C ABI subset](ffi-design.md),
not the entire C type system. Previously supported native Ran source should
continue to build; keep regression fixtures for existing syntax, generated
behavior, and CLI failures. Removed VM APIs are not restored, and compiled
artifacts must still match the target OS and architecture. There is no stable
binary ABI promised for generated Ran objects or internal runtime functions.

## 2. Start from a download, not a checkout

- **Cloudline desktop:** extract the archive. Enter `cloudline-release/game`
  and run `./cloudline` on Linux or `cloudline.exe` on Windows. Keep assets
  and the program together. The Linux game needs a desktop with OpenGL/X11.
  Try moving and jumping in both Skybound and Lantern Run.
- **Cloudline Android:** install `cloudline-android-debug.apk`, open the game,
  test the stick, separate jump button and world switch. CI exercises these on
  an emulator; a physical arm64 test should be recorded separately.
- **Singularity SDK:** extract the SDK and run `bin/singularity --version`
  (use Git Bash and MinGW GCC on Windows; install a C11 compiler on Linux or
  macOS). Save the source below as `hello.rn`, then run
  `./singularity-sdk/bin/singularity run hello.rn` from the extraction
  directory. Expected output: `42`.

```ran
fn main() {
    print(6 * 7);
}
```

## 3. Freeze, test, and publish

- Freeze CLI and syntax at the candidate. Document known limits, including
  `frozen [i64]` being the only Amber data type and `.rnc` classes being value
  types with statically resolved methods.
- Require byte-identical self-hosting, the Amber/fuse and `.rnc` regression
  tests, and successful platform CI on the exact release commit. Rebuild if
  a release blocker changes the commit.
- Prepare a draft GitHub release on that commit. Upload the normalized files
  and checksum manifest, label debug Android packages as such, review the
  notes, and verify each asset opens from the Releases page. Publish only
  after this review; Actions artifacts are temporary, not release links.

An indexed `fuse` reports the rejected cell and value without changing
existing Boolean predicates. Do not claim “instant builds”; publish measurements
with machine, workload, and whether they include native C compilation.
