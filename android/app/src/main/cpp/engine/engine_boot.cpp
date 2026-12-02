// M2: runtime boot test. Starts the SDK's real runtime in "tool mode" (memory, virtual file system, kernel state,
// no GPU) on the phone and loads the installed default.xex. No recompiled game code is needed for this: it
// proves the runtime layer works on Android (memory map, XEX decrypt/decompress, kernel exports resolve).
//
// Returns a text report for the launcher. Called from a background thread (Engine.bootTest in Java).

#include <exception>
#include <filesystem>
#include <string>

#include <rex/kernel/init.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/system/kernel_state.h>
#include <rex/system/user_module.h>
#include <rex/system/xex_module.h>

namespace {

std::string Hex(uint32_t v) {
    char b[16];
    std::snprintf(b, sizeof(b), "%08X", v);
    return b;
}

}  // namespace

std::string DeadpoolBootTest(const std::string& game_dir, const std::string& work_dir) {
    namespace fs = std::filesystem;
    std::string out;
    try {
        std::error_code ec;
        fs::create_directories(work_dir, ec);
        const std::string log_file = (fs::path(work_dir) / "engine.log").string();
        rex::InitLogging(log_file.c_str());
        out += "log: " + log_file + "\n";

        if (!fs::is_regular_file(fs::path(game_dir) / "default.xex", ec)) {
            return out + "FAIL: default.xex not found in " + game_dir + "\n";
        }

        rex::Runtime runtime(game_dir, fs::path(work_dir) / "user", {}, fs::path(work_dir) / "cache");

        rex::RuntimeConfig config;
        config.tool_mode = true;  // no GPU
        config.kernel_init = rex::kernel::InitializeKernel;

        rex::X_STATUS st = runtime.Setup(std::move(config));
        if (XFAILED(st)) {
            return out + "FAIL: runtime setup, status " + Hex(st) + "\n";
        }
        out += "Runtime setup: OK (memory, file system, kernel)\n";
        out += runtime.virtual_membase() ? "Guest memory: mapped\n" : "Guest memory: NOT mapped\n";

        st = runtime.LoadXexImage("game:\\default.xex");
        if (XFAILED(st)) {
            return out + "FAIL: loading default.xex, status " + Hex(st) + "\n";
        }
        auto module = runtime.kernel_state()->GetExecutableModule();
        if (!module) {
            return out + "FAIL: no executable module after load\n";
        }
        out += "default.xex: loaded\n";
        out += "Title ID: " + Hex(module->title_id()) + "\n";
        if (module->xex_module()) {
            out += "Image base: " + Hex(module->xex_module()->base_address()) +
                   ", size: " + Hex(module->xex_module()->image_size()) + "\n";
        }
        out += "Entry point: " + Hex(module->entry_point()) + "\n";
        out += "BOOT TEST: PASS\n";
        runtime.Shutdown();
    } catch (const std::exception& e) {
        out += std::string("FAIL: exception: ") + e.what() + "\n";
    } catch (...) {
        out += "FAIL: unknown exception\n";
    }
    return out;
}
