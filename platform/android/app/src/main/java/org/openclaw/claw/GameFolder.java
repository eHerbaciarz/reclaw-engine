package org.openclaw.claw;

import android.content.Context;
import android.content.ContentResolver;
import android.database.Cursor;
import android.net.Uri;
import android.provider.DocumentsContract;
import androidx.documentfile.provider.DocumentFile;
import java.io.*;
import java.util.*;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

// The engine needs seekable ordinary files. Only the selected document tree is shared.
final class GameFolder {
    static final ExecutorService io = Executors.newSingleThreadExecutor();
    private final ContentResolver resolver;
    private final DocumentFile root;
    final File local;
    // A CLAW.REZ that is not the game's data was found (its size), else -1
    long wrongRez = -1;
    // Called from time to time with the number of unpacked game files copied
    interface Progress { void files(int count); }
    Progress progress;
    private int assetFiles;

    GameFolder(Context context, Uri uri) throws IOException {
        resolver = context.getContentResolver();
        DocumentFile picked = DocumentFile.fromTreeUri(context, uri);
        if (picked == null || !picked.canRead() || !picked.canWrite()) throw new IOException("Folder access");
        if ("Games".equalsIgnoreCase(picked.getName())) picked = directory(picked, "Reclaw");
        if (!"Reclaw".equalsIgnoreCase(picked.getName())) throw new IOException("Select Games or Games/Reclaw");
        root = picked;
        String id = UUID.nameUUIDFromBytes(root.getUri().toString().getBytes("UTF-8")).toString();
        local = new File(context.getFilesDir(), "trees/" + id);
    }

    private static DocumentFile directory(DocumentFile parent, String name) throws IOException {
        DocumentFile d = parent.findFile(name);
        if (d == null) {
            for (DocumentFile child : parent.listFiles()) {
                if (child.isDirectory() && name.equalsIgnoreCase(child.getName())) { d = child; break; }
            }
        }
        if (d == null) d = parent.createDirectory(name);
        if (d == null || !d.isDirectory()) throw new IOException(name);
        return d;
    }

    private void note(DocumentFile dir, String text) throws IOException {
        String name = text.startsWith("CLAW.REZ") ? "README - COPY REZ HERE.txt" : "README.txt";
        if (dir.findFile(name) != null) return;
        DocumentFile f = dir.createFile("text/plain", name);
        if (f == null) throw new IOException(name);
        try (OutputStream out = resolver.openOutputStream(f.getUri(), "wt")) {
            if (out == null) throw new IOException(name);
            out.write((text + "\n").getBytes("UTF-8"));
        }
    }

    boolean prepare() throws IOException {
        DocumentFile data = directory(root, "data");
        note(data, "CLAW.REZ: copy it here (or the Assets and Sounds folders). / Skopiuj tutaj (albo foldery Assets i Sounds).");
        note(directory(root, "movies"), "Filmy / Movies: CLAW0.avi ... CLAW8.avi (Xvid + MP3), movie_01.mp4 (H.264 + AAC).");
        note(directory(root, "save"), "Zapisy i ustawienia gry / Game saves and settings.");
        note(directory(root, "custom"), "Własne poziomy / Custom levels: .WWD");
        note(directory(root, "lang"), "Tłumaczenia i napisy / Translations and subtitles: pl/, en/.");
        boolean found = false;
        for (String name : new String[]{"data", "movies", "custom", "lang", "save"}) {
            // (the game's files straight in Games/Reclaw work as well as in data/)
            boolean inRoot = name.equals("data") && !gameHere(data) && gameHere(root);
            found |= pull(inRoot ? root : directory(root, name), new File(local, name), inRoot ? "root" : name, 0);
        }
        return found;
    }

    // Is it the game's data? Some releases have a CLAW.REZ of 168 bytes (a header
    // with an empty directory) and the files unpacked in an "Assets" folder.
    // (The engine looks closer: Engine/Resource/GameDataCheck.)
    static boolean goodRez(File f) {
        if (!f.isFile() || f.length() < 139) return false;
        try (RandomAccessFile in = new RandomAccessFile(f, "r")) {
            in.seek(131);
            long offset = Integer.reverseBytes(in.readInt()) & 0xFFFFFFFFL;
            long size = Integer.reverseBytes(in.readInt()) & 0xFFFFFFFFL;
            return size > 0 && offset + size <= f.length();
        } catch (IOException e) { return false; }
    }

    // CLAW.REZ unpacked: a folder with CLAW/ or LEVEL1/
    static boolean isAssets(File dir) {
        String[] names = dir.list();
        if (names == null) return false;
        for (String n : names)
            if ((n.equalsIgnoreCase("CLAW") || n.equalsIgnoreCase("LEVEL1")) && new File(dir, n).isDirectory()) return true;
        return false;
    }

    static void deleteTree(File f) {
        File[] files = f.listFiles();
        if (files != null) for (File c : files) deleteTree(c);
        f.delete();
    }

    // The unpacked game: about 13000 small files. One question to the storage
    // for each folder (DocumentFile asks several times for every file).
    // onlyFolders: not the files of the first folder (CLAW.FEC beside CLAW/, LEVEL1/)
    private void pullTree(Uri dir, File folder, int depth, boolean onlyFolders) throws IOException {
        if (depth > 10) return;
        if (!folder.isDirectory() && !folder.mkdirs()) throw new IOException(folder.getName());
        List<String[]> folders = new ArrayList<>();
        Uri children = DocumentsContract.buildChildDocumentsUriUsingTree(dir, DocumentsContract.getDocumentId(dir));
        try (Cursor c = resolver.query(children, new String[]{
                DocumentsContract.Document.COLUMN_DOCUMENT_ID, DocumentsContract.Document.COLUMN_DISPLAY_NAME,
                DocumentsContract.Document.COLUMN_MIME_TYPE, DocumentsContract.Document.COLUMN_SIZE,
                DocumentsContract.Document.COLUMN_LAST_MODIFIED}, null, null, null)) {
            if (c == null) throw new IOException(folder.getName());
            while (c.moveToNext()) {
                String id = c.getString(0), name = c.getString(1);
                if (!safe(name) || name.startsWith(".")) continue;
                if (DocumentsContract.Document.MIME_TYPE_DIR.equals(c.getString(2))) {
                    folders.add(new String[]{id, name});
                    continue;
                }
                if (onlyFolders) continue;
                long size = c.getLong(3), time = c.getLong(4);
                File dst = new File(folder, name);
                if (++assetFiles % 100 == 0 && progress != null) progress.files(assetFiles);
                if (dst.isFile() && time > 0 && dst.lastModified() == time && dst.length() == size) continue;
                File tmp = new File(folder, name + ".part");
                try {
                    try (InputStream in = resolver.openInputStream(DocumentsContract.buildDocumentUriUsingTree(dir, id));
                         OutputStream out = new FileOutputStream(tmp)) { copy(in, out); }
                    if ((size > 0 && tmp.length() != size) || !tmp.renameTo(dst)) throw new IOException(name);
                    if (time > 0) dst.setLastModified(time);
                } finally { tmp.delete(); }
            }
        }
        for (String[] f : folders)
            pullTree(DocumentsContract.buildDocumentUriUsingTree(dir, f[0]), new File(folder, f[1]), depth + 1, false);
    }

    private static boolean gameHere(DocumentFile dir) {
        for (DocumentFile f : dir.listFiles()) {
            String n = f.getName();
            if (n == null) continue;
            if (f.isDirectory() ? n.equalsIgnoreCase("Assets") || n.equalsIgnoreCase("LEVEL1") : n.equalsIgnoreCase("CLAW.REZ")) return true;
        }
        return false;
    }

    private static boolean safe(String n) {
        return n != null && !n.isEmpty() && !n.equals(".") && !n.equals("..") &&
            n.indexOf('/') < 0 && n.indexOf('\\') < 0 && n.indexOf(0) < 0;
    }

    private static void copy(InputStream in, OutputStream out) throws IOException {
        if (in == null || out == null) throw new IOException("I/O");
        byte[] buffer = new byte[131072];
        int n;
        while ((n = in.read(buffer)) != -1) out.write(buffer, 0, n);
    }

    private boolean pull(DocumentFile dir, File folder, String kind, int depth) throws IOException {
        if (!folder.isDirectory() && !folder.mkdirs()) throw new IOException(folder.getName());
        boolean found = false;
        final boolean game = kind.equals("data") || kind.equals("root");
        Set<String> imported = new HashSet<>(), subfolders = new HashSet<>(Arrays.asList("assets", "sounds"));
        DocumentFile assets = null, sounds = null;
        boolean unpackedHere = false;   // CLAW/, LEVEL1/... straight in this folder
        final boolean dataFolder = game && depth <= 1;   // data/, data/en/...
        DocumentFile[] files = dir.listFiles();
        if (dataFolder) {
            for (DocumentFile f : files) {
                String name = f.getName();
                if (name == null || !f.isDirectory()) continue;
                if (name.equalsIgnoreCase("Assets")) assets = f;
                else if (name.equalsIgnoreCase("Sounds")) sounds = f;
                else if (name.equalsIgnoreCase("LEVEL1") || name.equalsIgnoreCase("CLAW")) unpackedHere = true;
            }
        }
        for (DocumentFile f : files) {
            String name = f.getName();
            if (!safe(name)) continue;
            String lower = name.toLowerCase(Locale.ROOT);
            if (lower.startsWith("readme") || lower.startsWith(".")) continue;
            if (f.isDirectory()) {
                if (dataFolder && (unpackedHere || lower.equals("assets") || lower.equals("sounds"))) continue;
                if (kind.equals("root")) continue;
                if (game) subfolders.add(lower);
                if (depth < 6 && !kind.equals("save"))
                    found |= pull(f, new File(folder, game ? lower : name), kind, depth + 1);
                continue;
            }
            if (!f.isFile()) continue;
            if (game) {
                if (!lower.equals("claw.rez") && !lower.equals("claw.fec")) continue;
                name = name.toUpperCase(Locale.ROOT);
            }
            imported.add(name);
            File dst = new File(folder, name);
            long time = f.lastModified(), size = f.length();
            boolean current = dst.isFile() && time > 0 && dst.lastModified() == time && dst.length() == size;
            if (kind.equals("save") && dst.isFile() && dst.lastModified() >= time) current = true;
            if (!current) {
                File tmp = File.createTempFile("import-", ".part", folder);
                try {
                    try (InputStream in = resolver.openInputStream(f.getUri());
                         OutputStream out = new FileOutputStream(tmp)) { copy(in, out); }
                    if ((size > 0 && tmp.length() != size) || !tmp.renameTo(dst)) throw new IOException(name);
                    if (time > 0) dst.setLastModified(time);
                } finally { tmp.delete(); }
            }
            if (game && name.equals("CLAW.REZ") && depth <= 1) {
                if (goodRez(dst)) found = true;
                else wrongRez = dst.length();
            }
        }
        if (dataFolder) {
            // The unpacked game, when there is no real CLAW.REZ beside it
            File target = new File(folder, "Assets");
            if (!found && (assets != null || unpackedHere)) {
                pullTree((assets != null ? assets : dir).getUri(), target, 0, true);
                found = isAssets(target);
            } else if (target.isDirectory()) deleteTree(target);
            // (releases with the sounds beside CLAW.REZ)
            File soundsTarget = new File(folder, "Sounds");
            if (sounds != null) pullTree(sounds.getUri(), soundsTarget, 0, false);
            else if (soundsTarget.isDirectory()) deleteTree(soundsTarget);
        }
        if (game && depth == 0) {
            // A language folder the player has removed (data/en/): its copy too,
            // or the game would still be started from it
            File[] old = folder.listFiles();
            if (old != null) for (File f : old)
                if (f.isDirectory() && !subfolders.contains(f.getName().toLowerCase(Locale.ROOT))) deleteTree(f);
        }
        if (game) {
            for (String n : new String[]{"CLAW.REZ", "CLAW.FEC"})
                if (!imported.contains(n)) new File(folder, n).delete();
        }
        return found;
    }

    void exportSaves() throws IOException {
        File[] files = new File(local, "save").listFiles();
        if (files == null) return;
        DocumentFile saves = directory(root, "save");
        for (File f : files) {
            String name = f.getName();
            if (!f.isFile() || name.startsWith(".") || name.startsWith("README") ||
                name.endsWith(".part") || name.endsWith(".tmp") || f.length() == 0) continue;
            DocumentFile out = saves.findFile(name);
            if (out != null && out.lastModified() >= f.lastModified() && out.length() == f.length()) continue;
            if (out != null && out.lastModified() > f.lastModified()) continue;
            DocumentFile staged = saves.createFile("application/octet-stream", ".reclaw-" + UUID.randomUUID() + ".part");
            if (staged == null) throw new IOException(name);
            long length = f.length(), modified = f.lastModified();
            boolean published = false;
            try {
                try (InputStream in = new FileInputStream(f);
                     OutputStream os = resolver.openOutputStream(staged.getUri(), "wt")) { copy(in, os); }
                if (staged.length() != length || modified != f.lastModified()) throw new IOException(name);
                if (out != null && !out.renameTo(".reclaw-" + UUID.randomUUID() + ".bak")) throw new IOException(name);
                try {
                    published = staged.renameTo(name);
                    if (!published) throw new IOException(name);
                } finally {
                    if (out != null) {
                        if (published) out.delete();
                        else out.renameTo(name);
                    }
                }
            } finally { if (!published) staged.delete(); }
        }
    }
}
