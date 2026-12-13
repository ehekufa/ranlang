# Graphics in Ran: libraries and native adapters

The graphics path is split by responsibility. Reusable code such as color
validation, rasterization, clipping, and later draw lists can live in Ran.
Creating windows, presenting frames, and making driver calls still need the
platform APIs. The experimental adapters use the existing `unsafe extern
"C"` boundary; they do not add a C++ toolchain, a VM, or a dependency to
programs that don't use them.

## Pure Ran libraries

- [`color.rnc`](../include/graphics/color.rnc): `RGB` value, validation, and
  conversion to `0xRRGGBB`.
- [`canvas.rnc`](../include/graphics/canvas.rnc): clipped, half-open RGB
  rectangles in a caller-owned buffer. The library allocates no buffers;
  the caller controls storage and lifetime. Its current storage is an
  ordinary Ran `[i64]` with one component per cell, not a zero-copy GPU
  upload format or a throughput-oriented image library.

Both ship in the [SDK library](stdlib.md). Use `import "std:canvas";` or
`import "std:color";` directly, without copying the sources into your project.
To draw the example, run this from a directory where `ran-canvas.ppm` may be
created or overwritten:

```sh
./singularity bootstrap
bash tools/run-ran-canvas.sh build/singularity-sdk/bin/singularity
```

The PPM demo uses the existing filesystem runtime to save its bytes. The
rasterization itself does not use Raylib or another graphics library.

## Raylib from a clean project (Linux desktop)

Install a shared development build of **Raylib 5.5 or newer** and `pkg-config`.
`pkg-config --modversion raylib` should report the installed version. For a
custom install prefix, set `PKG_CONFIG_PATH` to its `lib/pkgconfig` directory
and make the shared library available to the system loader. The SDK ships
its small C bridge and Ran declarations, not Raylib or its runtime dependencies.
No Raylib dependency is added to ordinary Ran builds.

Create `main.rn` with `import "std:raylib";` and run either command:

```sh
singularity run . --with-raylib
singularity build . --with-raylib -o game
```

Try [the keyboard demo](../examples/raylib_project/main.rn): use the left and
right arrows to move, and Esc to close. `--with-raylib` currently targets Linux
only. The separately packaged Cloudline and Pong builds are unchanged.

- `ray_open(w, h, title, fps)` returns whether the single desktop window is
  ready. Use `defer ray_close();` and loop until `ray_should_close()`.
- `ray_begin(background)` clears a frame; draw with `ray_rectangle`,
  `ray_text`, `ray_texture`, or `ray_font_text`, then call `ray_end()`.
  Packed colors are `0xRRGGBBAA` (use decimal `i64` literals in Ran).
  `ray_key_down` and `ray_key_pressed` use Raylib key codes.
- `ray_load_texture`, `ray_load_font`, and `ray_load_sound` return an `i64`
  handle or `0` on failure. Load and drop assets outside a frame; use
  `ray_drop` to free them early, or let `ray_close` release them. Up to 64
  assets may be live. Sound needs a working audio device on the host.
- `ray_capture(path)` saves the current frame before `ray_end`, for example
  to a `.png` file. Keep windowing and rendering on the main thread.

This is a small scalar ABI for 2D drawing, not bindings for every Raylib API.
3D models, streamed music, and SDL are outside this first release of the bridge.

## Backend-independent 3D math

[`std:vec3` and `std:mat4`](stdlib.md#3d-vectors-and-transforms) provide
`f64` vectors and affine transforms. [`std:quat`](stdlib.md#quaternion-rotations)
adds quaternion rotation and interpolation. None of these libraries opens
windows or links a graphics library.

## Native API examples

| API | Current scope | Requirements |
| --- | --- | --- |
| Vulkan (offscreen) | Linux image clear and pixel readback | Vulkan headers, loader and driver supporting a host-visible linear RGB(A) image. Mesa's software driver can run it without physical GPU hardware. |
| Vulkan (window) | Optional 2D backend with PNG/PAM sprites, bitmap text, resize and keyboard input; runs Pong written in Ran | Linux desktop, GLFW, libpng, Vulkan headers, loader, and a present-capable Vulkan driver. |
| Metal | macOS offscreen texture clear and pixel readback | Apple SDK and a usable Metal device (the adapter is a small Objective-C source file). |
| Raylib | Existing Cloudline window, input, audio, and rendering | Unchanged on Linux, Windows, and Android. |

```sh
# After ./singularity bootstrap on the relevant host:
bash tools/run-ran-gpu.sh build/singularity-sdk/bin/singularity vulkan
bash tools/run-ran-gpu.sh build/singularity-sdk/bin/singularity metal
```

The same Ran program chooses a color and checks the returned pixel on both
APIs. The adapter calls native driver APIs, waits for completion, and returns
an actual readback result, not a simulated success. Exit `77` means there is
no compatible device/driver; other nonzero codes fail the check. Vulkan's
headers and link search path can be overridden with `VULKAN_INCLUDE_DIR`
and `VULKAN_LIBRARY_DIR`. An alternate loader may also need `LD_LIBRARY_PATH`
explicitly set at run time.

None of these adapters replace the Raylib backend in Cloudline. Metal is
still offscreen-only. The 2D window API below is separate from the SDK and
from the offscreen readback examples.

[Amber Stage](amber-stage.md) is a separate headless Vulkan prototype. It
renders three baked indexed meshes with scene-local RGBA textures from a
versioned image in A → B → A. It checks the sampled pixels and reuse of
the geometry buffer and texture, without opening a window. The same image
also carries static 2D colliders, queried on the CPU.

## Windowed Vulkan 2D

[`vulkan_window.rnc`](../addons/vulkan_window/vulkan_window.rnc) is a reusable
opt-in add-on for small 2D programs. It opens a GLFW window with **no OpenGL
context** and draws straight into Vulkan swapchain images. A frame is
`vk_window_begin(rgb)`, followed by `vk_window_rect(...)` and/or
`vk_window_sprite(...)` / `vk_window_sprite_region(...)`, then
`vk_window_present()`. Coordinates are integer pixels on a logical
canvas, clipped to that canvas and scaled to fit without stretching. `rgb`
is `0xRRGGBB`; opaque rectangles and alpha-blended sprites are drawn in
call order. No frame is copied back to the CPU during the game.

- Use `vk_window_open(...)` and `defer vk_window_close()` on the main thread.
  Only one window is supported. `vk_window_poll()` processes events;
  `vk_window_key_down(key)` reads current keyboard state.
- `vk_window_present()` returns `Presented` (submitted for presentation),
  `Skipped` (e.g. minimized or swapchain out of date), or `Failed`.
  Resizing rebuilds the swapchain; `vk_window_generation()` exposes its
  generation for tests and diagnostics.
- The backend uses FIFO presentation, one graphics submission in flight,
  and a presentation semaphore per swapchain image. Up to 1,024 visible
  rectangles and sprites can be queued per frame. Consecutive sprites that
  use the same texture are rendered by one instanced draw. A rectangle or
  a texture change starts a new batch; a change of sprite tint does not.
  There is no sorting, so overlaps and alpha preserve call order. The instance buffer and textures survive
  swapchain rebuilds; only the render-pass pipeline is recreated.

### Textures and sprites

1. After opening the window, call `vk_window_enable_sprites(vertex_spv,
   fragment_spv)` with the compiled shaders from `addons/vulkan_window/`.
   The runner builds these automatically. Rectangles still work without
   enabling sprites.
2. `vk_window_load_texture(path)` returns a positive texture handle, or `0`
   on failure. The format is detected from the file signature: **PNG** is
   decoded via libpng into straight RGBA8 (including indexed transparency),
   and Netpbm **PAM** `P7` supports `DEPTH 4`, `MAXVAL 255`, `TUPLTYPE RGB_ALPHA`.
   Each side is 1–2048 pixels, PNG input is capped at 32 MiB, and up to 16
   textures may be live. Rotation is not part of this API. PNG support
   belongs to this add-on, not the core SDK: a manual
   PAM-only build can omit `-DRN_VK_ENABLE_PNG` and the libpng link flag.
3. Between begin and present, call `vk_window_sprite(handle, x, y, w, h)`
   for a whole texture, or `vk_window_sprite_region(handle, source, x, y, w, h)`
   for an atlas cell. `source` is a `VkSpriteRegion` with integer texel
   coordinates from the top left. A region must be nonempty and entirely
   inside the texture; otherwise the call returns `false` and queues nothing.
   Clipping at the canvas preserves the visible texture coordinates. The
   shader clamps each sample to the specified cell, so it cannot read from
   a neighboring cell at a shared edge.
4. Call `vk_window_drop_texture(handle)` when no longer needed, or close the
   window to free all textures. Load and drop textures outside a frame:
   they are synchronous and should not be used in the game loop.

For example, to draw the second 16×16 cell of the top row at `(80, 40)`,
scaled to 32×32:

```ran
let cell = VkSpriteRegion { x: 16, y: 0, width: 16, height: 16 };
let drawn = vk_window_sprite_region(atlas, cell, 80, 40, 32, 32);
```

For a color multiplier and opacity, use `vk_window_sprite_tinted` or
`vk_window_sprite_region_tinted` with one extra argument, `rgba`. Build
that value with `vk_rgba(red, green, blue, alpha)` (each channel is 0–255;
the result is packed as `0xRRGGBBAA`). The shader multiplies the texture's
RGB by the tint's RGB and the texture's alpha by the tint's alpha, then
blends with straight alpha. White at full opacity leaves the sprite
unchanged; the original functions continue to use that default.

```ran
let drawn = vk_window_sprite_region_tinted(atlas, cell, 80, 40, 32, 32,
                                           vk_rgba(255, 255, 255, 128));
```

### Bitmap labels

Import [`bitmap_text.rnc`](../addons/vulkan_window/bitmap_text.rnc) to use the
same sprite renderer for text. Load [`ui-font.png`](../addons/vulkan_window/ui-font.png)
as a texture once, then draw a label between begin and present:

```ran
let drawn = vk_bitmap_label(font, "ПОБЕДА СЛЕВА", scratch, 88, 75, 2);
```

`scratch` is a reusable caller-owned `[i64]` buffer with room for the UTF-8
bytes. `vk_bitmap_draw(font, bytes, span, x, y, scale)` reads an existing
`TextSpan` instead. `vk_bitmap_measure(bytes, span, scale)` returns
`VkBitmapTextSize::Size(width, height)` or `Invalid`. The font has a fixed
16-column grid of 6×8 cells: printable ASCII, `А`–`я`, then `Ё` and `ё`.
At scale 1 the advance is 6 pixels and the line height is 8; measurement
counts characters, not UTF-8 bytes. Space advances without drawing, and
LF starts a new line. The supplied lowercase glyphs look like capitals.
Scale is 1–32, with at most 1,024 bytes per label. Malformed UTF-8 and
characters outside the supported set are rejected before anything is
queued. A valid label may be partly queued if the frame's draw limit is
reached.

`vk_bitmap_draw_tinted` and `vk_bitmap_label_tinted` take the same extra
`rgba` argument. The bundled font is white, so tint sets the glyph color.
Glyphs use the same batching as sprites. There is no TrueType dependency,
Unicode normalization or shaping. The supplied PNG can be regenerated
with `python3 tools/make-window-font.py`; running Pong does not run Python.

### Running Pong and the tests

For example, on Debian/Ubuntu install `libglfw3-dev`, `libvulkan-dev`, `libpng-dev`,
`glslang-tools` and a working Vulkan driver, then run from a graphical session:

```sh
./singularity bootstrap
bash tools/run-ran-vulkan-window.sh build/singularity-sdk/bin/singularity
```

[Pong](../addons/vulkan_window/pong.rn): **W/S** controls the left paddle,
**↑/↓** controls the right. First to nine wins; **Space** resets and **Esc**
closes. The ball cycles through four frames in one PNG atlas without
re-uploading it. The score and Russian winner banner use the bitmap text
module and share colors with the paddles.
The game rules and fixed-step loop are Ran; GLFW and Vulkan calls are
behind a narrow C adapter. Custom search paths are
`GLFW_INCLUDE_DIR` / `GLFW_LIBRARY_DIR`,
`VULKAN_INCLUDE_DIR` / `VULKAN_LIBRARY_DIR`, and
`PNG_INCLUDE_DIR` / `PNG_LIBRARY_DIR`.

`--smoke` uses the real GLFW window adapter and checks four successful
presentations before requesting a resize, then four after swapchain
recreation. The test-only build reads sample pixels to verify atlas offsets,
cell edges, clipping, alpha blending, the whole-texture draw path, and a
rectangle drawn over the sprite. It fills the 1,024-command queue with
1,022 sprites (including five glyphs) and two rectangles. It verifies five
instanced draws: differently tinted sprites still share a batch if they
use the same texture. Readback checks layered texture alpha and tint alpha,
colored text, `Я`, `Ё`, `ё`, spacing and newlines. The test also checks rejection
of invalid colors, invalid source regions and truncated PNG/PAM files, and
identical samples from PAM and indexed PNG. The textures survive the resize.
The draw count is a structural test, not a measurement of frame rate. The graphics
workflow is configured to run this with Xvfb, Lavapipe and Vulkan validation.
`--headless-smoke` substitutes a test-only `VK_EXT_headless_surface` adapter: it exercises the same acquire, draw and
present code but does not verify a desktop window or keyboard input. The
headless path was verified locally on SwiftShader. Desktop presentation on
a physical GPU and Windows support have not been verified.

## 3D Model Loading with glTF

The Raylib bridge supports loading 3D models in glTF format (both `.gltf` and `.glb`). This allows you to render 3D scenes with camera control.

### Basic 3D Rendering

```ran
import "std:raylib";

fn main() {
    if !ray_open(800, 600, "3D Scene", 60) {
        return;
    }
    defer ray_close();
    
    // Load a glTF model
    let model = ray_load_model("cube.glb");
    if model == 0 {
        return;
    }
    defer ray_drop_model(model);
    
    // Configure 3D camera
    ray_camera_position(0, 2000, 4000);  // Camera position (millimeters)
    ray_camera_target(0, 0, 0);           // Look at origin
    ray_camera_up(0, 1000, 0);            // Up direction
    ray_camera_fovy(45000);               // 45 degrees (millidegrees)
    
    // Enter 3D rendering mode
    ray_begin_3d(true);  // true = perspective, false = orthographic
    defer ray_end_3d();
    
    // Render loop
    while !ray_should_close() {
        ray_begin(33554431);  // Dark blue background
        ray_draw_model(model, 0, 0, 0);  // Draw at origin
        ray_end();
    }
}
```

### Camera Functions

The 3D camera is configured using separate functions that must be called before `ray_begin_3d`:

- `ray_camera_position(x, y, z)` - Set camera position in millimeters
- `ray_camera_target(x, y, z)` - Set the point the camera looks at
- `ray_camera_up(x, y, z)` - Set the up direction vector
- `ray_camera_fovy(degrees)` - Set vertical field of view in millidegrees (1-180000)

### Model Functions

- `ray_load_model(path)` - Load a glTF/GLB model, returns model ID or 0 on failure
- `ray_draw_model(id, x, y, z)` - Draw model at position (millimeters)
- `ray_drop_model(id)` - Free model resources

### Coordinate System

All 3D coordinates use millimeters (i64 values). The C bridge automatically divides by 1000.0 to convert to Raylib's float-based coordinate system. For example:
- Position `(0, 2000, 4000)` in Ran = `(0.0, 2.0, 4.0)` in Raylib
- This maintains precision while avoiding floating-point in the Ran API
