# Ran Pong for Android

A separate landscape game (`dev.ran.pong`), installable alongside Cloudline
and the Singularity Android demo. Play to nine against the computer; drag
along the left side of the court to move. The gear icon opens graphics
settings without a text label in the main menu. The Android HUD borrows
Cloudline's landscape artwork, typography and rounded cards; Pong's court,
paddles and ball remain on the selected native renderer.

**Auto** tries Vulkan and falls back to OpenGL ES 2.0 if initialization or
presentation fails, including drivers that report success but do not draw
the startup test primitive. You can select either explicitly, and the settings show
which one is active. Choices persist between launches. Vulkan requires
Android 7+ and a compatible driver; the OpenGL ES path supports Android 6+.
Both paths draw the same game, including the animated ball atlas. On Android,
Vulkan renders into a 320×180 image and returns RGBA pixels to the Android
compositor; it does not need a Vulkan swapchain or a working PixelCopy path.
The fixed-size readback is 225 KiB per frame; this favors compatibility over
zero-copy presentation for this small game. The Cloudline-style menu and
score overlay are separate Android Canvas UI.
Fallback messages report what failed in Pong rather than whether the phone
supports Vulkan in other apps. `adb logcat -d -s RanPong` shows the selected
Vulkan GPU, driver version and initialization or rendering errors. The APK contains the shared desktop rules compiled
from Ran and native libraries for `arm64-v8a` and `x86_64`.

Download `ran-pong-android` from the **Ran Pong Android** workflow run and
unzip it to get the debug-signed `ran-pong.apk`. The emulator screenshots are
uploaded separately as `ran-pong-screenshots`.

Local build (JDK 17, Gradle 8.9, SDK 35, Build Tools 35.0.0, NDK
27.2.12479018, `glslangValidator`):

```sh
./singularity bootstrap
bash tools/package-pong-android.sh build/singularity-sdk build/ran-pong.apk
adb install -r build/ran-pong.apk
```
