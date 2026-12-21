package org.openclaw.claw;

import android.content.Context;
import android.net.wifi.WifiManager;
import android.os.Bundle;

import org.libsdl.app.SDLActivity;

// SDL's activity running the game (libmain.so).
public class ClawActivity extends SDLActivity {
    private android.os.FileObserver observer;
    private android.net.Uri tree;
    private final android.os.Handler handler = new android.os.Handler(android.os.Looper.getMainLooper());
    private final Runnable backup = () -> {
        if (tree == null) return;
        Context app = getApplicationContext();
        android.net.Uri target = tree;
        GameFolder.io.execute(() -> {
            try { new GameFolder(app, target).exportSaves(); }
            catch (Exception e) {
                handler.post(() -> android.widget.Toast.makeText(app,
                    "Save backup failed. Reconnect your storage. Local saves are safe.",
                    android.widget.Toast.LENGTH_LONG).show());
            }
        });
    };

    @Override protected void onPause() {
        super.onPause();
        handler.removeCallbacks(backup);
        backup.run();
    }

    private WifiManager.MulticastLock mMulticastLock;

    @Override
    protected String[] getLibraries() {
        return new String[] { "SDL2", "SDL2_image", "SDL2_mixer", "SDL2_ttf", "main" };
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        android.content.SharedPreferences prefs = getSharedPreferences("storage", 0);
        String selected = prefs.getString("tree", null);
        String local = prefs.getString("local", null);
        try {
            if (getIntent().getBooleanExtra("useTree", false) && selected != null && local != null) {
                tree = android.net.Uri.parse(selected);
                android.system.Os.setenv("RECLAW_ANDROID_FOLDER", local, true);
                observer = new android.os.FileObserver(local + "/save",
                        android.os.FileObserver.CLOSE_WRITE | android.os.FileObserver.MOVED_TO) {
                    @Override public void onEvent(int event, String path) {
                        handler.removeCallbacks(backup);
                        handler.postDelayed(backup, 750);
                    }
                };
                observer.startWatching();
            } else android.system.Os.unsetenv("RECLAW_ANDROID_FOLDER");
        } catch (android.system.ErrnoException e) { throw new IllegalStateException(e); }
        super.onCreate(savedInstanceState);
        // The network race finds other players with UDP broadcasts, which
        // many phones drop unless a multicast lock is held.
        try {
            WifiManager wifi = (WifiManager) getApplicationContext().getSystemService(Context.WIFI_SERVICE);
            if (wifi != null) {
                mMulticastLock = wifi.createMulticastLock("claw-race");
                mMulticastLock.setReferenceCounted(false);
                mMulticastLock.acquire();
            }
        } catch (Exception e) {
            mMulticastLock = null;
        }
    }

    @Override
    protected void onDestroy() {
        if (mMulticastLock != null && mMulticastLock.isHeld()) {
            mMulticastLock.release();
        }
        if (observer != null) observer.stopWatching();
        super.onDestroy();
        backup.run();
    }
}
