package com.zmod.deadpool;

import org.libsdl.app.SDLActivity;

/**
 * Thin launcher. SDLActivity (from the SDL3 source tree) creates the window,
 * loads the native libraries and calls main() in libmain.so.
 */
public class MainActivity extends SDLActivity {
    @Override
    protected String[] getLibraries() {
        return new String[] {
            "SDL3",
            "main"
        };
    }
}
