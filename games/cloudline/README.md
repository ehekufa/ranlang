# Cloudline · the floating isles

Two short platformers in one app. Pick a world on the title screen; in either game collect three lights and reach the portal. A fall sends you to the start or the middle checkpoint, without taking away any lights.

- **Skybound (3D):** follow the drifting garden islands, using gaps and height changes to time your jumps.
- **Lantern Run (2D):** run and jump across a twilight ridge with swaying lights and a layered landscape.

**Desktop:** WASD or arrows to move, **Space** to jump, **Tab** for the world picker. **1** and **2** switch directly; **R** restarts. The left stick and bottom face button on a gamepad also work. 2D uses only left/right movement.

**Android:** hold and drag the round thumbstick on the left. The distance from its center controls speed, and it can move diagonally in 3D. Use **JUMP** on the right at the same time; touch **WORLDS** to switch at any point. Android uses landscape mode. The first full-screen launch may show Android's own swipe tutorial; dismiss it to play. The menu and controls are rendered in a native Java Material-style layer at display resolution; no browser or WebView is needed.

## Edit the games

Both platform layouts, pickups, checkpoint, movement, jumping, collision and transitions are in the repository's [root `main.rn`](../../main.rn). Each platform is `[x, top y, z, width, depth]` in centimetres; each light/portal is `[x, y, z]`. The C file handles the game world rendering and the platform APIs; the Android interface is under `android/src/main/java/`. If you change the route, update the scripted test waypoints in `presentation.c` so they traverse the new gaps.

## Build and run

Linux x86-64 needs CMake and OpenGL/X11 development packages. Windows x86-64 needs Git Bash, MinGW GCC, `mingw32-make`, binutils, and CMake on `PATH`.

```sh
./singularity bootstrap
bash tools/package-cloudline.sh build/singularity-sdk build/cloudline-release
./build/cloudline-release/game/cloudline  # on Windows, open cloudline.exe instead
```

Keep the art, font, and WAVs next to the executable. For Android 6.0+ (arm64-v8a / x86_64), build on Linux with CMake, JDK 17, Gradle 8.9, Android SDK 35 / build-tools 35.0.0, and the NDK 27.2.12479018:

```sh
bash tools/package-cloudline-android.sh build/singularity-sdk build/cloudline.apk
adb install -r build/cloudline.apk
```

Debug APKs signed with a different key do not install over the previous app; uninstall the old Neon Vault/Cloudline first if Android reports a signature mismatch. The package ID is retained for compatible upgrades. Desktop bundles (games + SDK, unpacked) and the signed Android game APK must fit in **2–8 MB**. The bundled Space Grotesk font is under the included SIL Open Font License.

The two editable platform layouts in [`main.rn`](../../main.rn) are packed by
[Amber](../../docs/amber.md) builders. Each generated platform row preserves
the five editable geometry fields and adds four precomputed collision bounds.
If you change the number of rows, update the corresponding `amber` output
length to nine times the number of platforms.
Both tables use `fuse valid_platforms`: invalid rows are rejected during
the build, before the target executable or APK can contain them.
