// M4: Play. Runs Deadpool in a window with the SDK's Vulkan Xenos GPU.
//
// MainActivity (an SDLActivity) loads this library and calls SDL_main here when the build has the game code in
// it. This mirrors the SDK's own desktop entry point (ui/windowed_app_main_sdl.cpp) with an Android app class:
//   - graphics: rexgpu-xenos's Vulkan backend, created directly (no plugin loader on Android)
//   - audio: the SDK's default (SDL)
//   - input: the SDK's default (SDL gamepads)
//   - paths and the log file come from MainActivity as --cvar=value arguments; --zmod_work=<dir> is ours
//   - the crash report (engine_boot.cpp) goes to <work>/crash.txt, and every log line is flushed at once

#include <cstring>
#include <memory>
#include <string>

#include <SDL3/SDL_hints.h>
#include <spdlog/spdlog.h>

#include <rex/cvar.h>
#include <rex/image_info.h>
#include <rex/logging.h>
#include <rex/rex_app.h>
#include <rex/runtime.h>
#include <rex/system/gpu_plugin.h>
#include <rex/ui/windowed_app_context_sdl.h>

extern const rex::PPCImageInfo PPCImageConfig;  // generated deadpool_init.cpp

// rexgpu-xenos (linked): plugin_main.cpp
extern "C" rex::system::IGraphicsSystem* rex_gpu_create(uint32_t abi_version, const rex::system::GpuCreateInfo* info);

void DeadpoolCrashReportBegin(const std::string& work_dir);  // engine_boot.cpp
void DeadpoolCrashReportReinstall();

namespace {

class AndroidDeadpoolApp : public rex::ReXApp {
 public:
    explicit AndroidDeadpoolApp(rex::ui::WindowedAppContext& ctx) : rex::ReXApp(ctx, "deadpool", PPCImageConfig) {}

 protected:
    void OnPreSetup(rex::RuntimeConfig& config) override {
        // Audio: the SDK's default SDL backend (Android's AAudio/OpenSL ES). It must exist: the game registers its
        // sound driver while loading and the SDK does not check for a missing audio system.
        rex::system::GpuCreateInfo info{};
        info.struct_size = sizeof(info);
        info.backend = "vulkan";
        config.graphics.reset(rex_gpu_create(rex::system::kGpuPluginAbiVersion, &info));
        if (config.graphics) {
            REXLOG_INFO("zmod: Vulkan Xenos GPU created");
        } else {
            REXLOG_ERROR("zmod: could not create the Vulkan Xenos GPU");
        }
    }

    void OnPostInitLogging() override {
        // Every line reaches the file before a crash can eat it (the SDK flushes warnings only, once a second).
        spdlog::apply_all([](const std::shared_ptr<spdlog::logger>& l) { l->flush_on(spdlog::level::trace); });
        REXLOG_INFO("zmod: Play, game at {}", game_data_root().string());
    }

    void OnPostSetup() override {
        DeadpoolCrashReportReinstall();
    }

    void OnPostLaunchModule(rex::system::XThread* thread) override {
        (void)thread;
        REXLOG_INFO("zmod: game started");
    }
};

std::string ArgValue(int argc, char* argv[], const char* name) {
    const size_t n = std::strlen(name);
    for (int i = 1; i < argc; ++i) {
        if (std::strncmp(argv[i], name, n) == 0) return argv[i] + n;
    }
    return {};
}

}  // namespace

extern "C" __attribute__((visibility("default"))) int SDL_main(int argc, char* argv[]) {
    const std::string work_dir = ArgValue(argc, argv, "--zmod_work=");
    if (!work_dir.empty()) DeadpoolCrashReportBegin(work_dir);

    // Landscape only, either way up. The SDK's window is resizable, and for a resizable window with no hint
    // SDL lets Android rotate to any orientation, overriding the manifest's sensorLandscape.
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");

    rex::cvar::Init(argc, argv);
    rex::cvar::ApplyEnvironment();
    rex::InitLoggingEarly();

    int result;
    {
        rex::ui::SDLWindowedAppContext app_context;
        if (!app_context.Initialize()) return 1;
        // Through the base class: ReXApp makes OnInitialize private, WindowedApp has it public.
        std::unique_ptr<rex::ui::WindowedApp> app = std::make_unique<AndroidDeadpoolApp>(app_context);
        result = app->OnInitialize() ? app_context.RunMainMessageLoop() : 1;
        app->InvokeOnDestroy();
    }
    return result;
}
