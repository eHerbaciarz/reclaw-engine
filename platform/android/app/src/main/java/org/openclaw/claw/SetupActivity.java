package org.openclaw.claw;

import android.app.Activity;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.os.Bundle;
import android.provider.OpenableColumns;
import android.view.Gravity;
import android.view.View;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;

import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

public class SetupActivity extends Activity {
    private static final int REQ_PICK = 1, TREE = 2;
    private TextView status;
    private Button retry;
    private LinearLayout layout;
    private boolean mUpdateFlowStarted;

    private File dataDir() {
        File dir = getExternalFilesDir(null);
        return dir != null ? dir : getFilesDir();
    }

    private boolean hasGameData() {
        for (String rel : new String[]{"", "data", "data/pl", "data/en"}) {
            File[] files = new File(dataDir(), rel).listFiles();
            if (files == null) continue;
            for (File f : files) {
                if (f.getName().equalsIgnoreCase("CLAW.REZ") && GameFolder.goodRez(f)) return true;
                if (f.getName().equalsIgnoreCase("Assets") && GameFolder.isAssets(f)) return true;
            }
        }
        return false;
    }

    private static String wrongRez(long size) {
        return "This CLAW.REZ is not the game's data (" + (size < 10240 ? size + " bytes" : size / 1024 + " KB") +
            "; the real one is usually around 100 MB).\n" +
            "Some releases keep the game's files unpacked, next to an empty CLAW.REZ. If your game has an Assets folder " +
            "(with CLAW, GAME, LEVEL1...), copy it (and the Sounds folder, if there is one) to Games/Reclaw/data";
    }

    private void button(String label, View.OnClickListener action) {
        Button b = new Button(this);
        b.setText(label);
        b.setOnClickListener(action);
        layout.addView(b);
    }

    private void busy(boolean value) {
        for (int i = 0; i < layout.getChildCount(); ++i) layout.getChildAt(i).setEnabled(!value);
    }

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        android.widget.ScrollView scroll = new android.widget.ScrollView(this);
        scroll.setFillViewport(true);
        scroll.setBackgroundColor(0xFF1C0E04);
        layout = new LinearLayout(this);
        layout.setOrientation(LinearLayout.VERTICAL);
        layout.setGravity(Gravity.CENTER);
        layout.setPadding(32, 24, 32, 24);
        scroll.addView(layout);
        TextView title = new TextView(this);
        title.setText("ReClaw");
        title.setTextSize(30);
        title.setTextColor(0xFFF6CD56);
        layout.addView(title);
        status = new TextView(this);
        status.setTextColor(0xFFFAECC8);
        status.setTextSize(16);
        status.setGravity(Gravity.CENTER);
        status.setPadding(8,16,8,16);
        status.setText("Select Games/Reclaw on your SD card or phone. If it does not exist, create and select Games.\n" +
            "Copy CLAW.REZ from your game to Games/Reclaw/data. ReClaw keeps a local copy and backs up saves to the selected folder.");
        layout.addView(status);
        String saved = getSharedPreferences("storage", 0).getString("tree", null);
        if (saved != null) button("Play from Games/Reclaw", v -> openTree(Uri.parse(saved)));
        button("Choose folder", v -> startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE)
            .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_WRITE_URI_PERMISSION |
                      Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION | Intent.FLAG_GRANT_PREFIX_URI_PERMISSION), TREE));
        if (hasGameData()) button("Play from app storage", v -> startGame(false));
        button("Import CLAW.REZ into app storage", v -> pick());
        setContentView(scroll);
    }

    private void openTree(Uri uri) {
        if (retry != null) retry.setOnClickListener(v -> openTree(uri));
        busy(true);
        status.setText("Preparing Games/Reclaw… Please keep the storage connected.");
        GameFolder.io.execute(() -> {
            try {
                GameFolder folder = new GameFolder(this, uri);
                folder.progress = n -> runOnUiThread(() -> {
                    if (!isFinishing()) status.setText("Copying the game's files… " + n + "\nThe first time takes a few minutes. Please keep the storage connected.");
                });
                boolean ready = folder.prepare();
                getSharedPreferences("storage", 0).edit().putString("tree", uri.toString()).putString("local", folder.local.getAbsolutePath()).commit();
                runOnUiThread(() -> {
                    if (isFinishing() || isDestroyed()) return;
                    if (ready) startGame(true);
                    else {
                        status.setText(folder.wrongRez >= 0 ? wrongRez(folder.wrongRez) + ", then tap Retry."
                            : "Folders created. Copy CLAW.REZ (or the Assets and Sounds folders of an unpacked game) to Games/Reclaw/data, then tap Retry.");
                        busy(false);
                        if (retry == null) { retry = new Button(this); retry.setText("Retry"); layout.addView(retry); }
                        retry.setOnClickListener(v -> openTree(uri));
                    }
                });
            } catch (Exception e) {
                runOnUiThread(() -> {
                    busy(false);
                    status.setText("Could not prepare the folder. Select Games or Games/Reclaw and check free space and write access.");
                });
            }
        });
    }

    private void pick() {
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        i.addCategory(Intent.CATEGORY_OPENABLE);
        i.setType("*/*");
        i.putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true);
        startActivityForResult(i, REQ_PICK);
    }

    @Override
    protected void onActivityResult(int req, int res, Intent data) {
        super.onActivityResult(req, res, data);
        if (res != RESULT_OK || data == null) return;
        if (req == TREE && data.getData() != null) {
            Uri uri = data.getData();
            try {
                getContentResolver().takePersistableUriPermission(uri, Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_WRITE_URI_PERMISSION);
                openTree(uri);
            } catch (SecurityException e) { status.setText("Please allow read and write access to the game folder."); }
            return;
        }
        if (req != REQ_PICK) return;
        final List<Uri> uris = new ArrayList<>();
        if (data.getClipData() != null) {
            for (int i = 0; i < data.getClipData().getItemCount(); ++i) uris.add(data.getClipData().getItemAt(i).getUri());
        } else if (data.getData() != null) {
            uris.add(data.getData());
        }
        busy(true);
        status.setText("Importing game files…");
        GameFolder.io.execute(() -> {
            String error = copyAll(uris);
            runOnUiThread(() -> {
                if (isFinishing() || isDestroyed()) return;
                busy(false);
                if (error == null && hasGameData()) startGame(false);
                else status.setText(error != null ? error : "Please select CLAW.REZ.");
            });
        });
    }

    private String displayName(Uri uri) {
        try (Cursor c = getContentResolver().query(uri, new String[] { OpenableColumns.DISPLAY_NAME }, null, null, null)) {
            if (c != null && c.moveToFirst()) return c.getString(0);
        } catch (Exception ignored) { }
        return uri.getLastPathSegment();
    }

    // Copies the picked CLAW.REZ / CLAW.FEC; returns an error text or null.
    private String copyAll(List<Uri> uris) {
        for (Uri uri : uris) {
            String name = displayName(uri);
            if (name == null) continue;
            String upper = name.toUpperCase(Locale.ROOT);
            if (!upper.equals("CLAW.REZ") && !upper.equals("CLAW.FEC")) continue;
            File out = new File(dataDir(), upper);
            File tmp = new File(dataDir(), upper + ".part");
            try (InputStream in = getContentResolver().openInputStream(uri);
                 OutputStream os = new FileOutputStream(tmp)) {
                if (in == null) return "Cannot open " + name;
                byte[] buf = new byte[1 << 16];
                int n;
                while ((n = in.read(buf)) > 0) os.write(buf, 0, n);
            } catch (Exception e) {
                tmp.delete();
                return "Copy failed: " + e.getMessage();
            }
            if (tmp.length() == 0) { tmp.delete(); return "The selected file is empty."; }
            if (upper.equals("CLAW.REZ") && !GameFolder.goodRez(tmp)) {
                long size = tmp.length();
                tmp.delete();
                return wrongRez(size) + " and use Choose folder.";
            }
            if (!tmp.renameTo(out)) return "Cannot save " + upper;
        }
        return null;
    }

    private void startGame(boolean tree) {
        if (mUpdateFlowStarted) return;
        mUpdateFlowStarted = true;
        if (BuildConfig.STARTUP_UPDATES) {
            AndroidReleaseUpdater.checkAndPrompt(this, tree, () -> launchGame(tree));
        } else {
            launchGame(tree);
        }
    }

    private void launchGame(boolean tree) {
        startActivity(new Intent(this, ClawActivity.class).putExtra("useTree", tree));
        finish();
    }
}
