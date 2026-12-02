package com.zmod.deadpool;

/** The native engine library (libdeadpool_engine.so). At this stage it only runs device checks. */
final class Engine {
    private static boolean loaded;
    private static String loadError = "";

    private Engine() {}

    /** Loads the library once. Returns false (and keeps the reason) if it is missing or fails to load. */
    static synchronized boolean load() {
        if (loaded) {
            return true;
        }
        try {
            System.loadLibrary("deadpool_engine");
            loaded = true;
        } catch (UnsatisfiedLinkError e) {
            loadError = String.valueOf(e.getMessage());
        }
        return loaded;
    }

    static synchronized String loadError() {
        return loadError;
    }

    /** Device checks, one per line. Only call after load() returned true. */
    static native String nativeInfo();

    /**
     * Runtime boot test (M2): starts the SDK runtime without graphics and loads default.xex from gameDir.
     * Returns a report. Slow (seconds): call from a background thread. Only call after load() returned true.
     */
    static native String nativeBoot(String gameDir, String workDir);
}
