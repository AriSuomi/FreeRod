package io.github.arisuomi.freerod;

import org.libsdl.app.SDLActivity;

/** Runs the game (libmain.so) with the files that SetupActivity copied. */
public class GameActivity extends SDLActivity {
    /** Boolean extra: play the Amiga version. */
    static final String EXTRA_AMIGA = "amiga";

    @Override
    protected String[] getLibraries() {
        return new String[] {"SDL3", "SDL3_image", "main"};
    }

    @Override
    protected String[] getArguments() {
        boolean amiga = getIntent().getBooleanExtra(EXTRA_AMIGA, false);
        GameFiles files = new GameFiles(getFilesDir(), amiga);
        String data = files.folder().getPath();
        String saves = GameFiles.saveFolder(getFilesDir()).getPath();

        if (amiga) {
            return new String[] {"--amiga", "--data", data, "--saves", saves};
        }

        return new String[] {"--data", data, "--saves", saves};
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
