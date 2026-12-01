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
            }
        }
    }

    externalNativeBuild {
        cmake {
            path = file("src/main/cpp/CMakeLists.txt")
            version = "3.22.1"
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
