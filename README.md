# ZMOD Deadpool

An Android port of the Xbox 360 version of *Deadpool* (2013), based on [deadpool-nx](https://github.com/panalexeu/deadpool-nx) (static recompilation with rexglue-sdk, Unreal Engine 3).

> **Status: work in progress. The game does not run on Android yet.**
> The launcher and the ISO installer work. The Android game engine (runtime layer, Vulkan renderer, shaders) is still being built, so **Play** currently opens a test screen that shows your game-file status and live controller input.

It needs your **legally owned** copy of the game. No game data and no recompiled code are part of this repository.

## Launcher

The app starts in a red-and-black launcher with three steps:

1. **Browse for ISO** — pick your Deadpool Xbox 360 disc image with the Android file browser.
2. **Install game** — the launcher reads the ISO and extracts the game files, with a progress bar and a Cancel button. It checks free space first, keeps files that are already installed (so an interrupted install can continue), and checks that `default.xex` is the version the port supports.
3. **Play** — starts the game once it is installed.

The game files are installed to `Android/data/com.zmod.deadpool/files/deadpool-extract/`.

### Controller

A controller is optional. A PS4 controller works over Bluetooth (hold Share + PS to pair it in Android settings) or USB. The launcher can be used with the D-pad or stick to move and Cross to press. Touch controls are not in yet.

## Requirements

- Android 9 or newer, 64-bit ARM
- Enough free space for the extracted game (the installer tells you if there isn't enough)
- Your own Deadpool (Xbox 360) ISO

## Building the app

The `Android shell APK` workflow in `.github/workflows/android-shell.yml` builds a debug APK on GitHub. It contains no game data and no recompiled game code, so it is safe to run in a public repository.

The recompiled game code is generated from your own `default.xex` and must never be committed or published. See [docs/ANDROID_PORT.md](docs/ANDROID_PORT.md) for the plan and what is still missing.

## Credits

- [panalexeu/deadpool-nx](https://github.com/panalexeu/deadpool-nx), the Switch port this is based on
- [singularity-nx](https://github.com/panalexeu/singularity-nx) and [gears2-nx](https://github.com/VasilkovND/gears2-nx), the Unreal Engine 3 stack it builds on
- rexglue-sdk, the static recompilation toolkit
- [SDL](https://libsdl.org), used for the window and input

## License

GPL-3.0, as the project it is based on. See `LICENSE` and `THIRD_PARTY_NOTICES.md`.

Not affiliated with or endorsed by Marvel, Activision, High Moon Studios, Microsoft or Sony. *Deadpool* and other names are trademarks of their owners and are used only to identify the game this software works with.
