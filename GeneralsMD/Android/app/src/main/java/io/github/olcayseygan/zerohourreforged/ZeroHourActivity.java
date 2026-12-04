package io.github.olcayseygan.zerohourreforged;

import android.os.Bundle;
import android.system.ErrnoException;
import android.system.Os;
import android.util.Log;

import java.io.File;
import java.util.ArrayList;
import java.util.Arrays;

import org.libsdl.app.SDLActivity;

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
 */
public class ZeroHourActivity extends SDLActivity {
    private static final String TAG = "ZeroHourReforged";

    private File dataFolder() {
        File folder = getExternalFilesDir(null);
        return folder != null ? folder : getFilesDir();
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        String data = dataFolder().getAbsolutePath();
        try {
            Os.setenv("HOME", data, true);
            Os.setenv("XDG_DATA_HOME", data, true);
        } catch (ErrnoException e) {
            Log.e(TAG, "cannot set the game's environment", e);
        }
        if (!new File(data, "INIZH.big").exists())
            Log.e(TAG, "no INIZH.big in " + data + ": push the game's files there (android-push-data.ps1)");
        super.onCreate(savedInstanceState);
    }

    /** SDL3 is linked into libmain.so, so there is no libSDL3.so to load first. */
    @Override
    protected String[] getLibraries() {
        return new String[] { "main" };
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
        // a test run's own switches: adb shell am start -n <package>/<activity> --es args "-autoskirmish 2"
        String extra = getIntent() != null ? getIntent().getStringExtra("args") : null;
        if (extra != null && !extra.trim().isEmpty())
            arguments.addAll(Arrays.asList(extra.trim().split("\\s+")));
        return arguments.toArray(new String[0]);
    }
}
