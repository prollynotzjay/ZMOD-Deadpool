// M2: runtime boot test. Starts the SDK's real runtime in "tool mode" (memory, virtual file system, kernel state,
// no GPU) on the phone and loads the installed default.xex. No recompiled game code is needed for this: it
// proves the runtime layer works on Android (memory map, XEX decrypt/decompress, kernel exports resolve).
//
// Returns a text report for the launcher. Called from a background thread (Engine.bootTest in Java).
//
// Diagnostics, since there is no logcat on the user's side:
//   - engine.log is flushed after every line (the SDK default only flushes warnings, plus once a second, so a
//     crash used to cut off the last second of the log).
//   - A crash handler writes crash.txt (signal, fault address, pc/lr and a backtrace with library offsets) into
//     the work directory, then lets the process die as before. The next boot test shows it in its report.

#include <dlfcn.h>
#include <fcntl.h>
#include <signal.h>
#include <ucontext.h>
#include <unistd.h>
#include <unwind.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include <rex/kernel/init.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>
#include <rex/system/user_module.h>
#include <rex/system/xex_module.h>

namespace {

std::string Hex(uint32_t v) {
    char b[16];
    std::snprintf(b, sizeof(b), "%08X", v);
    return b;
}

// ---------------------------------------------------------------------------------------------------------------
// Crash report

char g_crash_path[1024];
char g_stderr_path[1024];  // Play's stderr, captured to a file: failed asserts print their message there
const int kCrashSignals[] = {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT, SIGTRAP};
struct sigaction g_previous[NSIG];

const char* SignalName(int sig) {
    switch (sig) {
        case SIGSEGV: return "SIGSEGV (bad memory access)";
        case SIGBUS: return "SIGBUS (bad memory access)";
        case SIGILL: return "SIGILL (illegal instruction)";
        case SIGFPE: return "SIGFPE (arithmetic error)";
        case SIGABRT: return "SIGABRT (abort, usually a failed assert)";
        case SIGTRAP: return "SIGTRAP (trap)";
        default: return "signal";
    }
}

void WriteStr(int fd, const char* s) {
    size_t len = std::strlen(s);
    while (len > 0) {
        ssize_t n = write(fd, s, len);
        if (n <= 0) return;
        s += n;
        len -= static_cast<size_t>(n);
    }
}

// One line per address: library + offset (for addr2line on the unstripped .so) and the nearest exported symbol.
void WriteAddr(int fd, const char* label, uintptr_t pc) {
    char line[768];
    Dl_info info{};
    if (pc && dladdr(reinterpret_cast<void*>(pc), &info) && info.dli_fname) {
        const char* lib = std::strrchr(info.dli_fname, '/');
        lib = lib ? lib + 1 : info.dli_fname;
        const uintptr_t off = pc - reinterpret_cast<uintptr_t>(info.dli_fbase);
        if (info.dli_sname) {
            std::snprintf(line, sizeof(line), "%s%s+0x%zx  %s+0x%zx\n", label, lib, static_cast<size_t>(off),
                          info.dli_sname, static_cast<size_t>(pc - reinterpret_cast<uintptr_t>(info.dli_saddr)));
        } else {
            std::snprintf(line, sizeof(line), "%s%s+0x%zx\n", label, lib, static_cast<size_t>(off));
        }
    } else {
        std::snprintf(line, sizeof(line), "%s0x%zx (unknown)\n", label, static_cast<size_t>(pc));
    }
    WriteStr(fd, line);
}

struct BacktraceState {
    int fd;
    int frames;
};

_Unwind_Reason_Code BacktraceFrame(_Unwind_Context* ctx, void* arg) {
    auto* state = static_cast<BacktraceState*>(arg);
    const uintptr_t pc = _Unwind_GetIP(ctx);
    if (pc) {
        char label[16];
        std::snprintf(label, sizeof(label), "  #%02d ", state->frames);
        WriteAddr(state->fd, label, pc);
    }
    return ++state->frames >= 64 ? _URC_END_OF_STACK : _URC_NO_REASON;
}

// Describes a host fault address that falls inside the guest (Xbox 360) memory: which guest address it is, which
// heap holds it, and what that heap thinks the page is (free / reserved / committed, protection).
void WriteGuestInfo(int fd, uintptr_t host_addr) {
    auto* ks = rex::system::kernel_state();
    rex::memory::Memory* memory = ks ? ks->memory() : nullptr;
    if (!memory) return;
    char line[256];
    const auto vbase = reinterpret_cast<uintptr_t>(memory->virtual_membase());
    const auto pbase = reinterpret_cast<uintptr_t>(memory->physical_membase());
    uint32_t guest = 0;
    if (host_addr >= vbase && host_addr - vbase < 0x100000000ull) {
        guest = static_cast<uint32_t>(host_addr - vbase);
        std::snprintf(line, sizeof(line), "guest virtual address: %08X\n", guest);
    } else if (pbase && host_addr >= pbase && host_addr - pbase < 0x20000000ull) {
        std::snprintf(line, sizeof(line), "guest physical address: %08X (physical view, not a virtual address)\n",
                      static_cast<uint32_t>(host_addr - pbase));
        WriteStr(fd, line);
        return;
    } else {
        WriteStr(fd, "fault address is outside guest memory\n");
        return;
    }
    WriteStr(fd, line);
    rex::memory::BaseHeap* heap = memory->LookupHeap(guest);
    if (!heap) {
        WriteStr(fd, "heap: none (address is in no guest heap)\n");
        return;
    }
    std::snprintf(line, sizeof(line), "heap: base %08X, page size %u, host offset %u, %s\n", heap->heap_base(),
                  heap->page_size(), heap->host_address_offset(),
                  heap->heap_type() == rex::memory::HeapType::kGuestPhysical ? "physical" : "virtual");
    WriteStr(fd, line);
    rex::memory::HeapAllocationInfo region{};
    if (heap->QueryRegionInfo(guest & ~(heap->page_size() - 1), &region)) {
        std::snprintf(line, sizeof(line),
                      "region: base %08X size %08X, allocation %08X size %08X, state %X (1000 commit, 2000 "
                      "reserve), protect %X, allocation protect %X\n",
                      region.base_address, region.region_size, region.allocation_base, region.allocation_size,
                      region.state, region.protect, region.allocation_protect);
        WriteStr(fd, line);
    }
}

void WriteCrashReport(int sig, siginfo_t* info, void* ucontext, const char* note) {
    const int fd = open(g_crash_path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0) return;
    char line[256];
    std::snprintf(line, sizeof(line), "%s, code %d, fault address 0x%zx, thread %d\n", SignalName(sig),
                  info ? info->si_code : 0,
                  static_cast<size_t>(info ? reinterpret_cast<uintptr_t>(info->si_addr) : 0),
                  static_cast<int>(gettid()));
    WriteStr(fd, line);
    if (note) WriteStr(fd, note);
#if defined(__aarch64__)
    if (ucontext) {
        const auto* uc = static_cast<const ucontext_t*>(ucontext);
        WriteAddr(fd, "pc: ", static_cast<uintptr_t>(uc->uc_mcontext.pc));
        WriteAddr(fd, "lr: ", static_cast<uintptr_t>(uc->uc_mcontext.regs[30]));
    }
#endif
    if ((sig == SIGSEGV || sig == SIGBUS) && info) {
        WriteGuestInfo(fd, reinterpret_cast<uintptr_t>(info->si_addr));
    }
    WriteStr(fd, "backtrace:\n");
    BacktraceState state{fd, 0};
    _Unwind_Backtrace(BacktraceFrame, &state);
    if (g_stderr_path[0]) {
        // The last 3 KB of stderr: a failed assert's message (file, line, expression) ends up there.
        const int err = open(g_stderr_path, O_RDONLY | O_CLOEXEC);
        if (err >= 0) {
            const off_t size = lseek(err, 0, SEEK_END);
            if (size > 0) {
                WriteStr(fd, "stderr (last lines):\n");
                lseek(err, size > 3072 ? size - 3072 : 0, SEEK_SET);
                char buf[1024];
                ssize_t n;
                while ((n = read(err, buf, sizeof(buf))) > 0) write(fd, buf, static_cast<size_t>(n));
            }
            close(err);
        }
    }
    close(fd);
}

// Calls the handler that was installed before ours with the real fault details. False if there was none (the
// default action, which would kill the process).
bool CallPreviousHandler(int sig, siginfo_t* info, void* ucontext) {
    const struct sigaction& prev = g_previous[sig];
    if (prev.sa_flags & SA_SIGINFO) {
        if (!prev.sa_sigaction) return false;
        prev.sa_sigaction(sig, info, ucontext);
        return true;
    }
    if (prev.sa_handler == SIG_DFL || prev.sa_handler == SIG_IGN) return false;
    prev.sa_handler(sig);
    return true;
}

bool HandlerIsNowDefault(int sig) {
    struct sigaction cur{};
    sigaction(sig, nullptr, &cur);
    return !(cur.sa_flags & SA_SIGINFO) && cur.sa_handler == SIG_DFL;
}

thread_local uintptr_t t_fault_pc = 0;
thread_local uintptr_t t_fault_addr = 0;
thread_local int t_fault_repeats = 0;
constexpr int kFaultRepeatLimit = 16;

// Memory faults are normal here: the SDK protects guest memory pages to notice writes (GPU texture and buffer
// watches, GPU registers) and its handler fixes them up. So for those, ours only watches: it passes every fault
// on, untouched, to the SDK's handler. A fault is fatal when the SDK's handler gives up: it either resets the
// signal to the default (its SEH handler does) or returns without fixing anything, so the same instruction
// faults on the same address again and again. That used to loop forever: a frozen game. Now it is reported and
// the process ends. Other signals (abort, illegal instruction...) are reported straight away.
void CrashHandler(int sig, siginfo_t* info, void* ucontext) {
    const bool memory_fault = (sig == SIGSEGV || sig == SIGBUS) && info && info->si_code > 0;
    const char* note = nullptr;
    if (memory_fault) {
        uintptr_t pc = 0;
#if defined(__aarch64__)
        if (ucontext) pc = static_cast<uintptr_t>(static_cast<const ucontext_t*>(ucontext)->uc_mcontext.pc);
#endif
        const auto addr = reinterpret_cast<uintptr_t>(info->si_addr);
        if (pc == t_fault_pc && addr == t_fault_addr) {
            ++t_fault_repeats;
        } else {
            t_fault_pc = pc;
            t_fault_addr = addr;
            t_fault_repeats = 0;
        }
        if (t_fault_repeats < kFaultRepeatLimit) {
            if (CallPreviousHandler(sig, info, ucontext) && !HandlerIsNowDefault(sig)) {
                return;  // handled (or to be retried once more)
            }
            note = "The SDK's fault handler gave up on this fault.\n";
        } else {
            note = "The same instruction faulted on the same address 16 times: no handler fixes it (this used to "
                   "freeze the game).\n";
        }
    }
    WriteCrashReport(sig, info, ucontext, note);
    // Die with the default action: a memory fault re-faults on return, anything else is raised again.
    struct sigaction dfl{};
    dfl.sa_handler = SIG_DFL;
    sigemptyset(&dfl.sa_mask);
    sigaction(sig, &dfl, nullptr);
    if (!memory_fault) raise(sig);
}

// Installed before the runtime starts and again after Runtime::Setup, because the SDK installs its own SEH
// handler for SIGSEGV/SIGBUS/SIGILL/SIGFPE there. Ours runs first and then passes the signal on to it.
void InstallCrashHandler() {
    struct sigaction sa{};
    sa.sa_sigaction = CrashHandler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
    for (int sig : kCrashSignals) {
        struct sigaction old{};
        if (sigaction(sig, &sa, &old) == 0 && old.sa_sigaction != CrashHandler) {
            g_previous[sig] = old;
        }
    }
}

std::string ReadFile(const std::filesystem::path& p) {
    std::ifstream f(p);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

}  // namespace

// For Play (engine_play.cpp): the same crash report, written to <work_dir>/crash.txt. The launcher shows it the
// next time it opens.
void DeadpoolCrashReportBegin(const std::string& work_dir) {
    std::snprintf(g_crash_path, sizeof(g_crash_path), "%s",
                  (std::filesystem::path(work_dir) / "crash.txt").c_str());
    // Android sends a native app's stderr nowhere. Failed asserts (the SDK's rex_assert_fail, and bionic's
    // assert() which also copies its message to stderr) print there: keep it in <work_dir>/stderr.log.
    std::snprintf(g_stderr_path, sizeof(g_stderr_path), "%s",
                  (std::filesystem::path(work_dir) / "stderr.log").c_str());
    const int err = open(g_stderr_path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (err >= 0) {
        dup2(err, STDERR_FILENO);
        close(err);
        setvbuf(stderr, nullptr, _IONBF, 0);
    } else {
        g_stderr_path[0] = 0;
    }
    InstallCrashHandler();
}

// Again after the runtime is set up: the SDK installs its own handler for SIGSEGV and friends there.
void DeadpoolCrashReportReinstall() {
    InstallCrashHandler();
}

std::string DeadpoolBootTest(const std::string& game_dir, const std::string& work_dir) {
    namespace fs = std::filesystem;
    std::string out;
    try {
        std::error_code ec;
        fs::create_directories(work_dir, ec);

        // A crash report from the last attempt goes at the top of this report, then moves aside.
        const fs::path crash_file = fs::path(work_dir) / "crash.txt";
        if (fs::is_regular_file(crash_file, ec)) {
            out += "PREVIOUS BOOT TEST CRASHED:\n" + ReadFile(crash_file) + "(saved as crash-last.txt)\n\n";
            fs::rename(crash_file, fs::path(work_dir) / "crash-last.txt", ec);
        }
        std::snprintf(g_crash_path, sizeof(g_crash_path), "%s", crash_file.c_str());
        InstallCrashHandler();

        const std::string log_file = (fs::path(work_dir) / "engine.log").string();
        rex::LogConfig log_config;
        log_config.log_file = log_file.c_str();
        log_config.default_level = spdlog::level::debug;
        log_config.flush_level = spdlog::level::trace;  // every line reaches the file before a crash can eat it
        rex::InitLogging(log_config);
        out += "log: " + log_file + "\n";

        if (!fs::is_regular_file(fs::path(game_dir) / "default.xex", ec)) {
            return out + "FAIL: default.xex not found in " + game_dir + "\n";
        }

        REXLOG_INFO("boot test: creating runtime");
        rex::Runtime runtime(game_dir, fs::path(work_dir) / "user", {}, fs::path(work_dir) / "cache");

        rex::RuntimeConfig config;
        config.tool_mode = true;  // no GPU
        config.kernel_init = rex::kernel::InitializeKernel;

        REXLOG_INFO("boot test: runtime setup");
        rex::X_STATUS st = runtime.Setup(std::move(config));
        InstallCrashHandler();  // again, on top of the SDK's SEH handler
        if (XFAILED(st)) {
            return out + "FAIL: runtime setup, status " + Hex(st) + "\n";
        }
        out += "Runtime setup: OK (memory, file system, kernel)\n";
        out += runtime.virtual_membase() ? "Guest memory: mapped\n" : "Guest memory: NOT mapped\n";

        REXLOG_INFO("boot test: loading default.xex");
        st = runtime.LoadXexImage("game:\\default.xex");
        if (XFAILED(st)) {
            return out + "FAIL: loading default.xex, status " + Hex(st) + "\n";
        }
        REXLOG_INFO("boot test: default.xex loaded");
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
        REXLOG_INFO("boot test: PASS, shutting the runtime down");
        module.reset();
        runtime.Shutdown();
        REXLOG_INFO("boot test: runtime shut down");
    } catch (const std::exception& e) {
        out += std::string("FAIL: exception: ") + e.what() + "\n";
    } catch (...) {
        out += "FAIL: unknown exception\n";
    }
    return out;
}

#if defined(DEADPOOL_HAVE_GAME)
// ---------------------------------------------------------------------------------------------------------------
// M3: game boot test. Runs the recompiled game (linked from tools/android/codegen.sh's output) from its entry point,
// still without graphics, input or audio, for a fixed time, and reports how far it got. The game keeps running in
// the background afterwards (there is no clean way to stop it yet): close the app before trying again.

#include <rex/image_info.h>
#include <rex/kernel/crt/heap.h>
#include <rex/input/input_system.h>
#include <rex/system/xthread.h>

#include <deque>

extern const rex::PPCImageInfo PPCImageConfig;  // generated deadpool_init.cpp

namespace {

std::string LogTail(const std::filesystem::path& file, size_t lines) {
    std::ifstream f(file);
    std::deque<std::string> tail;
    for (std::string line; std::getline(f, line);) {
        // "[2026-12-02 22:43:42.912] [info] [sys] [t11340] text" -> "[info] [sys] text": fits the phone's screen.
        if (line.size() > 26 && line[0] == '[') line.erase(0, 26);
        tail.push_back(std::move(line));
        if (tail.size() > lines) tail.pop_front();
    }
    std::string out;
    for (auto& l : tail) out += l + "\n";
    return out;
}

rex::Runtime* g_game_runtime = nullptr;  // never freed: the game's threads keep using it

}  // namespace

std::string DeadpoolGameBoot(const std::string& game_dir, const std::string& work_dir, int seconds) {
    namespace fs = std::filesystem;
    std::string out;
    if (g_game_runtime) {
        return "The game already ran in this session. Close the app (swipe it away) and open it again.\n";
    }
    std::error_code ec;
    fs::create_directories(work_dir, ec);

    const fs::path crash_file = fs::path(work_dir) / "crash.txt";
    if (fs::is_regular_file(crash_file, ec)) {
        out += "PREVIOUS RUN CRASHED:\n" + ReadFile(crash_file) + "(saved as crash-last.txt)\n\n";
        fs::rename(crash_file, fs::path(work_dir) / "crash-last.txt", ec);
    }
    std::snprintf(g_crash_path, sizeof(g_crash_path), "%s", crash_file.c_str());
    InstallCrashHandler();

    const fs::path log_path = fs::path(work_dir) / "engine.log";
    const std::string log_file = log_path.string();
    rex::LogConfig log_config;
    log_config.log_file = log_file.c_str();
    log_config.default_level = spdlog::level::debug;
    log_config.flush_level = spdlog::level::trace;
    rex::InitLogging(log_config);

    auto fail = [&](const std::string& why) {
        REXLOG_ERROR("game boot: {}", why);
        return out + "FAIL: " + why + "\n\nlast log lines:\n" + LogTail(log_path, 12);
    };

    if (!fs::is_regular_file(fs::path(game_dir) / "default.xex", ec)) {
        return fail("default.xex not found in " + game_dir);
    }

    REXLOG_INFO("game boot: creating runtime");
    g_game_runtime = new rex::Runtime(game_dir, fs::path(work_dir) / "user", {}, fs::path(work_dir) / "cache");
    rex::RuntimeConfig config;
    config.kernel_init = rex::kernel::InitializeKernel;  // no graphics or audio in this test
    // An input system with no controllers: the game polls input (XamInputGetState), and with no input system
    // at all that crashed (the previous crash report).
    config.input_factory = [](bool) -> std::unique_ptr<rex::system::IInputSystem> {
        return rex::input::CreateDefaultInputSystem(true);
    };

    rex::X_STATUS st = g_game_runtime->Setup(PPCImageConfig, std::move(config));
    InstallCrashHandler();
    if (XFAILED(st)) return fail("runtime setup with the game code, status " + Hex(st));
    out += "Runtime with game code: OK\n";
    if (PPCImageConfig.register_modules) PPCImageConfig.register_modules(g_game_runtime->kernel_state());

    st = g_game_runtime->LoadXexImage("game:\\default.xex");
    if (XFAILED(st)) return fail("loading default.xex, status " + Hex(st));
    if (PPCImageConfig.rexcrt_heap &&
        !rex::kernel::crt::InitHeap(REXCVAR_GET(rexcrt_heap_size_mb), g_game_runtime->memory())) {
        return fail("C runtime heap");
    }

    auto main_thread = g_game_runtime->PrepareModuleLaunch();
    if (!main_thread) return fail("could not create the game's main thread");
    REXLOG_INFO("game boot: starting the game's main thread");
    main_thread->Resume();

    // Wait (100 ns units, negative = relative) until the main thread ends or the time is up.
    uint64_t timeout = static_cast<uint64_t>(-int64_t(seconds) * 10'000'000);
    st = main_thread->Wait(0, 0, 0, &timeout);
    const bool still_running = (st == rex::X_STATUS(0x00000102));  // X_STATUS_TIMEOUT
    REXLOG_INFO("game boot: after {} s the main thread is {}", seconds, still_running ? "still running" : "done");

    out += "Game started at its entry point.\n";
    if (still_running) {
        out += "After " + std::to_string(seconds) + " s: still running, no crash.\n";
        out += "GAME BOOT TEST: PASS\n";
    } else {
        out += "The game's main thread ended within " + std::to_string(seconds) + " s (status " + Hex(st) + ").\n";
        out += "GAME BOOT TEST: ENDED EARLY\n";
    }
    out += "Close the app before running it again.\n\nlast log lines:\n" + LogTail(log_path, 20);
    main_thread.release();  // keep it alive with the runtime
    return out;
}
#endif
