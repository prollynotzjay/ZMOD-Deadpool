package com.zmod.deadpool;

import java.io.File;

import android.os.Build;
import android.os.Bundle;
import android.view.View;
import android.view.WindowManager;

import org.libsdl.app.SDLActivity;

/**
 * Play. SDLActivity (from the SDL3 source tree) creates the window, loads the native libraries and calls
 * SDL_main in the last library listed.
 *
 * With the game code in the build (local builds, M3+), that is libdeadpool_engine.so: it runs Deadpool with the
 * Vulkan GPU (engine_play.cpp). Without it (the GitHub build), it is libmain.so's controller test screen.
 */
public class MainActivity extends SDLActivity {
    /** Set by the launcher, which already asked the engine (Engine.nativeInfo). */
    static final String EXTRA_GAME = "com.zmod.deadpool.GAME";

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        // Draw under the notch / punch hole too, and hide the status and navigation bars (swipe from an edge
        // shows them for a moment). SDL only does this once its window turns fullscreen, which can come late.
        if (Build.VERSION.SDK_INT >= 28) {
            WindowManager.LayoutParams lp = getWindow().getAttributes();
            lp.layoutInDisplayCutoutMode = Build.VERSION.SDK_INT >= 30
                ? WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS
                : WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            getWindow().setAttributes(lp);
        }
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN
            | WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        hideSystemBars();
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) hideSystemBars();
    }

    @SuppressWarnings("deprecation")
    private void hideSystemBars() {
        getWindow().getDecorView().setSystemUiVisibility(
            View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                | View.SYSTEM_UI_FLAG_FULLSCREEN
                | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
    }

    private boolean hasGame() {
        return getIntent() != null && getIntent().getBooleanExtra(EXTRA_GAME, false);
    }

    @Override
    protected String[] getLibraries() {
        return hasGame() ? new String[] {"SDL3", "deadpool_engine"} : new String[] {"SDL3", "main"};
    }

    @Override
    protected String[] getArguments() {
        if (!hasGame()) return new String[0];
        final File base = getExternalFilesDir(null);
        final File game = new File(base, "deadpool-extract");
        final File work = new File(base, "engine-work");
        work.mkdirs();
        return new String[] {
            "--zmod_work=" + work.getAbsolutePath(),
            "--game_data_root=" + game.getAbsolutePath(),
            "--user_data_root=" + new File(work, "user").getAbsolutePath(),
            "--cache_root=" + new File(work, "cache").getAbsolutePath(),
            "--log_file=" + new File(work, "game.log").getAbsolutePath(),
            // Mali (and most phone GPUs) have no geometry shaders or wireframe fill: use the SDK's fallbacks.
            "--vulkan_require_geometry_shader=false",
            "--vulkan_require_fill_mode_non_solid=false",
        };
    }
}
