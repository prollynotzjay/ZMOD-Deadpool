# Android port: status and plan

## Where this stands

This repo started as a fork of [deadpool-nx](https://github.com/panalexeu/deadpool-nx), a Switch port that draws with deko3d. The game itself does **not** run on Android yet.

What exists now is **phase 0**, an Android app shell in `android/`:

- a launcher: browse for your ISO, install the game files from it, then play
- a test screen (SDL3) that shows the game-file status and gamepad input, labelled for a PS4 controller
- builds in GitHub Actions (`.github/workflows/android-shell.yml`)
- **M1, the engine skeleton**: `libdeadpool_engine.so`, built with the NDK and loaded by the launcher, which shows `ENGINE: READY` plus device checks (Android version, memory page size, a 4 GiB address reservation, and, when the SDK links, a fiber switch test). It contains no game code.

Status: M1 is done and verified on a device (engine READY, SDK core linked, fiber switch test PASS). M2 (runtime layer): the whole SDK builds with the NDK (probe: 0 errors); the APK now links it and the launcher has a **Runtime boot test** button (starts the runtime without graphics and loads default.xex).

## Test phase 0

1. Push these files, open the Actions tab, run "Android shell APK", download the `zmod-deadpool-shell-debug-apk` artifact.
2. Install the APK (it is debug-signed; allow installs from your file manager or use `adb install`).
3. Open the app. In the launcher, tap **Browse for ISO**, pick your Deadpool Xbox 360 ISO, then tap **Install game**. Wait for the progress bar to finish; it shows "GAME FILES: INSTALLED" when done.
4. Optional: pair a PS4 controller in Android Bluetooth settings (hold Share + PS until the light bar flashes), or connect it by USB. The launcher works with the D-pad and Cross.
4b. The launcher's engine line should read `ENGINE: READY`. Its second line says `SDK core: linked` (the ReXGlue core library built with the NDK) or `not linked (stub engine)` (the SDK step failed in CI; download the `build-logs` artifact and send me `sdk-build.log`). `NOT LOADED` means the library failed to load; the message under it says why.
5. Tap **Play**. For now this opens the test screen. Pass: it shows `default.xex: FOUND`, `TransGame/: FOUND`, and (with a controller) the controller name, pressed buttons and moving sticks.

If the build fails, the first things to check are the SDL tag (`SDL_TAG` in the workflow), the NDK version, and the Gradle/AGP pairing in `android/build.gradle.kts`.

## What is still missing for the real game

1. **Android runtime layer.** The Switch build relies on Switch services for memory, threads, files, audio and input. Each needs an Android equivalent (large memory reservation, threads, SDL audio and input).
2. **A Vulkan renderer.** The SDK this port is built on already contains a Vulkan Xenos backend; the Deadpool app just doesn't use it (it uses its own deko3d renderer). The first step is to turn that backend on for Android, not to write one. See [PORT_AUDIT.md](PORT_AUDIT.md) for the details and the two options.
3. **Shaders.** The Switch pipeline converts shaders to DKSH. The Vulkan path compiles to SPIR-V at run time, so a saved pipeline cache will be needed to avoid stutter.
4. **ARM-specific fixes** already done for the Switch (memory barriers, NEON) should carry over, but this is unverified.
5. **Performance.** The Switch build is CPU-bound in fights at 30 fps and 540p. Phones will need testing.

## Why the full build can't run in a public repo

Codegen needs your own `default.xex`, and the generated code and shaders are derived from the game. They must never be pushed to a public repo or published as release files. A public CI run can only build the shell above.

A full CI build would have to run in a private repo or a private runner that fetches the game from private storage. Locally, the steps are the ones in the README (`tools/setup.sh`, then `tools/switch/codegen.sh`, with the Android toolchain in place of the Switch one).

## M2 probe

The runtime layer needs the SDK's filesystem, kernel, system, UI, audio (FFmpeg), input and Vulkan code built for Android, which the SDK does not support yet. To list every problem in one go: Actions -> Android shell APK -> Run workflow -> tick **probe**. Download the `probe-logs` artifact (`probe-errors.txt` first).

After installing the game, tap **4 Runtime boot test**. A pass shows the title ID (415608EC), the image base, the entry point and `BOOT TEST: PASS`. A failure shows the reason; the full log is in `Android/data/com.zmod.deadpool/files/engine-work/engine.log`.
