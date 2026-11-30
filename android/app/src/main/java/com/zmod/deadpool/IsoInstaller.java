package com.zmod.deadpool;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.ByteBuffer;
import java.nio.channels.FileChannel;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.List;
import java.util.Locale;
import java.util.concurrent.atomic.AtomicBoolean;

/**
 * Extracts a Deadpool (Xbox 360) disc image into a folder.
 * Pure Java, no Android classes, so it can be tested on a desktop.
 */
final class IsoInstaller {
    /** SHA-256 of the default.xex this port supports (from the deadpool-nx README). */
    static final String SUPPORTED_XEX_SHA256 =
        "5a78a5f5319d79a2d64eebff5be10aed83b06263c1ad69a39d077fd6da82c002";

    static final String MARKER_FILE = ".install_complete";

    interface Listener {
        void onProgress(long doneBytes, long totalBytes, String currentFile);
    }

    static final class CancelledException extends IOException {
        CancelledException() {
            super("Install cancelled");
        }
    }

    private IsoInstaller() {}

    static void install(FileChannel iso, File dest, Listener listener, AtomicBoolean cancel)
            throws IOException {
        XisoReader reader = new XisoReader(iso);
        List<XisoReader.Entry> entries = reader.list();

        boolean hasXex = false;
        long total = 0;
        for (XisoReader.Entry e : entries) {
            if (!e.isDir) {
                total += e.size;
                if (e.path.equals("default.xex")) {
                    hasXex = true;
                }
            }
        }
        if (!hasXex) {
            throw new IOException(
                "default.xex was not found in this ISO. Is it the Deadpool Xbox 360 disc?");
        }

        if (!dest.isDirectory() && !dest.mkdirs()) {
            throw new IOException("Could not create the install folder: " + dest);
        }
        String destCanonical = dest.getCanonicalPath();

        // Free-space check, counting only what is not already installed.
        long needed = 0;
        for (XisoReader.Entry e : entries) {
            if (!e.isDir) {
                File f = new File(dest, e.path);
                if (!(f.isFile() && f.length() == e.size)) {
                    needed += e.size;
                }
            }
        }
        long free = dest.getUsableSpace();
        if (needed > free) {
            throw new IOException(String.format(Locale.US,
                "Not enough free space: the install needs %d MB more, only %d MB is free.",
                needed / (1024 * 1024) + 1, free / (1024 * 1024)));
        }

        new File(dest, MARKER_FILE).delete();

        ByteBuffer buf = ByteBuffer.allocate(1 << 20);
        long done = 0;
        long lastReport = 0;
        for (XisoReader.Entry e : entries) {
            if (cancel.get()) {
                throw new CancelledException();
            }
            File f = new File(dest, e.path);
            String canonical = f.getCanonicalPath();
            if (!canonical.equals(destCanonical)
                    && !canonical.startsWith(destCanonical + File.separator)) {
                throw new IOException("Unsafe path in the ISO: " + e.path);
            }

            if (e.isDir) {
                if (!f.isDirectory() && !f.mkdirs()) {
                    throw new IOException("Could not create folder: " + e.path);
                }
                continue;
            }

            File parent = f.getParentFile();
            if (parent != null && !parent.isDirectory() && !parent.mkdirs()) {
                throw new IOException("Could not create folder for: " + e.path);
            }

            if (f.isFile() && f.length() == e.size) {
                done += e.size; // already installed
                listener.onProgress(done, total, e.path);
                continue;
            }
            if (f.exists() && !f.delete()) {
                throw new IOException("Could not replace: " + e.path);
            }

            File part = new File(f.getPath() + ".part");
            try (FileOutputStream out = new FileOutputStream(part)) {
                long pos = e.position;
                long remaining = e.size;
                while (remaining > 0) {
                    if (cancel.get()) {
                        throw new CancelledException();
                    }
                    buf.clear();
                    if (remaining < buf.capacity()) {
                        buf.limit((int) remaining);
                    }
                    int n = iso.read(buf, pos);
                    if (n < 0) {
                        throw new IOException("Unexpected end of the ISO while reading " + e.path);
                    }
                    out.write(buf.array(), 0, n);
                    pos += n;
                    remaining -= n;
                    done += n;
                    long now = System.currentTimeMillis();
                    if (now - lastReport >= 200) {
                        lastReport = now;
                        listener.onProgress(done, total, e.path);
                    }
                }
            }
            if (!part.renameTo(f)) {
                throw new IOException("Could not finish writing: " + e.path);
            }
        }

        if (!new File(dest, MARKER_FILE).createNewFile()) {
            throw new IOException("Could not write the install marker");
        }
        listener.onProgress(total, total, "");
    }

    /** True when a finished install is present. */
    static boolean isInstalled(File dest) {
        return new File(dest, MARKER_FILE).isFile()
            && new File(dest, "default.xex").isFile()
            && new File(dest, "TransGame").isDirectory();
    }

    static String sha256(File file) throws IOException {
        try {
            MessageDigest md = MessageDigest.getInstance("SHA-256");
            byte[] chunk = new byte[1 << 16];
            try (FileInputStream in = new FileInputStream(file)) {
                int n;
                while ((n = in.read(chunk)) > 0) {
                    md.update(chunk, 0, n);
                }
            }
            StringBuilder sb = new StringBuilder();
            for (byte b : md.digest()) {
                sb.append(String.format(Locale.US, "%02x", b & 0xFF));
            }
            return sb.toString();
        } catch (NoSuchAlgorithmException ex) {
            throw new IOException("SHA-256 is not available", ex);
        }
    }
}
