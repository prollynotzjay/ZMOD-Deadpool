// ZMOD Deadpool - Android shell (phase 0).
//
// What this does: opens a fullscreen window, shows whether your game files are
// where the app expects them, and shows live input from a gamepad (built for a
// PS4 controller). It does NOT run the game yet: the recompiled game code and
// the Android renderer are not part of this build.

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <string>

namespace {

struct ButtonName {
    SDL_GamepadButton button;
    const char* name;
};

// Labels follow the PS4 layout.
const ButtonName kButtons[] = {
    {SDL_GAMEPAD_BUTTON_SOUTH, "Cross"},
    {SDL_GAMEPAD_BUTTON_EAST, "Circle"},
    {SDL_GAMEPAD_BUTTON_WEST, "Square"},
    {SDL_GAMEPAD_BUTTON_NORTH, "Triangle"},
    {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, "L1"},
    {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, "R1"},
    {SDL_GAMEPAD_BUTTON_LEFT_STICK, "L3"},
    {SDL_GAMEPAD_BUTTON_RIGHT_STICK, "R3"},
    {SDL_GAMEPAD_BUTTON_BACK, "Share"},
    {SDL_GAMEPAD_BUTTON_START, "Options"},
    {SDL_GAMEPAD_BUTTON_GUIDE, "PS"},
    {SDL_GAMEPAD_BUTTON_TOUCHPAD, "Touchpad"},
    {SDL_GAMEPAD_BUTTON_DPAD_UP, "Up"},
    {SDL_GAMEPAD_BUTTON_DPAD_DOWN, "Down"},
    {SDL_GAMEPAD_BUTTON_DPAD_LEFT, "Left"},
    {SDL_GAMEPAD_BUTTON_DPAD_RIGHT, "Right"},
};

SDL_Gamepad* g_pad = nullptr;

void OpenFirstGamepad() {
    if (g_pad) {
        return;
    }
    int count = 0;
    SDL_JoystickID* ids = SDL_GetGamepads(&count);
    if (!ids) {
        return;
    }
    if (count > 0) {
        g_pad = SDL_OpenGamepad(ids[0]);
        if (g_pad) {
            SDL_Log("Gamepad opened: %s (type %d)", SDL_GetGamepadName(g_pad),
                    static_cast<int>(SDL_GetGamepadType(g_pad)));
        } else {
            SDL_Log("SDL_OpenGamepad failed: %s", SDL_GetError());
        }
    }
    SDL_free(ids);
}

bool PathExists(const std::string& path) {
    SDL_PathInfo info;
    return SDL_GetPathInfo(path.c_str(), &info);
}

float AxisToUnit(Sint16 v) {
    return static_cast<float>(v) / 32768.0f;
}

void DrawStick(SDL_Renderer* r, float cx, float cy, float radius, float x, float y) {
    SDL_FRect box = {cx - radius, cy - radius, radius * 2.0f, radius * 2.0f};
    SDL_SetRenderDrawColor(r, 60, 60, 80, 255);
    SDL_RenderFillRect(r, &box);
    SDL_FRect dot = {cx + x * radius - 4.0f, cy + y * radius - 4.0f, 8.0f, 8.0f};
    SDL_SetRenderDrawColor(r, 255, 200, 40, 255);
    SDL_RenderFillRect(r, &dot);
}

// Draws text, breaking it into lines that fit maxWidth (debug font is 8 units per character).
// Returns the y position for the next line.
float DrawWrapped(SDL_Renderer* r, float x, float y, float maxWidth, float step, const std::string& text) {
    size_t perLine = static_cast<size_t>(maxWidth / 8.0f);
    if (perLine < 8) {
        perLine = 8;
    }
    size_t pos = 0;
    while (pos < text.size()) {
        size_t len = text.size() - pos;
        if (len > perLine) {
            len = perLine;
            size_t brk = text.rfind(' ', pos + len);
            if (brk != std::string::npos && brk > pos) {
                len = brk - pos;
            }
        }
        SDL_RenderDebugText(r, x, y, text.substr(pos, len).c_str());
        y += step;
        pos += len;
        while (pos < text.size() && text[pos] == ' ') {
            ++pos;
        }
    }
    return y;
}

// There is no logcat on the user's side: say on screen why the test screen can't start, instead of closing.
void ShowFailure(const char* what) {
    const std::string msg = std::string(what) + ": " + SDL_GetError();
    SDL_Log("%s", msg.c_str());
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "ZMOD Deadpool test screen", msg.c_str(), nullptr);
}

}  // namespace

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;

    // The launcher is landscape; without this SDL follows the phone's auto-rotate setting.
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        ShowFailure("SDL_Init failed");
        return 1;
    }

    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    if (!SDL_CreateWindowAndRenderer("ZMOD Deadpool", 0, 0, SDL_WINDOW_FULLSCREEN, &window,
                                     &renderer)) {
        ShowFailure("SDL_CreateWindowAndRenderer failed");
        SDL_Quit();
        return 1;
    }
    SDL_SetRenderVSync(renderer, 1);

    // The app can read this folder without any storage permission:
    // /sdcard/Android/data/com.zmod.deadpool/files/
    const char* ext = SDL_GetAndroidExternalStoragePath();
    const std::string baseDir = ext ? ext : "";
    const std::string gameDir = baseDir + "/deadpool-extract";
    SDL_Log("Game folder: %s", gameDir.c_str());

    bool xexFound = false;
    bool transGameFound = false;
    int frame = 0;

    OpenFirstGamepad();

    bool running = true;
    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            switch (e.type) {
                case SDL_EVENT_QUIT:
                    running = false;
                    break;
                case SDL_EVENT_GAMEPAD_ADDED:
                    OpenFirstGamepad();
                    break;
                case SDL_EVENT_GAMEPAD_REMOVED:
                    if (g_pad && e.gdevice.which == SDL_GetGamepadID(g_pad)) {
                        SDL_CloseGamepad(g_pad);
                        g_pad = nullptr;
                        OpenFirstGamepad();
                    }
                    break;
                default:
                    break;
            }
        }

        // Re-check the files about once a second so you can copy them in while the app runs.
        if (frame % 60 == 0 && !baseDir.empty()) {
            xexFound = PathExists(gameDir + "/default.xex");
            transGameFound = PathExists(gameDir + "/TransGame");
        }
        ++frame;

        int outW = 0;
        int outH = 0;
        SDL_GetRenderOutputSize(renderer, &outW, &outH);
        const float scale = SDL_clamp(static_cast<float>(outH) / 400.0f, 1.0f, 6.0f);
        SDL_SetRenderScale(renderer, scale, scale);
        const float w = static_cast<float>(outW) / scale;
        const float h = static_cast<float>(outH) / scale;

        SDL_SetRenderDrawColor(renderer, 16, 16, 24, 255);
        SDL_RenderClear(renderer);

        char line[320];
        float y = 8.0f;
        const float step = 12.0f;

        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
        y = DrawWrapped(renderer, 8.0f, y, w - 16.0f, step,
                        "ZMOD Deadpool - Android test screen (game not included yet)");
        y += step;

        SDL_SetRenderDrawColor(renderer, 170, 170, 190, 255);
        SDL_snprintf(line, sizeof(line), "Game folder: %s", baseDir.empty() ? "(no external storage)" : gameDir.c_str());
        y = DrawWrapped(renderer, 8.0f, y, w - 16.0f, step, line);

        SDL_SetRenderDrawColor(renderer, xexFound ? 80 : 255, xexFound ? 220 : 90, 90, 255);
        SDL_RenderDebugText(renderer, 8.0f, y, xexFound ? "default.xex: FOUND" : "default.xex: MISSING");
        y += step;

        SDL_SetRenderDrawColor(renderer, transGameFound ? 80 : 255, transGameFound ? 220 : 90, 90, 255);
        SDL_RenderDebugText(renderer, 8.0f, y, transGameFound ? "TransGame/: FOUND" : "TransGame/: MISSING");
        y += step * 2.0f;

        if (g_pad) {
            SDL_SetRenderDrawColor(renderer, 80, 220, 90, 255);
            SDL_snprintf(line, sizeof(line), "Controller: %s%s", SDL_GetGamepadName(g_pad),
                         SDL_GetGamepadType(g_pad) == SDL_GAMEPAD_TYPE_PS4 ? " (PS4)" : "");
            SDL_RenderDebugText(renderer, 8.0f, y, line);
            y += step;

            std::string held;
            for (const ButtonName& b : kButtons) {
                if (SDL_GetGamepadButton(g_pad, b.button)) {
                    held += b.name;
                    held += ' ';
                }
            }
            SDL_SetRenderDrawColor(renderer, 255, 200, 40, 255);
            SDL_snprintf(line, sizeof(line), "Held: %s", held.empty() ? "-" : held.c_str());
            SDL_RenderDebugText(renderer, 8.0f, y, line);
            y += step;

            const float lx = AxisToUnit(SDL_GetGamepadAxis(g_pad, SDL_GAMEPAD_AXIS_LEFTX));
            const float ly = AxisToUnit(SDL_GetGamepadAxis(g_pad, SDL_GAMEPAD_AXIS_LEFTY));
            const float rx = AxisToUnit(SDL_GetGamepadAxis(g_pad, SDL_GAMEPAD_AXIS_RIGHTX));
            const float ry = AxisToUnit(SDL_GetGamepadAxis(g_pad, SDL_GAMEPAD_AXIS_RIGHTY));
            const float lt = AxisToUnit(SDL_GetGamepadAxis(g_pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER));
            const float rt = AxisToUnit(SDL_GetGamepadAxis(g_pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER));
            SDL_SetRenderDrawColor(renderer, 170, 170, 190, 255);
            SDL_snprintf(line, sizeof(line), "L2 %.2f   R2 %.2f", lt, rt);
            SDL_RenderDebugText(renderer, 8.0f, y, line);

            DrawStick(renderer, w * 0.30f, h - 60.0f, 40.0f, lx, ly);
            DrawStick(renderer, w * 0.70f, h - 60.0f, 40.0f, rx, ry);
        } else {
            SDL_SetRenderDrawColor(renderer, 255, 90, 90, 255);
            SDL_RenderDebugText(renderer, 8.0f, y, "Controller: none found");
            y += step;
            SDL_SetRenderDrawColor(renderer, 170, 170, 190, 255);
            y = DrawWrapped(renderer, 8.0f, y, w - 16.0f, step,
                            "Pair it in Android Bluetooth settings (hold Share + PS until the light bar flashes), "
                            "or plug it in over USB. It must show as connected in Android first.");

            // Diagnostics: what does SDL see at all?
            int joyCount = 0;
            SDL_JoystickID* joys = SDL_GetJoysticks(&joyCount);
            SDL_snprintf(line, sizeof(line), "Input devices seen by SDL: %d", joys ? joyCount : 0);
            y += step;
            SDL_RenderDebugText(renderer, 8.0f, y, line);
            y += step;
            for (int i = 0; joys && i < joyCount && i < 6; ++i) {
                const char* jn = SDL_GetJoystickNameForID(joys[i]);
                SDL_snprintf(line, sizeof(line), "  %s%s", jn ? jn : "(unnamed)",
                             SDL_IsGamepad(joys[i]) ? "  [usable as gamepad]" : "  [NOT recognised as gamepad]");
                y = DrawWrapped(renderer, 8.0f, y, w - 16.0f, step, line);
            }
            if (joys) {
                SDL_free(joys);
            }
        }

        SDL_RenderPresent(renderer);
    }

    if (g_pad) {
        SDL_CloseGamepad(g_pad);
        g_pad = nullptr;
    }
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
