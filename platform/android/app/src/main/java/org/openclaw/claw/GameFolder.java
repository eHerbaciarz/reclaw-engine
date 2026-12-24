package org.openclaw.claw;

import android.content.Context;
import android.content.ContentResolver;
import android.net.Uri;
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
        note(data, "CLAW.REZ: skopiuj tutaj albo do pl/ lub en/. Copy here or into pl/ or en/.");
        note(directory(data, "pl"), "CLAW.REZ: polska wersja gry. Opcjonalnie CLAW.FEC.");
        note(directory(data, "en"), "CLAW.REZ: English game files. CLAW.FEC is optional.");
        note(directory(root, "movies"), "Filmy / Movies: movie_01.mp4, movie_02.mp4, ...");
        note(directory(root, "save"), "Zapisy i ustawienia gry / Game saves and settings.");
        note(directory(root, "custom"), "Własne poziomy / Custom levels: .WWD");
        note(directory(root, "lang"), "Tłumaczenia i napisy / Translations and subtitles: pl/, en/.");
        boolean found = false;
        for (String name : new String[]{"data", "movies", "custom", "lang", "save"}) {
            found |= pull(directory(root, name), new File(local, name), name, 0);
        }
        return found;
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
        Set<String> imported = new HashSet<>();
        for (DocumentFile f : dir.listFiles()) {
            String name = f.getName();
            if (!safe(name)) continue;
            String lower = name.toLowerCase(Locale.ROOT);
            if (lower.startsWith("readme") || lower.startsWith(".")) continue;
            if (f.isDirectory()) {
                if (depth < 6 && !kind.equals("save"))
                    found |= pull(f, new File(folder, kind.equals("data") ? lower : name), kind, depth + 1);
                continue;
            }
            if (!f.isFile()) continue;
            if (kind.equals("data")) {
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
            if (kind.equals("data") && name.equals("CLAW.REZ") && depth <= 1 && dst.length() > 0) found = true;
        }
        if (kind.equals("data")) {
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
