package io.github.arisuomi.freerod;

import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.ClipData;
import android.content.ContentResolver;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.os.Bundle;
import android.provider.DocumentsContract;
import android.provider.OpenableColumns;
import android.text.TextUtils;
import android.view.View;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import java.io.IOException;
import java.io.InputStream;
import java.util.ArrayList;
import java.util.List;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

/** Copies the player's game files into the app and starts the game. */
public class SetupActivity extends Activity {
    private static final int REQUEST_FOLDER = 1;
    private static final int REQUEST_FILES = 2;

    /** Folders below the chosen one that are searched, one in another. */
    private static final int MAX_DEPTH = 4;

    private GameFiles dos;
    private GameFiles amiga;
    private TextView status;
    private Button playDos;
    private Button playAmiga;
    private Button playMixed;
    private Button chooseFolder;
    private Button chooseFiles;

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);

        dos = new GameFiles(getFilesDir(), false);
        amiga = new GameFiles(getFilesDir(), true);

        int space = Math.round(16 * getResources().getDisplayMetrics().density);
        LinearLayout column = new LinearLayout(this);

        column.setOrientation(LinearLayout.VERTICAL);
        column.setPadding(space, space, space, space);

        TextView title = addText(column, R.string.app_name);

        title.setTextSize(28);
        playDos = addButton(column, R.string.play_dos, v -> play(GameActivity.Version.DOS));
        playAmiga = addButton(column, R.string.play_amiga, v -> play(GameActivity.Version.AMIGA));
        playMixed = addButton(column, R.string.play_mixed, v -> play(GameActivity.Version.MIXED));
        status = addText(column, R.string.intro);
        chooseFolder = addButton(column, R.string.choose_folder, v -> pick(
            new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE), REQUEST_FOLDER));
        chooseFiles = addButton(column, R.string.choose_files, v -> pick(
            new Intent(Intent.ACTION_OPEN_DOCUMENT)
                .addCategory(Intent.CATEGORY_OPENABLE)
                .setType("*/*")
                .putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true),
            REQUEST_FILES));
        addText(column, R.string.needed_dos);
        addText(column, R.string.needed_amiga);

        ScrollView scroll = new ScrollView(this);

        scroll.setFitsSystemWindows(true);
        scroll.addView(column);
        setContentView(scroll);
        showState();
    }

    private TextView addText(LinearLayout column, int text) {
        TextView view = new TextView(this);
        int space = column.getPaddingLeft() / 2;

        view.setText(text);
        view.setTextSize(16);
        view.setPadding(0, space, 0, space);
        column.addView(view);

        return view;
    }

    private Button addButton(LinearLayout column, int text, View.OnClickListener listener) {
        Button button = new Button(this);

        button.setText(text);
        button.setOnClickListener(listener);
        column.addView(button);

        return button;
    }

    /** Offers the versions whose files are there. */
    private void showState() {
        boolean hasDos = dos.missing().isEmpty();
        boolean hasAmiga = amiga.missing().isEmpty();

        playDos.setVisibility(hasDos ? View.VISIBLE : View.GONE);
        playAmiga.setVisibility(hasAmiga ? View.VISIBLE : View.GONE);
        playMixed.setVisibility(hasDos && hasAmiga ? View.VISIBLE : View.GONE);
    }

    private void play(GameActivity.Version version) {
        startActivity(new Intent(this, GameActivity.class)
            .putExtra(GameActivity.EXTRA_VERSION, version.name()));
    }

    private void pick(Intent intent, int request) {
        try {
            startActivityForResult(intent, request);
        } catch (ActivityNotFoundException error) {
            status.setText(R.string.no_picker);
        }
    }

    @Override
    protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);

        if (result != RESULT_OK || data == null) {
            return;
        }

        List<Uri> chosen = new ArrayList<>();
        ClipData several = data.getClipData();

        if (several != null) {
            for (int index = 0; index < several.getItemCount(); index++) {
                chosen.add(several.getItemAt(index).getUri());
            }
        } else if (data.getData() != null) {
            chosen.add(data.getData());
        }

        status.setText(R.string.importing);
        setChoosing(false);
        new Thread(() -> {
            String text;

            try {
                Import found = new Import();

                for (Uri uri : chosen) {
                    if (request == REQUEST_FOLDER) {
                        importFolder(uri, DocumentsContract.getTreeDocumentId(uri), 0, found);
                    } else {
                        importChosen(uri, found);
                    }
                }

                text = describe(found);
            } catch (IOException | RuntimeException error) {
                // Document providers of other apps can throw anything.
                text = getString(R.string.failed, String.valueOf(error.getMessage()));
            }

            String message = text;

            runOnUiThread(() -> {
                status.setText(message);
                setChoosing(true);
                showState();
            });
        }).start();
    }

    private void setChoosing(boolean enabled) {
        chooseFolder.setEnabled(enabled);
        chooseFiles.setEnabled(enabled);
    }

    /** Which versions an import had files of. */
    private static final class Import {
        boolean dos;
        boolean amiga;
    }

    private String describe(Import found) {
        if (!found.dos && !found.amiga) {
            return getString(R.string.none_found);
        }

        List<String> missingDos = dos.missing();
        List<String> missingAmiga = amiga.missing();

        if (found.dos && !missingDos.isEmpty()) {
            return getString(R.string.missing, TextUtils.join(", ", missingDos));
        }

        if (found.amiga && !missingAmiga.isEmpty()) {
            return getString(R.string.missing, TextUtils.join(", ", missingAmiga));
        }

        return getString(R.string.imported);
    }

    private void importFolder(Uri tree, String folderId, int depth, Import found)
            throws IOException {
        ContentResolver resolver = getContentResolver();
        Uri children = DocumentsContract.buildChildDocumentsUriUsingTree(tree, folderId);
        String[] columns = {
            DocumentsContract.Document.COLUMN_DOCUMENT_ID,
            DocumentsContract.Document.COLUMN_DISPLAY_NAME,
            DocumentsContract.Document.COLUMN_MIME_TYPE
        };

        try (Cursor cursor = resolver.query(children, columns, null, null, null)) {
            while (cursor != null && cursor.moveToNext()) {
                String id = cursor.getString(0);
                String name = cursor.getString(1);

                if (DocumentsContract.Document.MIME_TYPE_DIR.equals(cursor.getString(2))) {
                    if (depth < MAX_DEPTH) {
                        importFolder(tree, id, depth + 1, found);
                    }
                } else if (dos.match(name) != null || amiga.match(name) != null) {
                    Uri file = DocumentsContract.buildDocumentUriUsingTree(tree, id);

                    try (InputStream input = resolver.openInputStream(file)) {
                        if (input == null) {
                            throw new IOException(name);
                        }

                        importFile(name, input, found);
                    }
                }
            }
        }
    }

    /**
     * Imports a chosen file: a game file or a ZIP file. The file chooser of
     * some Android versions opens ZIP files like folders, so that only the
     * files in them can be chosen.
     */
    private void importChosen(Uri uri, Import found) throws IOException {
        String name = displayName(uri);

        if (dos.match(name) == null && amiga.match(name) == null) {
            importZip(uri, found);
            return;
        }

        try (InputStream input = getContentResolver().openInputStream(uri)) {
            if (input == null) {
                throw new IOException(name);
            }

            importFile(name, input, found);
        }
    }

    private String displayName(Uri uri) {
        String[] columns = {OpenableColumns.DISPLAY_NAME};

        try (Cursor cursor = getContentResolver().query(uri, columns, null, null, null)) {
            if (cursor != null && cursor.moveToFirst() && cursor.getString(0) != null) {
                return cursor.getString(0);
            }
        }

        return "";
    }

    private void importZip(Uri uri, Import found) throws IOException {
        try (InputStream input = getContentResolver().openInputStream(uri)) {
            if (input == null) {
                throw new IOException(uri.toString());
            }

            ZipInputStream zip = new ZipInputStream(input);
            ZipEntry entry;

            while ((entry = zip.getNextEntry()) != null) {
                // Only the last part of the name counts, so no entry can be
                // written anywhere else.
                String path = entry.getName().replace('\\', '/');

                if (!entry.isDirectory()) {
                    importFile(path.substring(path.lastIndexOf('/') + 1), zip, found);
                }
            }
        }
    }

    private void importFile(String name, InputStream input, Import found) throws IOException {
        String dosName = dos.match(name);
        String amigaName = amiga.match(name);

        if (dosName != null) {
            dos.copy(dosName, input);
            found.dos = true;
        } else if (amigaName != null) {
            amiga.copy(amigaName, input);
            found.amiga = true;
        }
    }
}
