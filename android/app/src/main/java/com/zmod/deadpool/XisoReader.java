package com.zmod.deadpool;

import java.io.IOException;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.channels.FileChannel;
import java.nio.charset.StandardCharsets;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.List;

/**
 * Reads the file tree of an Xbox / Xbox 360 disc image (XDVDFS, "XISO").
 * Pure Java, no Android classes, so it can be tested on a desktop.
 */
final class XisoReader {
    static final int SECTOR = 2048;

    // Where the game partition starts inside the image, depending on the disc layout.
    private static final long[] PARTITION_OFFSETS = {
        0x00000000L, 0x0FD90000L, 0x02080000L, 0x18300000L
    };
    private static final byte[] MAGIC = "MICROSOFT*XBOX*MEDIA".getBytes(StandardCharsets.US_ASCII);
    private static final int ATTR_DIRECTORY = 0x10;

    static final class Entry {
        final String path;      // relative, '/' separated, no leading slash
        final long position;    // absolute byte position in the image (files only)
        final long size;        // bytes (files only)
        final boolean isDir;

        Entry(String path, long position, long size, boolean isDir) {
            this.path = path;
            this.position = position;
            this.size = size;
            this.isDir = isDir;
        }
    }

    private final FileChannel channel;
    private long base;
    private long rootSector;
    private long rootSize;

    XisoReader(FileChannel channel) throws IOException {
        this.channel = channel;
        findVolumeDescriptor();
    }

    private void readFully(long position, ByteBuffer buf) throws IOException {
        while (buf.hasRemaining()) {
            int n = channel.read(buf, position);
            if (n < 0) {
                throw new IOException("Unexpected end of the ISO file");
            }
            position += n;
        }
    }

    private void findVolumeDescriptor() throws IOException {
        long fileSize = channel.size();
        for (long offset : PARTITION_OFFSETS) {
            long pos = offset + 32L * SECTOR;
            if (pos + 32 > fileSize) {
                continue;
            }
            ByteBuffer b = ByteBuffer.allocate(32).order(ByteOrder.LITTLE_ENDIAN);
            readFully(pos, b);
            boolean match = true;
            for (int i = 0; i < MAGIC.length; i++) {
                if (b.get(i) != MAGIC[i]) {
                    match = false;
                    break;
                }
            }
            if (match) {
                base = offset;
                rootSector = b.getInt(20) & 0xFFFFFFFFL;
                rootSize = b.getInt(24) & 0xFFFFFFFFL;
                return;
            }
        }
        throw new IOException("This is not an Xbox 360 disc image (ISO)");
    }

    /** Lists every file and folder in the image. */
    List<Entry> list() throws IOException {
        List<Entry> out = new ArrayList<>();
        walk(rootSector, rootSize, "", out, 0);
        return out;
    }

    private static boolean isSafeName(String name) {
        return !name.isEmpty()
            && !name.equals(".")
            && !name.equals("..")
            && name.indexOf('/') < 0
            && name.indexOf('\\') < 0
            && name.indexOf('\0') < 0;
    }

    private void walk(long sector, long size, String prefix, List<Entry> out, int depth)
            throws IOException {
        if (size == 0) {
            return;
        }
        if (depth > 32) {
            throw new IOException("Folders are nested too deeply; the ISO may be damaged");
        }
        if (size > 64L * 1024 * 1024) {
            throw new IOException("A folder table is too large; the ISO may be damaged");
        }
        ByteBuffer t = ByteBuffer.allocate((int) size).order(ByteOrder.LITTLE_ENDIAN);
        readFully(base + sector * SECTOR, t);

        // An empty folder is filled with 0xFF.
        if (size >= 4 && t.getShort(0) == (short) 0xFFFF && t.getShort(2) == (short) 0xFFFF) {
            return;
        }

        int maxVisits = (int) (size / 14) + 1;
        int visits = 0;
        ArrayDeque<Integer> stack = new ArrayDeque<>();
        stack.push(0);
        while (!stack.isEmpty()) {
            int off = stack.pop();
            if (++visits > maxVisits) {
                throw new IOException("A folder table loops; the ISO may be damaged");
            }
            if (off < 0 || off + 14 > size) {
                throw new IOException("A folder entry is out of range; the ISO may be damaged");
            }
            int left = t.getShort(off) & 0xFFFF;
            int right = t.getShort(off + 2) & 0xFFFF;
            long start = t.getInt(off + 4) & 0xFFFFFFFFL;
            long fsize = t.getInt(off + 8) & 0xFFFFFFFFL;
            int attr = t.get(off + 12) & 0xFF;
            int nameLen = t.get(off + 13) & 0xFF;
            if (off + 14 + nameLen > size) {
                throw new IOException("A file name is out of range; the ISO may be damaged");
            }
            byte[] nameBytes = new byte[nameLen];
            for (int i = 0; i < nameLen; i++) {
                nameBytes[i] = t.get(off + 14 + i);
            }
            String name = new String(nameBytes, StandardCharsets.ISO_8859_1);
            if (!isSafeName(name)) {
                throw new IOException("Unsafe file name in the ISO: " + name);
            }

            String path = prefix + name;
            if ((attr & ATTR_DIRECTORY) != 0) {
                out.add(new Entry(path, 0, 0, true));
                walk(start, fsize, path + "/", out, depth + 1);
            } else {
                out.add(new Entry(path, base + start * SECTOR, fsize, false));
            }

            if (left != 0 && left != 0xFFFF) {
                stack.push(left * 4);
            }
            if (right != 0 && right != 0xFFFF) {
                stack.push(right * 4);
            }
        }
    }
}
