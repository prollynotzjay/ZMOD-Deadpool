# Port audit: what the Android engine needs

Audit of the sources this port is built on. "Verified" means I read the code or ran the command. "Not verified" means it is an inference or needs a test on a real phone. Nothing here has been built for Android yet.

## Headline findings

1. **A Vulkan renderer already exists in the SDK.** The pinned Switch SDK (`nx-mod/rexglue-sdk-nx` at `f961303`, ReXGlue 0.10.0 base) still contains the full Xbox 360 GPU emulation with a Vulkan backend (`src/graphics/vulkan`, about 21,000 lines, plus `src/ui/vulkan`, about 7,000 lines, which already has an Android surface hook). It is switched off for the Switch build (`REXGLUE_USE_VULKAN OFF`). So the first renderer step is to turn on and test existing code, not to write a renderer from scratch.
2. **The Deadpool app does not use that renderer today.** `deadpool_gpu.cpp` (2,968 lines) is a custom graphics system: it reads the game's command ring and draws with deko3d through `rex/x360/deko` (about 7,300 lines in the SDK plus 1,900 added by the patches). That is the part that cannot move to Android as it is.
3. **The 17 patches in this repo apply cleanly** to the pinned SDK commit (verified with `git apply`). They do not touch `src/graphics`, the Vulkan path. Most of the Unreal Engine 3 graphics fixes they carry live in the deko code, so the Vulkan path has not been tested against this game's rendering problems.
4. **The Switch "runtime layer" is mostly a POSIX layer with gaps filled in.** `platform.h` already says the Switch "follows the same pattern as Android": it turns on `REX_PLATFORM_LINUX` and reuses the `_posix` files. The Android equivalents mostly exist; a few things need work (table below).
5. **The full game cannot be built in public GitHub CI.** Code generation needs your own `default.xex`, and the generated code is derived from the game. That build has to run on your own Linux PC (or a private runner).

## How the pieces fit

```
default.xex --(rexglue codegen, on your PC)--> generated C++ --+
                                                               +--> NDK clang --> libdeadpool_engine.so
rexglue-sdk-nx (runtime, kernel, audio, input, Vulkan GPU) ----+            |
app code (switch/src, trimmed for Android) ----------------------------------+
                                                                            v
android/ shell (launcher, ISO install, SDL3 activity) loads the engine and calls its main()
```

The launcher already checks for `libdeadpool_engine.so` and shows "ENGINE: READY" when it is present.

## Runtime layer: Switch versus Android

| Area | Switch build | Android plan | Effort | Status |
|---|---|---|---|---|
| Platform macros | `REX_PLATFORM_SWITCH` (+ LINUX) | `REX_PLATFORM_ANDROID` (+ LINUX) already defined | small | verified |
| Fibers | `fiber_switch.cpp`, hand-written aarch64 assembly (newlib has no ucontext) | Android's libc also lacks `makecontext/swapcontext`, so `fiber_posix.cpp` will not work. Reuse the aarch64 assembly | small | the Android libc gap is from my knowledge, not tested |
| Guest memory | `memory_switch`, `guest_memory_switch`, `mapped_memory_switch` (about 1,260 lines) | `memory_posix.cpp` has Android shared-memory code (API 26+). Needs a test with the 4 GB guest reservation and the mirrored views | medium | not verified |
| Fault handler | `exception_handler_switch.cpp` (802 lines) | `exception_handler_posix.cpp` has a Linux ARM64 branch. Check it on Android | small to medium | branch verified, Android run not |
| Threads | `threading_switch` | `threading_posix.cpp` includes `<rex/main_android.h>`, which **does not exist** in the SDK, so Android does not compile as it stands. Add a small shim | small | verified |
| Window, surface | custom Switch window | `window_sdl`, `windowed_app_main_sdl` (SDL3). The shell already uses SDL3 | medium | not verified |
| Audio | `audio/switch` | `audio/sdl` exists | small | not verified |
| Input | `input/switch` | `input/sdl` exists; PS4 pad through SDL gamepad | small | not verified |
| Sockets | libnx BSD sockets | UE3 opens its network layer even in single player; standard sockets | small | not verified |
| Switch-only extras | apm, clkrst, sys-clk, code blocks, saltynx, perf | Drop. The app code already guards most with `#if defined(__SWITCH__)` | small | verified |
| Game CPU code | codegen passes: traps, memory barriers, spin hints (+ speed passes) | Same arm64 passes apply. Run the first three first, skip the speed passes until it runs | medium | not verified |
| Build system | devkitA64, GCC, C++23, Docker | NDK clang, CMake toolchain, new `android/` CMake | large | C++23 support in the NDK's clang is **not verified** |

## Renderer: two paths

**Path A (recommended first): the SDK's own Xenos + Vulkan backend.** Drop the custom graphics system, so `OnPreSetup` no longer sets `config.graphics`, and let the SDK create its standard one. This has the fewest new parts and gets to a first frame fastest. Costs: it was built for desktop GPUs, so speed on a phone is unknown, and the UE3 fixes that exist only in the deko code are missing.

Verified hard requirements in `vulkan_device.cpp`: `independentBlend`, `fragmentStoresAndAtomics`, `vertexPipelineStoresAndAtomics`. Geometry shaders are optional through a setting. Which phones meet these is **not verified**; the first test is a feature dump on your device.

**Path B: port the custom deko3d renderer to Vulkan.** About 10,000 lines of renderer code plus the DKSH shader pipeline (`tools/switch/shaders`). Keeps the Switch build's game-specific fixes and speed work, but it is a rewrite. Only worth it if Path A is too slow or too broken.

## Ranked work

| # | Milestone | Done when |
|---|---|---|
| M1 (written; first CI run pending) | Engine skeleton: SDK built with the NDK (Vulkan on, deko off), `main_android.h` shim, app trimmed of Switch code, linked into the Gradle shell with no game code | CI builds an APK; the launcher shows "ENGINE: READY" |
| M2 | Runtime layer: fibers, guest memory, fault handler, threads on Android | A test build starts the kernel and creates guest threads, with log output |
| M3 | Codegen for arm64 on your PC and compile the result with the NDK | `libdeadpool_engine.so` links with the game code |
| M4 | Renderer Path A: first frame, Vulkan feature dump | Boot screens draw on the phone |
| M5 | Playable: input, audio, UE3 fixes ported to the Vulkan path, resolution and quality settings | Menu to gameplay without a crash |
| M6 | Performance work, or Path B if A is too slow | Stable frame rate on a target phone |

M1 can be built and checked in public CI. M3 onward needs your game files and runs on your own machine.

## Risks and unknowns

- **Speed.** Nothing says a desktop-style Xenos Vulkan backend reaches playable speed on a phone. The Switch build needed a custom renderer to hold 30 fps at 540p.
- **Shader stutter.** The Switch build precompiles shaders to a library because compiling at run time stalled a core for over 30 seconds. The Vulkan path compiles at run time; expect stutter on first run until a pipeline cache is kept.
- **UE3 rendering fixes.** The 49 Unreal Engine 3 fixes and Deadpool's occlusion and depth-prepass settings (`deadpool.toml`) live in the deko renderer. Expect visual bugs in Path A.
- **Page size.** Not verified: whether guest memory protection assumes 4 KB host pages. Some newer Android devices use 16 KB pages.
- **Memory.** The game needs a large address-space reservation plus real RAM; an 8 GB phone or more is the safe target.
- **Compiler.** The SDK wants clang 18 or newer and the app is built as C++23. Whether the NDK's clang handles all of it is not verified.
- **Codegen.** Generated code size and compile time on a phone-targeted build are unknown. The Switch build needs about 2 GB of RAM per compile job.
- **Licences.** The app is GPL-3.0; the SDK and Xenia-derived code is BSD-3-Clause. Keep the notices.

## Sources read

- [ZMOD-Deadpool](https://github.com/prollynotzjay/ZMOD-Deadpool), at the time of the audit
- [nx-mod/rexglue-sdk-nx](https://github.com/nx-mod/rexglue-sdk-nx), commit `f961303`, with the 17 patches applied
- [rexglue/rexglue-sdk](https://github.com/rexglue/rexglue-sdk) (upstream, newer layout; used for comparison only)
