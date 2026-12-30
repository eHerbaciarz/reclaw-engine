package org.openclaw.claw;

import android.app.Activity;
import android.app.AlertDialog;
import android.app.PendingIntent;
import android.app.ProgressDialog;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageInstaller;
import android.content.pm.PackageInfo;
import android.content.pm.PackageManager;
import java.util.Arrays;
import android.os.Build;
import android.widget.Toast;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.security.MessageDigest;
import java.util.Locale;

// Checks public GitHub pre-releases before the SDL game starts. Installation is
// submitted through Android's PackageInstaller, which asks the user to confirm.
final class AndroidReleaseUpdater {
    private static final String API = "https://api.github.com/repos/eHerbaciarz/reclaw-engine/releases?per_page=50";
    private static final String ASSET = "reclaw-android.apk";
    private static final long MAX_APK = 256L * 1024 * 1024;

    interface Continue { void run(); }

    private static String tr(String pl, String en) {
        return java.util.Locale.getDefault().getLanguage().equals("pl") ? pl : en;
    }

    static void checkAndPrompt(final Activity activity, final boolean tree, final Continue continueToGame) {
        new Thread(new Runnable() {
            @Override public void run() {
                final Release release;
                try { release = latest(activity); }
                catch (Exception ignored) { activity.runOnUiThread(continueToGame::run); return; }
                if (release == null) { activity.runOnUiThread(continueToGame::run); return; }
                activity.runOnUiThread(new Runnable() {
                    @Override public void run() {
                        if (activity.isFinishing()) return;
                        new AlertDialog.Builder(activity)
                            .setTitle("ReClaw " + release.tag)
                            .setMessage(tr("Dostepne jest nowsze publiczne wydanie Pre-release. Zainstalowac teraz?",
                                           "A newer public pre-release is available. Install it now?"))
                            .setPositiveButton(tr("Zainstaluj", "Install"), (dialog, which) -> install(activity, release, tree, continueToGame))
                            .setNegativeButton(tr("Pomin", "Skip"), (dialog, which) -> continueToGame.run())
                            .setOnCancelListener(dialog -> continueToGame.run())
                            .show();
                    }
                });
            }
        }, "reclaw-update-check").start();
    }

    private static final class Release {
        String tag, url, sha;
        long size, epoch;
    }

    private static Release latest(Context context) throws Exception {
        JSONArray releases = new JSONArray(readHttps(API, 2 * 1024 * 1024));
        String installed = sha256(new File(context.getApplicationInfo().sourceDir));
        Release best = null;
        for (int i = 0; i < releases.length(); ++i) {
            JSONObject r = releases.getJSONObject(i);
            if (r.optBoolean("draft", true) || !r.optBoolean("prerelease", false)) continue;
            String tag = r.optString("tag_name", "");
            if (!UpdateReleasePolicy.validTag(tag)) continue;
            JSONArray assets = r.optJSONArray("assets");
            if (assets == null) continue;
            for (int j = 0; j < assets.length(); ++j) {
                JSONObject a = assets.getJSONObject(j);
                if (!ASSET.equals(a.optString("name"))) continue;
                String url = a.optString("browser_download_url", "");
                String digest = a.optString("digest", "");
                long size = a.optLong("size", -1);
                if (!url.equals("https://github.com/eHerbaciarz/reclaw-engine/releases/download/" + tag + "/" + ASSET) ||
                    !digest.matches("sha256:[0-9a-f]{64}") || size <= 0 || size > MAX_APK) continue;
                String sha = digest.substring(7);
                String label = a.optString("label", "");
                long epoch = UpdateReleasePolicy.buildEpoch(r.optString("body", ""), ASSET, digest, label);
                if (!UpdateReleasePolicy.newer(epoch, BuildConfig.RECLAW_BUILD_EPOCH, best == null ? 0 : best.epoch) || sha.equals(installed)) continue;
                Release out = new Release();
                out.tag = tag; out.url = url; out.sha = sha; out.size = size; out.epoch = epoch;
                best = out;
            }
        }
        return best;
    }

    private static String readHttps(String address, int limit) throws Exception {
        HttpURLConnection c = (HttpURLConnection) new URL(address).openConnection();
        c.setConnectTimeout(12000); c.setReadTimeout(25000);
        c.setRequestProperty("User-Agent", "ReClaw-Updater/1");
        c.setRequestProperty("Accept", "application/vnd.github+json");
        try (InputStream in = c.getInputStream(); ByteArrayOutputStream out = new ByteArrayOutputStream()) {
            if (!"https".equalsIgnoreCase(c.getURL().getProtocol())) throw new Exception("HTTPS required");
            byte[] buf = new byte[16384]; int n;
            while ((n = in.read(buf)) != -1) {
                if (out.size() + n > limit) throw new Exception("Response too large");
                out.write(buf, 0, n);
            }
            return out.toString("UTF-8");
        } finally { c.disconnect(); }
    }

    private static String sha256(File f) throws Exception {
        MessageDigest md = MessageDigest.getInstance("SHA-256");
        try (InputStream in = new FileInputStream(f)) {
            byte[] buf = new byte[65536]; int n;
            while ((n = in.read(buf)) != -1) md.update(buf, 0, n);
        }
        StringBuilder s = new StringBuilder(64);
        for (byte b : md.digest()) s.append(String.format(Locale.ROOT, "%02x", b & 255));
        return s.toString();
    }

    private static void install(final Activity activity, final Release release, final boolean tree, final Continue continueToGame) {
        final ProgressDialog progress = new ProgressDialog(activity);
        progress.setTitle("ReClaw " + release.tag);
        progress.setMessage(tr("Pobieranie aktualizacji...", "Downloading update..."));
        progress.setProgressStyle(ProgressDialog.STYLE_HORIZONTAL);
        progress.setMax(100);
        progress.setCancelable(false);
        progress.show();
        new Thread(new Runnable() {
            @Override public void run() {
                File apk = new File(activity.getCacheDir(), "reclaw-update.apk");
                try {
                    HttpURLConnection c = (HttpURLConnection) new URL(release.url).openConnection();
                    c.setConnectTimeout(15000); c.setReadTimeout(45000);
                    c.setRequestProperty("User-Agent", "ReClaw-Updater/1");
                    try (InputStream in = c.getInputStream(); OutputStream out = new FileOutputStream(apk)) {
                        if (!"https".equalsIgnoreCase(c.getURL().getProtocol())) throw new Exception("HTTPS required");
                        byte[] buf = new byte[131072]; int n; long total = 0;
                        while ((n = in.read(buf)) != -1) {
                            total += n;
                            if (total > release.size) throw new Exception("APK too large");
                            out.write(buf, 0, n);
                            final int percent = (int)(total * 100 / release.size);
                            activity.runOnUiThread(() -> progress.setProgress(percent));
                        }
                        if (total != release.size) throw new Exception("Incomplete APK");
                    } finally { c.disconnect(); }
                    if (!release.sha.equals(sha256(apk))) throw new Exception("APK SHA-256 mismatch");

                    PackageInfo candidate = activity.getPackageManager().getPackageArchiveInfo(apk.getAbsolutePath(), PackageManager.GET_SIGNATURES);
                    PackageInfo current = activity.getPackageManager().getPackageInfo(activity.getPackageName(), PackageManager.GET_SIGNATURES);
                    if (candidate == null || !activity.getPackageName().equals(candidate.packageName) ||
                        candidate.versionCode <= current.versionCode) throw new Exception("APK is not a newer version");
                    if (candidate.signatures == null || !Arrays.equals(candidate.signatures, current.signatures))
                        throw new Exception("APK signing certificate mismatch");
                    PackageInstaller installer = activity.getPackageManager().getPackageInstaller();
                    PackageInstaller.SessionParams params = new PackageInstaller.SessionParams(PackageInstaller.SessionParams.MODE_FULL_INSTALL);
                    params.setAppPackageName(activity.getPackageName());
                    params.setSize(release.size);
                    int id = installer.createSession(params);
                    try (PackageInstaller.Session session = installer.openSession(id)) {
                        try (InputStream in = new FileInputStream(apk);
                             OutputStream out = session.openWrite(ASSET, 0, release.size)) {
                            byte[] buf = new byte[131072]; int n;
                            while ((n = in.read(buf)) != -1) out.write(buf, 0, n);
                            session.fsync(out);
                        }
                        int flags = PendingIntent.FLAG_UPDATE_CURRENT;
                        if (Build.VERSION.SDK_INT >= 31) flags |= PendingIntent.FLAG_MUTABLE;
                        PendingIntent status = PendingIntent.getBroadcast(activity, id,
                            new Intent(activity, UpdateStatusReceiver.class).putExtra("useTree", tree), flags);
                        session.commit(status.getIntentSender());
                    }
                    apk.delete();
                    activity.runOnUiThread(progress::dismiss);
                } catch (final Exception e) {
                    apk.delete();
                    activity.runOnUiThread(new Runnable() {
                        @Override public void run() {
                            progress.dismiss();
                            Toast.makeText(activity, tr("Aktualizacja nie powiodla sie: ", "Update failed: ") + e.getMessage(), Toast.LENGTH_LONG).show();
                            continueToGame.run();
                        }
                    });
                }
            }
        }, "reclaw-update-install").start();
    }
}
