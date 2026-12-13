# Graphic and physics libraries

The former `ran-raylib` source execution host was removed with the VM.
`examples/capsule_shooter.rn`, `examples/snake_3d.rn`, and the other games
remain as reference sources for a future native host; they are not currently
runnable through `singularity run` or the console Android APK.

The [Cloudline game](../games/cloudline) has a separate native Raylib adapter.

The independent C GUI library [`cgui`](../cgui), vendored Raylib sources, and
Box2D/Box3D bridge are retained. Build the cgui and physics libraries with:

```sh
cmake -S desktop -B build/native-libraries -DCMAKE_BUILD_TYPE=Release
cmake --build build/native-libraries --parallel
```

The build does not need `libran`, Rust, or a bytecode interpreter.
