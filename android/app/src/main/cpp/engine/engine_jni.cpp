// Engine skeleton (M1): a JNI entry that runs a few device checks and returns them as text.
// The launcher shows the result under "ENGINE: READY".
//
// Checks that need nothing from the SDK:
//   - the memory page size (4 KB or 16 KB; the guest runtime assumes 4 KB pages, not verified)
//   - whether a 4 GiB address-space reservation works (the game's memory is mapped inside one)
// With the SDK linked (DEADPOOL_HAVE_SDK):
//   - a fiber switch through the SDK's own fiber backend

#include <jni.h>

#include <android/api-level.h>
#include <sys/mman.h>
#include <unistd.h>

#include <cstdio>
#include <string>

#if defined(DEADPOOL_HAVE_SDK)
#include <rex/thread/fiber.h>
#include <rex/version.h>
#endif

namespace {

bool ReserveAddressSpace(size_t bytes) {
    void* p = mmap(nullptr, bytes, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (p == MAP_FAILED) {
        return false;
    }
    munmap(p, bytes);
    return true;
}

#if defined(DEADPOOL_HAVE_SDK)
struct FiberTestState {
    rex::thread::Fiber* main_fiber = nullptr;
    int step = 0;
};

void FiberEntry(void* arg) {
    auto* state = static_cast<FiberTestState*>(arg);
    state->step = 1;
    rex::thread::Fiber::SwitchTo(state->main_fiber);  // never returns here
}

// Switch to a second fiber and back.
bool FiberSwitchTest() {
    FiberTestState state;
    state.main_fiber = rex::thread::Fiber::ConvertCurrentThread();
    if (!state.main_fiber) {
        return false;
    }
    rex::thread::Fiber* f = rex::thread::Fiber::Create(256 * 1024, &FiberEntry, &state);
    if (!f) {
        return false;
    }
    rex::thread::Fiber::SwitchTo(f);
    const bool ok = state.step == 1;
    f->Destroy();
    return ok;
}
#endif

std::string BuildInfo() {
    char line[160];
    std::string out;

    const long page = sysconf(_SC_PAGESIZE);
    std::snprintf(line, sizeof(line), "Android API %d, page size %ld bytes%s\n",
                  android_get_device_api_level(), page, page == 4096 ? "" : "  (NOT 4 KB)");
    out += line;

    out += ReserveAddressSpace(4ull << 30) ? "4 GiB address reservation: OK\n"
                                           : "4 GiB address reservation: FAILED\n";

#if defined(DEADPOOL_HAVE_SDK)
    std::snprintf(line, sizeof(line), "SDK core: linked (ReXGlue %s)\n", REXGLUE_VERSION_NUMERIC);
    out += line;
    out += FiberSwitchTest() ? "Fiber switch test: PASS\n" : "Fiber switch test: FAIL\n";
#if defined(DEADPOOL_HAVE_GAME)
    out += "Game code: included\n";
#else
    out += "Game code: not included\n";
#endif
#else
    out += "SDK core: not linked (stub engine)\n";
#endif
    return out;
}

}  // namespace

extern "C" JNIEXPORT jstring JNICALL Java_com_zmod_deadpool_Engine_nativeInfo(JNIEnv* env, jclass) {
    const std::string info = BuildInfo();
    return env->NewStringUTF(info.c_str());
}

#if defined(DEADPOOL_HAVE_RUNTIME)
std::string DeadpoolBootTest(const std::string& game_dir, const std::string& work_dir);  // engine_boot.cpp
#endif
#if defined(DEADPOOL_HAVE_GAME)
std::string DeadpoolGameBoot(const std::string& game_dir, const std::string& work_dir, int seconds);  // ditto
#endif

// Runtime boot test (M2): returns a report, starts the SDK runtime without GPU and loads default.xex.
extern "C" JNIEXPORT jstring JNICALL Java_com_zmod_deadpool_Engine_nativeBoot(JNIEnv* env, jclass, jstring gameDir,
                                                                             jstring workDir) {
#if defined(DEADPOOL_HAVE_RUNTIME)
    auto str = [&](jstring j) {
        const char* c = env->GetStringUTFChars(j, nullptr);
        std::string s = c ? c : "";
        if (c) env->ReleaseStringUTFChars(j, c);
        return s;
    };
#if defined(DEADPOOL_HAVE_GAME)
    // With the game code linked, the boot test runs the game itself (M3) for 30 seconds.
    const std::string report = DeadpoolGameBoot(str(gameDir), str(workDir), 30);
#else
    const std::string report = DeadpoolBootTest(str(gameDir), str(workDir));
#endif
    return env->NewStringUTF(report.c_str());
#else
    (void)gameDir;
    (void)workDir;
    return env->NewStringUTF("Runtime not included in this build (SDK core only or stub).\n");
#endif
}
