package io.github.olcayseygan.zerohourreforged;

import android.content.Context;
import android.content.Intent;
import android.os.Bundle;
import android.system.ErrnoException;
import android.system.Os;
import android.util.Log;
import android.view.SurfaceHolder;

import java.io.File;
import java.util.ArrayList;
import java.util.Arrays;

import org.libsdl.app.SDLActivity;
import org.libsdl.app.SDLSurface;

/**
 * SDL's activity with the game's folders filled in. Everything lives in the app's external files folder
 * (/sdcard/Android/data/<package>/files), which adb and a file manager can reach and no permission guards:
 *
 *   files/                    the install root: Zero Hour's *.big (INIZH.big among them)
 *   files/ZH_Generals/        the original Generals' *.big, as in GeneralsMD/Run
 *   files/overlay/            the fork's own data (Tools/stage-overlay.sh's folder)
 *   files/Command and Conquer Generals Zero Hour Data/   settings, saves, replays and the logs
 *
 * The game reads HOME and XDG_DATA_HOME as on Linux, so they are set before the native library starts.
 * LauncherActivity runs first and fills files/ on the first run; adb can still start this one directly.
 */
public class ZeroHourActivity extends SDLActivity {
    private static final String TAG = "ZeroHourReforged";

    /** A game is up in this process: the launcher icon goes straight back to it. */
    static volatile boolean running;

    static File dataFolder(Context context) {
        File folder = context.getExternalFilesDir(null);
        return folder != null ? folder : context.getFilesDir();
    }

    private File dataFolder() {
        return dataFolder(this);
    }

    @Override
    protected void onDestroy() {
        running = false;
        super.onDestroy();
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        running = true;
        String data = dataFolder().getAbsolutePath();
        try {
            Os.setenv("HOME", data, true);
            Os.setenv("XDG_DATA_HOME", data, true);
        } catch (ErrnoException e) {
            Log.e(TAG, "cannot set the game's environment", e);
        }
        if (!new File(data, "INIZH.big").exists())
            Log.e(TAG, "no INIZH.big in " + data + ": start from the launcher icon, or push the files (android-push-data.ps1)");
        // without it the game runs retail's menus, which the fork's shell code neither lays out nor answers
        if (!new File(data, "overlay").isDirectory())
            Log.e(TAG, "no overlay/ in " + data + ": push build-android.sh's overlay folder (android-push-data.ps1)");
        super.onCreate(savedInstanceState);
    }

    /** SdlGpuFrame.cpp: the game lets go of the surface before SDL releases its window, and claims the new one. */
    private static native void nativeSurfaceGoing();
    private static native void nativeSurfaceBack();

    @Override
    protected SDLSurface createSDLSurface(Context context) {
        return new SDLSurface(context) {
            @Override
            public void surfaceDestroyed(SurfaceHolder holder) {
                try {
                    nativeSurfaceGoing();
                } catch (UnsatisfiedLinkError e) {
                    Log.w(TAG, "no nativeSurfaceGoing in libmain.so", e);
                }
                super.surfaceDestroyed(holder);
            }

            @Override
            public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
                super.surfaceChanged(holder, format, width, height);
                try {
                    nativeSurfaceBack();
                } catch (UnsatisfiedLinkError e) {
                    Log.w(TAG, "no nativeSurfaceBack in libmain.so", e);
                }
            }
        };
    }

    /**
     * A network match behind another app keeps the process runnable (MatchKeepAliveService). Called by
     * SdlGameEngine.cpp's setMatchKeepAlive over JNI, "(Z)V", from the game's thread, only on a change.
     * Starting from the background needs Android's short grace after the activity left the screen; outside it
     * the start is refused and the match runs on as before.
     */
    public void setMatchKeepAlive(boolean on) {
        Intent service = new Intent(this, MatchKeepAliveService.class);
        try {
            if (on)
                startForegroundService(service);
            else
                startService(service.setAction(MatchKeepAliveService.ACTION_STOP));
        } catch (RuntimeException e) {
            // ForegroundServiceStartNotAllowedException, or a background start of the stop with no service running
            Log.w(TAG, "match keep-alive " + (on ? "on" : "off") + " refused", e);
        }
    }

    /** SDL3 is linked into libmain.so, so there is no libSDL3.so to load first. */
    @Override
    protected String[] getLibraries() {
        return new String[] { "main" };
    }

    /**
     * The game's words in the phone's language until the player picks one: null once Options.ini holds a
     * TextLanguage line, so that choice wins. Names are CommandLine.cpp parseTextLanguage's; any other language
     * plays English. The app's own screens follow the same locale through values-tr.
     */
    private String deviceLanguage(File options) {
        if (options.isFile()) {
            try {
                for (String line : java.nio.file.Files.readAllLines(options.toPath(), java.nio.charset.StandardCharsets.ISO_8859_1))
                    if (line.trim().regionMatches(true, 0, "TextLanguage", 0, 12))
                        return null;
            } catch (java.io.IOException e) {
                return null; // unreadable: leave the language to the game
            }
        }
        switch (getResources().getConfiguration().getLocales().get(0).getLanguage()) {
            case "tr": return "turkish";
            case "de": return "german";
            case "uk": return "ukrainian";
            case "ru": return "russian";
            case "fr": return "french";
            case "ar": return "arabic";
            default: return "english";
        }
    }

    @Override
    protected String[] getArguments() {
        File data = dataFolder();
        ArrayList<String> arguments = new ArrayList<>();
        arguments.add("-root");
        arguments.add(data.getAbsolutePath());
        File overlay = new File(data, "overlay");
        if (overlay.isDirectory()) {
            arguments.add("-overlay");
            arguments.add(overlay.getAbsolutePath());
        }
        String language = deviceLanguage(new File(new File(data, LauncherActivity.USER_DATA), "Options.ini"));
        if (language != null) {
            arguments.add("-language");
            arguments.add(language);
        }
        // a test run's own switches: adb shell am start -n <package>/<activity> --es args "-autoskirmish 2"
        String extra = getIntent() != null ? getIntent().getStringExtra("args") : null;
        if (extra != null && !extra.trim().isEmpty())
            arguments.addAll(Arrays.asList(extra.trim().split("\\s+")));
        return arguments.toArray(new String[0]);
    }
}
