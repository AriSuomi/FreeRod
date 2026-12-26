package io.github.arisuomi.freerod;

import org.libsdl.app.SDLActivity;

/** Runs the game (libmain.so) with the files that SetupActivity copied. */
public class GameActivity extends SDLActivity {
    /** Name of the Version to play, as an extra. */
    static final String EXTRA_VERSION = "version";

    /** MIXED has the looks of the Amiga version and the rules of the DOS version. */
    enum Version { DOS, AMIGA, MIXED }

    @Override
    protected String[] getLibraries() {
        return new String[] {"SDL3", "SDL3_image", "main"};
    }

    @Override
    protected String[] getArguments() {
        String version = getIntent().getStringExtra(EXTRA_VERSION);
        String dos = new GameFiles(getFilesDir(), false).folder().getPath();
        String amiga = new GameFiles(getFilesDir(), true).folder().getPath();
        String saves = GameFiles.saveFolder(getFilesDir()).getPath();

        if (Version.AMIGA.name().equals(version)) {
            return new String[] {"--amiga", "--data", amiga, "--saves", saves};
        }

        if (Version.MIXED.name().equals(version)) {
            return new String[] {
                "--amiga-looks", "--data", dos, "--amiga-data", amiga, "--saves", saves
            };
        }

        return new String[] {"--data", dos, "--saves", saves};
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();

        if (isFinishing()) {
            // The game's data is not reset when it starts again in this process.
            System.exit(0);
        }
    }
}
