package io.github.arisuomi.freerod;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.List;

/** The original files of one version of the game, in the app's own storage. */
final class GameFiles {
    private static final String[] DOS = {"Sr.exe", "Lib1", "Lib2", "Hot_data"};
    private static final String[] DOS_OPTIONAL = {"Hall_dat"};
    private static final String[] AMIGA = {
        "Street_Rod", "libstart.p", "srl0.wave", "srl1.wave", "srl.ins",
        "srl.env", "msr.note", "lib.p", "SR_data"
    };

    /** Larger files cannot belong to the game. */
    private static final long MAX_SIZE = 8L * 1024 * 1024;

    private final File folder;
    private final String[] needed;
    private final String[] optional;

    GameFiles(File root, boolean amiga) {
        folder = new File(root, amiga ? "original/Amiga" : "original");
        needed = amiga ? AMIGA : DOS;
        optional = amiga ? new String[0] : DOS_OPTIONAL;
    }

    static File saveFolder(File root) {
        return new File(root, "saves");
    }

    File folder() {
        return folder;
    }

    /** The needed files that were not copied yet. */
    List<String> missing() {
        List<String> names = new ArrayList<>();

        for (String name : needed) {
            if (!new File(folder, name).isFile()) {
                names.add(name);
            }
        }

        return names;
    }

    /**
     * The game's spelling of a file name, whatever its case, or null when the
     * file is not one of this version.
     */
    String match(String fileName) {
        for (String name : needed) {
            if (name.equalsIgnoreCase(fileName)) {
                return name;
            }
        }

        for (String name : optional) {
            if (name.equalsIgnoreCase(fileName)) {
                return name;
            }
        }

        return null;
    }

    /** Copies a file whose name match() returned. Does not close the input. */
    void copy(String name, InputStream input) throws IOException {
        if (!folder.isDirectory() && !folder.mkdirs()) {
            throw new IOException(folder.getPath());
        }

        File part = new File(folder, name + ".part");

        try {
            try (OutputStream output = new FileOutputStream(part)) {
                byte[] buffer = new byte[16384];
                long total = 0;
                int count;

                while ((count = input.read(buffer)) > 0) {
                    total += count;

                    if (total > MAX_SIZE) {
                        throw new IOException(name);
                    }

                    output.write(buffer, 0, count);
                }
            }

            if (!part.renameTo(new File(folder, name))) {
                throw new IOException(name);
            }
        } finally {
            part.delete();
        }
    }
}
