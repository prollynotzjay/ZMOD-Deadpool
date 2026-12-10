# Android port: status and notes

## Where this stands

The game runs on Android: it boots, plays the intro videos with sound and reaches gameplay with a controller. Tested on one phone so far: Mali-G720 MC7 (Arm driver r49p1), Android 16 (API 36), 4 KB pages.

| Milestone | State |
|---|---|
| M1: engine skeleton (`libdeadpool_engine.so`) built with the NDK | done |
| M2: runtime layer: the whole SDK builds for Android (patches 0001-0007), `default.xex` loads | done |
| M3: codegen to arm64 on your own PC (`tools/android/codegen.sh`), game code linked into the APK | done |
| M4: Vulkan Xenos graphics on Android (`engine_play.cpp`, patch 0008) | done |
| M5: controller (SDL) and sound (SDL, XMA via FFmpeg) | done; no touch controls |
| M6: performance and widescreen | in progress |

## How the APK is put together

- `android/app/src/main/cpp/engine/`: `libdeadpool_engine.so`. `engine_jni.cpp` is the launcher's device checks, `engine_boot.cpp` the boot tests and the crash reporter, `engine_play.cpp` Play: the SDK's `ReXApp` with the Vulkan Xenos GPU (`rexgpu-xenos`, created directly: the SDK's plugin loader looks next to an executable, which an Android app does not have).
- `android/engine/sdk-patches/`: Android patches on top of the pinned rexglue-sdk-nx and its 17 Switch patches, applied by `android/engine/ci/prepare_sdk.sh`.
- `MainActivity.java` (an `SDLActivity`) runs `SDL_main` from the engine when the build has game code, and the old SDL test screen (`libmain.so`) when it doesn't. It passes the paths and the settings below as `--cvar=value` arguments.

## Android-specific settings (MainActivity.java)

| Setting | Why |
|---|---|
| `vulkan_require_geometry_shader=false`, `vulkan_require_fill_mode_non_solid=false` | Mali lacks these; the SDK has fallbacks |
| `async_shader_compilation=false` | frames using a shader still compiling were skipped, which made the intro videos flicker |
| `occlusion_query_enable=false` | the SDK ends an occlusion query in a different command buffer than it began it in; desktop drivers allow it, Mali's crashes in `vkCmdEndQuery` |
| `zmod_screen_aspect` | the screen's shape, for the widescreen mode (`tools/android/patch_scene_android.py`) |
| `perf_log_csv` | per-frame performance log in `engine-work/perf.csv` |

## Known issues and notes

- `vertexPipelineStoresAndAtomics` is missing on Mali (patch 0008 makes it optional): draws whose vertex shader exports memory are skipped.
- The playable APK is a release build: in a debug build the SDK's debug-only asserts abort the game (a vertex fetch stride check in the shader analyser).
- Widescreen renders the 3D view at the screen's aspect ratio (capped at 21:9); whether the game's HUD and menus place themselves correctly is still being checked. `zmod_widescreen=false` turns it off; `zmod_scene_height=540` renders at 540p for speed.
- Not done yet: touch controls, the Switch build's code speed-ups (leaf prologue, stack access, inlining, registers in locals), a saved pipeline cache, and a native renderer (porting deko3d's to Vulkan).

## Why the playable build can't run in a public repo

Codegen needs your own `default.xex`, and the generated code is derived from the game. It must never be pushed to a public repo or published. The public CI builds only the launcher and engine; the playable APK is built locally (see the README).

## Diagnostics

On the phone, `Android/data/com.zmod.deadpool/files/engine-work/` holds `game.log` (Play), `engine.log` (boot tests), `crash-last.txt` (the last crash: signal, guest memory info, backtrace with library offsets, the end of stderr), `stderr.log` and `perf.csv`. To decode a backtrace, send the matching unstripped library from `android/app/build/intermediates/cxx/.../obj/arm64-v8a/`.
