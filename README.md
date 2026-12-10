# ZMOD Deadpool

An Android port of the Xbox 360 version of *Deadpool* (2013), based on [deadpool-nx](https://github.com/panalexeu/deadpool-nx) (static recompilation with rexglue-sdk, Unreal Engine 3).

> **Status: early and unplayable.** The game runs natively on Android: it boots, plays the intro videos with sound and reaches gameplay, with a controller. It has been tested on one phone so far (Mali-G720 GPU, Android 16). Performance tuning and a widescreen mode are in progress. There are no touch controls yet.

It needs your **legally owned** copy of the game. No game data and no recompiled code are part of this repository, and you build the playable APK yourself from your own copy (see [Building](#building)).

## How it works

The game's own code was converted ahead of time (static recompilation) from the Xbox 360's PowerPC code into 64-bit ARM code, so it runs natively on the phone's CPU. What the game expects around it is provided by the rexglue SDK, built for Android:

- **graphics:** the Xbox 360 GPU's commands and shaders are translated to Vulkan (the SDK's Xenos backend)
- **system functions:** native versions of the Xbox 360 kernel and system calls (files, threads, memory)
- **sound:** XMA audio decoded and played through SDL
- **input:** controllers through SDL

## Launcher

The app starts in a red-and-black launcher:

1. **Browse for ISO**: pick your Deadpool Xbox 360 disc image with the Android file browser.
2. **Install game**: the launcher extracts the game files from the ISO, with a progress bar and a Cancel button. It checks free space first, keeps files that are already installed (so an interrupted install can continue), and checks that `default.xex` is the version the port supports.
3. **Play**: starts the game, full screen in landscape.
4. **Boot test**: a diagnostic. Without the game code it checks that the engine loads your `default.xex`; with it, it runs the game for 30 seconds without graphics.

The game files are installed to `Android/data/com.zmod.deadpool/files/deadpool-extract/`.

### Controller

A controller is required to play. A PS4 controller works over Bluetooth (hold Share + PS to pair it in Android settings) or USB. The launcher can be used with the D-pad or stick and Cross. Touch controls are not in yet.

### If something goes wrong

The game writes its log, crash reports and a per-frame performance log to `Android/data/com.zmod.deadpool/files/engine-work/` (`game.log`, `crash-last.txt`, `stderr.log`, `perf.csv`). After a crash, the launcher shows the report the next time it opens.

## Requirements

- Android 9 or newer, 64-bit ARM, with Vulkan
- Enough free space for the extracted game (the installer tells you if there isn't enough)
- Your own Deadpool (Xbox 360) ISO
- To build the playable APK: a Windows PC with WSL (Ubuntu 24.04) or a Linux PC, about 16 GB of RAM and 30 GB of free disk space

## Building

There are two builds.

**GitHub (no game code).** The `Android shell APK` workflow in `.github/workflows/android-shell.yml` builds the launcher and the engine without any game code, so it is safe in a public repository. It installs the game files and runs the boot test, but it cannot play the game.

**Your own PC (the playable APK).** The game code is generated from your own `default.xex` and compiled into the APK on your machine. In WSL (Ubuntu 24.04) or Linux, with this repo cloned inside WSL's own disk (not under `/mnt/c`):

```
bash tools/android/wsl-setup.sh          # once: build tools and the rexglue codegen tool
mkdir -p deadpool-extract
cp /path/to/your/default.xex deadpool-extract/
bash tools/android/codegen.sh            # converts default.xex to C++ (about 15 minutes)
bash tools/android/wsl-build-apk.sh      # builds the APK (1-2 hours the first time, quicker after)
```

`wsl-build-apk.sh` installs the Android SDK, NDK and Gradle on first use, and copies the result to your Windows Downloads folder as `zmod-deadpool-game.apk`. Copy `default.xex` from the phone after installing the game (`Android/data/com.zmod.deadpool/files/deadpool-extract/default.xex`) or from your own dump.

**Never commit, upload or share** `out/` (the generated code), `deadpool-extract/` (your game files), the build folders or the APK you built: they contain code made from the game. `.gitignore` excludes them; check `git status` before every push.

## Progress

| Milestone | State |
|---|---|
| M1: engine skeleton built with the Android NDK | done |
| M2: runtime layer (memory, files, kernel, XEX loader) | done |
| M3: game code converted to arm64 and running | done |
| M4: Vulkan graphics on Android (Mali) | done: intro videos and gameplay render |
| M5: controls and sound | controller and sound work; no touch controls |
| M6: performance and widescreen | in progress |

See [docs/ANDROID_PORT.md](docs/ANDROID_PORT.md) for details and known issues.

## Credits

- [panalexeu/deadpool-nx](https://github.com/panalexeu/deadpool-nx), the Switch port this is based on
- [singularity-nx](https://github.com/panalexeu/singularity-nx) and [gears2-nx](https://github.com/VasilkovND/gears2-nx), the Unreal Engine 3 stack it builds on
- rexglue-sdk, the static recompilation toolkit
- [SDL](https://libsdl.org), used for the window, input and sound

## License

GPL-3.0, as the project it is based on. See `LICENSE` and `THIRD_PARTY_NOTICES.md`.

Not affiliated with or endorsed by Marvel, Activision, High Moon Studios, Microsoft or Sony. *Deadpool* and other names are trademarks of their owners and are used only to identify the game this software works with.
