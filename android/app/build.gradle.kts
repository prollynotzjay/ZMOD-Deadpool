plugins {
    id("com.android.application")
}

// SDL3 source tree. CI clones it to android/third_party/SDL.
// Locally: git clone --depth 1 --branch release-3.2.0 https://github.com/libsdl-org/SDL.git android/third_party/SDL
// or pass -Psdl3.dir=/path/to/SDL
val sdlDir: String = (findProperty("sdl3.dir") as String?) ?: "${rootDir}/third_party/SDL"

// Optional: a patched rexglue-sdk-nx tree (android/engine/ci/prepare_sdk.sh makes one). When given, the
// engine links the SDK's core library; without it the engine is a stub. Pass with -Prexsdk.dir=<path>.
val rexSdkDir: String? = findProperty("rexsdk.dir") as String?
// -Pdeadpool.full=true: build the whole SDK (runtime layer, M2) and use the SDK's SDL3 (pass -Psdl3.dir too).
// It needs CMake 3.25+: -Pcmake.version=3.31.6 (CI installs it).
val fullSdk: Boolean = (findProperty("deadpool.full") as String?) == "true"
val cmakeVersion: String = (findProperty("cmake.version") as String?) ?: "3.22.1"
// -Pdeadpool.codegen=<out/codegen-android>: link the recompiled game (M3). Local builds only
// (tools/android/wsl-build-apk.sh): the code is made from your own default.xex, never build it in CI.
val codegenDir: String? = findProperty("deadpool.codegen") as String?
val recompJobs: String = (findProperty("deadpool.recomp.jobs") as String?) ?: "3"

android {
    namespace = "com.zmod.deadpool"
    compileSdk = 34
    ndkVersion = "27.2.12479018"

    defaultConfig {
        applicationId = "com.zmod.deadpool"
        minSdk = 28
        targetSdk = 34
        versionCode = 1
        versionName = "0.1.0-shell"

        // The recompiled game is 64-bit ARM only.
        ndk {
            abiFilters += "arm64-v8a"
        }

        externalNativeBuild {
            cmake {
                arguments += listOf("-DZMOD_SDL_DIR=$sdlDir")
                if (rexSdkDir != null) {
                    arguments += listOf("-DDEADPOOL_SDK_DIR=$rexSdkDir")
                }
                if (fullSdk) {
                    arguments += listOf("-DDEADPOOL_SDK_FULL=ON", "-DANDROID_STL=c++_shared")
                    if (codegenDir != null) {
                        arguments += listOf("-DDEADPOOL_CODEGEN_DIR=$codegenDir", "-DDEADPOOL_RECOMP_JOBS=$recompJobs")
                    }
                }
            }
        }
    }

    externalNativeBuild {
        cmake {
            path = file("src/main/cpp/CMakeLists.txt")
            version = cmakeVersion
        }
    }

    buildTypes {
        // The game APK (tools/android/wsl-build-apk.sh) is a release build: the native code is optimised
        // (RelWithDebInfo: -O2) and the SDK's debug-only asserts are off (NDEBUG). In a debug build the whole
        // engine, GPU emulation included, ran unoptimised, and harmless sanity asserts aborted the game (a
        // vertex fetch stride check in the shader analyser, after the intro videos). It is signed with the same
        // local debug key as before, so it installs over the debug APK. The GitHub build stays a debug build.
        getByName("release") {
            signingConfig = signingConfigs.getByName("debug")
            isMinifyEnabled = false
        }
    }

    sourceSets {
        getByName("main") {
            // SDLActivity and friends live in the SDL source tree.
            java.srcDir("$sdlDir/android-project/app/src/main/java")
        }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
}
