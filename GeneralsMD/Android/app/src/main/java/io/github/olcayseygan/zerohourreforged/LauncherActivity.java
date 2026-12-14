package io.github.olcayseygan.zerohourreforged;

import android.Manifest;
import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.ContentValues;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageInfo;
import android.content.pm.PackageInstaller;
import android.content.pm.PackageManager;
import android.graphics.Insets;
import android.net.Uri;
import android.os.Bundle;
import android.os.Environment;
import android.provider.MediaStore;
import android.provider.Settings;
import android.text.InputType;
import android.view.Gravity;
import android.view.TextureView;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.view.inputmethod.EditorInfo;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.TextView;
import android.widget.Toast;

import org.json.JSONObject;

import java.io.BufferedOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.zip.ZipEntry;
import java.util.zip.ZipOutputStream;

import org.libsdl.app.R;

/**
 * The launcher's jobs on the phone (docs/plans/ANDROID-PORT.md, "Masaüstü başlatıcısının işleri Android'de"),
 * in the one APK, before the game: the previous run's crash report, sent only when the player says so; a newer
 * APK from the signed channel, offered to the system installer; on the first run the game's own .big files,
 * from the PC launcher over Wi-Fi or from a folder; and the fork's own data in step with this APK's version from
 * the channel (GameData). Then the home screen, as the desktop launcher's menu: PLAY, the newer APK's UPDATE
 * beside it when there is one (never forced), ONLINE on a picked game server; offline only PLAY. Laid out in the touch unit of ANDROID-TOUCH-MENUS.md: title top left, the main key bottom
 * right, the secondary one bottom left.
 */
public class LauncherActivity extends Activity implements Transfer.Listener, GameData.Listener, QrScanner.Listener {
    static final String ACTION_INSTALL_STATUS = "io.github.olcayseygan.zerohourreforged.INSTALL_STATUS";
    private static final int PICK_FOLDER = 1, CAMERA = 2, NOTIFICATIONS = 3;
    static final String USER_DATA ="Command and Conquer Generals Zero Hour Data";

    private Look look;
    private SharedPreferences prefs;
    private File root;
    private FrameLayout screen;
    private LinearLayout panel;
    private int insetLeft, insetTop, insetRight, insetBottom, screenWidth;
    private long installedCode;
    private String installedVersion = "unknown";

    // update check, started at once and waited for after the crash question; the list it read, for the game data
    private volatile JSONObject list;
    private volatile boolean updateChecked;
    private volatile Channel.Update update;
    private boolean waitingForUpdate;

    // scan screen
    private QrScanner scanner;
    private TextureView preview;
    private Look.Key scanKey;
    private TextView scanStatus, folderNote;
    private LinearLayout addressRow;
    private EditText address;

    // all-files access, for the folder under Documents; remembered to see it granted in onResume
    private boolean documentsBefore;
    // one log-share at a time: the zip is written off the UI thread
    private boolean sharingLogs;

    // progress screen
    private Transfer transfer;
    private TextView status, speed, total, now, percent, hint, zeroHourState, generalsState, shaState;
    private Look.Meter overall, zeroHourBar, generalsBar, shaBar;
    private Look.Hero hero;
    private Look.Key cancelKey, playKey;
    private boolean failed;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        // Back from the home screen to a game that is still running: no checks, no screen.
        if (ZeroHourActivity.running && !ACTION_INSTALL_STATUS.equals(getIntent().getAction())) {
            startGame();
            return;
        }
        prefs = getSharedPreferences("launcher", MODE_PRIVATE);
        root = ZeroHourActivity.dataFolder(this);
        try {
            PackageInfo info = getPackageManager().getPackageInfo(getPackageName(), 0);
            installedCode = info.getLongVersionCode();
            installedVersion = info.versionName;
        } catch (PackageManager.NameNotFoundException e) {
            installedCode = Long.MAX_VALUE;
        }
        android.graphics.Rect bounds = getWindowManager().getCurrentWindowMetrics().getBounds();
        screenWidth = Math.max(bounds.width(), bounds.height());
        look = new Look(Math.min(bounds.width(), bounds.height()));
        screen = new FrameLayout(this);
        screen.setBackground(look.backdrop());
        screen.setOnApplyWindowInsetsListener(new View.OnApplyWindowInsetsListener() {
            @Override
            public WindowInsets onApplyWindowInsets(View v, WindowInsets insets) {
                Insets cut = insets.getInsets(WindowInsets.Type.displayCutout());
                insetLeft = cut.left;
                insetTop = cut.top;
                insetRight = cut.right;
                insetBottom = cut.bottom;
                placePanel();
                return insets;
            }
        });
        setContentView(screen);
        immersive();

        if (ACTION_INSTALL_STATUS.equals(getIntent().getAction())) {
            installStatus(getIntent());
            return;
        }
        if (Channel.channelUrl(this) != null) {
            new Thread(new Runnable() {
                @Override
                public void run() {
                    list = Channel.read(LauncherActivity.this);
                    update = Channel.check(LauncherActivity.this, list, installedCode);
                    android.util.Log.i(Servers.TAG, "channel list " + (list != null) + ", update " + (update != null));
                    updateChecked = true;
                    runOnUiThread(new Runnable() {
                        @Override
                        public void run() {
                            leaveSplash();
                            // LATER was pressed before the answer came: the home screen learns of it now
                            if (homeShown && panel != null)
                                home();
                        }
                    });
                }
            }, "zh-update").start();
        } else {
            updateChecked = true;
        }
        askCrash();
    }

    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        if (ACTION_INSTALL_STATUS.equals(intent.getAction()))
            installStatus(intent);
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus)
            immersive();
    }

    @Override
    protected void onPause() {
        super.onPause();
        if (scanner != null)
            scanner.stop();
        if (battle != null)
            battle.pause();
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (scanner != null && preview != null && preview.getVisibility() == View.VISIBLE)
            scanner.start();
        if (battle != null)
            battle.resume();
        // Back from the All files access screen: the move into Documents/ZhReforged runs now, and the
        // home screen is rebuilt without the storage block.
        boolean documents = ZeroHourActivity.documentsAllowed();
        if (homeShown && panel != null && documents && !documentsBefore) {
            root = ZeroHourActivity.dataFolder(this);
            home();
        }
        documentsBefore = documents;
    }

    @Override
    @SuppressWarnings("deprecation")
    public void onBackPressed() {
        if (addressRow != null && addressRow.getVisibility() == View.VISIBLE) {
            addressRow.setVisibility(View.GONE);
            return;
        }
        if (transfer != null)
            transfer.cancelled = true;
        if (data != null)
            data.cancelled = true;
        finish();
    }

    private void immersive() {
        getWindow().setDecorFitsSystemWindows(false);
        WindowInsetsController c = getWindow().getInsetsController();
        if (c != null) {
            c.hide(WindowInsets.Type.systemBars());
            c.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
        }
    }

    // ---------------------------------------------------------------------------------- the steps

    /** 1. The previous run's crash, if the crash service is known and this crash was not answered yet. */
    private void askCrash() {
        final File crash = new File(new File(root, USER_DATA), Channel.CRASH_FILE);
        final String url = Channel.crashUrl(this);
        if (url == null || !crash.isFile() || crash.lastModified() <= prefs.getLong("crashSeen", 0)) {
            askUpdate();
            return;
        }
        message(getString(R.string.zh_crash_title), getString(R.string.zh_crash_body),
            getString(R.string.zh_dont_send), new Runnable() {
                @Override
                public void run() {
                    prefs.edit().putLong("crashSeen", crash.lastModified()).apply();
                    askUpdate();
                }
            },
            getString(R.string.zh_send), new Runnable() {
                @Override
                public void run() {
                    prefs.edit().putLong("crashSeen", crash.lastModified()).apply();
                    final String report = Channel.crashReport(crash.getParentFile(), installedVersion);
                    new Thread(new Runnable() {
                        @Override
                        public void run() {
                            Channel.sendCrash(url, report);
                        }
                    }, "zh-crash").start();
                    askUpdate();
                }
            });
    }

    /**
     * 2. A newer APK, once the check started in onCreate has answered (a few seconds at most), behind the splash.
     * The splash stays SPLASH_MIN_MS even when the answer is already in, so it reads as an opening, not a flicker.
     */
    private void askUpdate() {
        waitingForUpdate = true;
        showSplash(getString(R.string.zh_update_searching), () -> {
            waitingForUpdate = false;
            files();
        });
        screen.postDelayed(this::leaveSplash, SPLASH_MIN_MS);
    }

    /** The check never stops the player: a newer APK is only offered on the home screen, beside PLAY. */
    private void leaveSplash() {
        if (waitingForUpdate && updateChecked && android.os.SystemClock.uptimeMillis() - splashSince >= SPLASH_MIN_MS) {
            waitingForUpdate = false;
            files();
        }
    }

    private static final long SPLASH_MIN_MS = 1500;
    private static final String SPLASH_NAME = "ZERO HOUR", SPLASH_TAG = "REFORGED";
    // the shield's box inside the 432 px adaptive-icon foreground, scaled to whichever density decodes
    private static final int LOGO_SOURCE = 432;
    private static final android.graphics.Rect LOGO_CROP = new android.graphics.Rect(95, 100, 337, 332);
    private Look.Splash splash;
    private Look.Key splashLater;
    private long splashSince;

    /**
     * The full-screen opening (Look.Splash) with this step's line; one splash carries the update check and the data
     * check, only its line changes. LATER at the bottom right while there is something to skip (later != null).
     */
    private void showSplash(String line, final Runnable later) {
        if (splash == null || splash.getParent() == null) {
            if (scanner != null) {
                scanner.stop();
                scanner = null;
            }
            screen.removeAllViews();
            panel = null;
            battle = null;
            frost = null;
            android.graphics.Bitmap logo = android.graphics.BitmapFactory.decodeResource(getResources(), R.mipmap.ic_launcher_foreground);
            android.graphics.Rect crop = new android.graphics.Rect(
                LOGO_CROP.left * logo.getWidth() / LOGO_SOURCE, LOGO_CROP.top * logo.getHeight() / LOGO_SOURCE,
                LOGO_CROP.right * logo.getWidth() / LOGO_SOURCE, LOGO_CROP.bottom * logo.getHeight() / LOGO_SOURCE);
            splash = look.new Splash(this, logo, crop, SPLASH_NAME, SPLASH_TAG, "v" + installedVersion);
            screen.addView(splash, new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
            splashLater = look.key(this, getString(R.string.zh_later), false, false);
            FrameLayout.LayoutParams p = new FrameLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, look.px(Look.KEY),
                Gravity.BOTTOM | Gravity.END);
            p.rightMargin = sideInset(insetRight);
            p.bottomMargin = look.px(PAD_FOOT + Look.GAP); // clear of the splash's frame lines
            screen.addView(splashLater, p);
            splashSince = android.os.SystemClock.uptimeMillis();
        }
        splash.setLine(line);
        splashLater.setVisibility(later != null ? View.VISIBLE : View.GONE);
        splashLater.setOnClickListener(later != null ? v -> later.run() : null);
    }

    private void downloadUpdate(final Channel.Update u) {
        message(getString(R.string.zh_update_title), getString(R.string.zh_downloading, u.version), null, null, null, null);
        final Look.Meter bar = look.new Meter(this, Look.EDGE_LIT);
        panel.addView(bar, panel.getChildCount() - 2, row(LinearLayout.LayoutParams.MATCH_PARENT, 14, 12));
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        new Thread(new Runnable() {
            @Override
            public void run() {
                final File apk = Channel.download(LauncherActivity.this, u, new Channel.Progress() {
                    @Override
                    public void onBytes(final long done, final long all) {
                        bar.post(new Runnable() {
                            @Override
                            public void run() {
                                bar.set(done / (float) all);
                            }
                        });
                    }
                });
                runOnUiThread(new Runnable() {
                    @Override
                    public void run() {
                        getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
                        if (apk == null && u.refused == 403)
                            offerSite(u);
                        else if (apk == null || !Channel.install(LauncherActivity.this, apk))
                            updateFailed();
                        // else the installer answers through ACTION_INSTALL_STATUS
                    }
                });
            }
        }, "zh-apk").start();
    }

    /**
     * The site keeps the Android builds to its testers and refuses the channel folder to the app (403), so the file
     * comes through the site's own download, signed in, in the browser; Android then installs it the usual way.
     */
    private void offerSite(Channel.Update u) {
        final String url = Channel.siteDownload(this, u);
        if (url == null) {
            updateFailed();
            return;
        }
        message(getString(R.string.zh_update_title), getString(R.string.zh_update_site), getString(R.string.zh_later), this::home,
            getString(R.string.zh_open_site), () -> {
                try {
                    startActivity(new Intent(Intent.ACTION_VIEW, android.net.Uri.parse(url)));
                } catch (android.content.ActivityNotFoundException e) {
                    // no browser: the game still plays
                }
                home();
            });
    }

    private void installStatus(Intent intent) {
        int status = intent.getIntExtra(PackageInstaller.EXTRA_STATUS, PackageInstaller.STATUS_FAILURE);
        if (status == PackageInstaller.STATUS_PENDING_USER_ACTION) {
            Intent confirm = intent.getParcelableExtra(Intent.EXTRA_INTENT, Intent.class);
            if (confirm != null && pinToInstaller(confirm)) {
                startActivity(confirm);
                return;
            }
        }
        // Success replaces this process; anything that comes back here did not install.
        if (status != PackageInstaller.STATUS_SUCCESS)
            updateFailed();
    }

    /**
     * This activity is exported, so any app can hand it an INSTALL_STATUS intent with an EXTRA_INTENT of its own
     * choosing. Launch it only when it resolves to the system package installer (the one holder of the privileged
     * INSTALL_PACKAGES permission), pinned to that component, with no URI grants and no selector riding along.
     */
    private boolean pinToInstaller(Intent confirm) {
        PackageManager pm = getPackageManager();
        confirm.setSelector(null);
        confirm.removeFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_WRITE_URI_PERMISSION
            | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION | Intent.FLAG_GRANT_PREFIX_URI_PERMISSION);
        android.content.pm.ResolveInfo ri = pm.resolveActivity(confirm, 0);
        if (ri == null || ri.activityInfo == null)
            return false;
        String pkg = ri.activityInfo.packageName;
        if ((ri.activityInfo.applicationInfo.flags & android.content.pm.ApplicationInfo.FLAG_SYSTEM) == 0
            || pm.checkPermission("android.permission.INSTALL_PACKAGES", pkg) != PackageManager.PERMISSION_GRANTED)
            return false;
        confirm.setComponent(new android.content.ComponentName(pkg, ri.activityInfo.name));
        return true;
    }

    private void updateFailed() {
        if (prefs == null)
            return;
        message(getString(R.string.zh_update_title), getString(R.string.zh_err_update), null, null,
            getString(R.string.zh_play), this::home);
    }

    /** 3. The game files: present, or the scan screen. */
    private void files() {
        if (Transfer.complete(root, prefs))
            syncData();
        else
            showScan();
    }

    private void startGame() {
        startGame(null);
    }

    /** Starts the game, on the online login of that server when online is the server's switches. */
    private void startGame(String online) {
        launchArgs = online;
        // Once, before the first game: the notice a network match shows while it plays on behind another app
        // (MatchKeepAliveService). Refused, the match still plays on; only the notice is hidden.
        if (prefs != null && !prefs.getBoolean("askedNotifications", false)
            && checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED) {
            prefs.edit().putBoolean("askedNotifications", true).apply();
            requestPermissions(new String[] { Manifest.permission.POST_NOTIFICATIONS }, NOTIFICATIONS);
            return;
        }
        Intent game = new Intent(this, ZeroHourActivity.class);
        String args = testArgs();
        if (online != null)
            args = args != null ? args + " " + online : online;
        if (args != null)
            game.putExtra("args", args);
        startActivity(game);
        finish();
    }

    /** A test run's own switches (adb shell am start ... --es args "-autoskirmish 2"); such a run skips the home screen. */
    private String testArgs() {
        return getIntent() != null ? getIntent().getStringExtra("args") : null;
    }

    // ---------------------------------------------------------------------------------- home

    private String launchArgs;
    private boolean homeShown;
    // the footage behind every panel, clear round it and blurred under it (its Frost)
    private Battle battle;
    private volatile List<Servers.Server> servers;
    private volatile boolean serversAsked;
    private Servers.Server server;

    /**
     * 5. Home, once the files and the data are in, as the desktop launcher's menu: PLAY always, offline too; with a
     * connection the newer APK's UPDATE beside it when there is one, else ONLINE on the server named under it, which
     * opens the server list. An old build is refused by every game server, so ONLINE waits for the update.
     */
    private void home() {
        if (testArgs() != null) {
            startGame();
            return;
        }
        if (list != null && update == null && !serversAsked) {
            serversAsked = true;
            new Thread(() -> {
                List<Servers.Server> found = Servers.load(LauncherActivity.this);
                runOnUiThread(() -> {
                    servers = found;
                    serversAnswered = true;
                    if (homeShown && panel != null)
                        home();
                });
            }, "zh-servers").start();
        }
        newPanel(getString(R.string.zh_app_name),
            "v" + installedVersion + " · " + getString(list == null ? R.string.zh_offline : update != null ? R.string.zh_update_out : R.string.zh_up_to_date));
        homeShown = true;
        panelFits = true;
        placePanel();
        LinearLayout blocks = new LinearLayout(this);
        blocks.setOrientation(LinearLayout.VERTICAL);
        android.widget.ScrollView scroll = new android.widget.ScrollView(this);
        scroll.addView(blocks);
        panel.addView(scroll, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1));

        if (update != null)
            blocks.addView(homeBlock(getString(R.string.zh_update_title),
                getString(R.string.zh_update_body, update.version, Transfer.size(update.size)), null,
                getString(R.string.zh_update), true, () -> downloadUpdate(update)), homeRow());

        blocks.addView(homeBlock(getString(R.string.zh_offline_title), getString(R.string.zh_offline_modes), null,
            getString(R.string.zh_start), true, this::startGame), homeRow());

        // An old build is refused by every game server, and without internet there is none to reach.
        boolean onlineOpen = list != null && update == null;
        View line = onlineOpen ? serverLine() : null;
        String why = list == null ? getString(R.string.zh_offline) : update != null ? getString(R.string.zh_online_needs_update) : null;
        LinearLayout online = homeBlock(getString(R.string.zh_online_title), why != null ? why : getString(R.string.zh_online_modes), line,
            getString(R.string.zh_connect), true, () -> {
                if (server == null)
                    return;
                prefs.edit().putString("onlineServer", server.name).apply();
                startGame(Servers.launchArguments(server));
            });
        ((Look.Key) online.getTag()).setEnabled(onlineOpen && server != null);
        blocks.addView(online, homeRow());

        // The logs as one zip, for a control problem that cannot be watched live: the engine's
        // log, this app's own system log and the settings that shaped the run.  Right below
        // OFFLINE and ONLINE, where it is looked for.
        blocks.addView(homeBlock(getString(R.string.zh_logs_title), getString(R.string.zh_logs_body), null,
            getString(R.string.zh_logs_share), false, this::shareLogs), homeRow());

        // All files access: with it the game's folder is Documents/ZhReforged, so the player's data,
        // mods, settings and saves survive an uninstall; the game plays without it from its own folder.
        if (!ZeroHourActivity.documentsAllowed())
            blocks.addView(homeBlock(getString(R.string.zh_storage_title), getString(R.string.zh_storage_body), null,
                getString(R.string.zh_storage_grant), false, this::askDocuments), homeRow());
    }

    /** Opens Android's All files access screen for this app, where the player flips the switch. */
    private void askDocuments() {
        try {
            startActivity(new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                Uri.parse("package:" + getPackageName())));
        } catch (ActivityNotFoundException e) {
            try {
                startActivity(new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION));
            } catch (ActivityNotFoundException again) {
                // no such screen: the app keeps its own folder
            }
        }
    }

    /**
     * Zips the game's logs, this app's own system log and the settings of the run, saves the zip
     * in Downloads (and in the game's folder when it is public) and opens the share sheet.
     * Without READ_LOGS Android hands a process only its own log lines, which is exactly the
     * touch trace wanted here.
     */
    private void shareLogs() {
        if (sharingLogs)
            return;
        sharingLogs = true;
        final String stamp = new SimpleDateFormat("yyyyMMdd-HHmmss", Locale.US).format(new Date());
        new Thread(() -> {
            Uri shared = null;
            try {
                File zip = new File(getCacheDir(), "zh-logs-" + stamp + ".zip");
                writeLogsZip(zip);
                shared = publishToDownloads(zip, stamp);
                // one for the phone's own file manager, when the folder is public
                if (ZeroHourActivity.documentsAllowed()) {
                    try (OutputStream out = new FileOutputStream(new File(root, zip.getName()));
                         InputStream in = new FileInputStream(zip)) {
                        copy(in, out);
                    } catch (IOException e) {
                        // the Downloads copy is still there
                    }
                }
            } catch (Exception e) {
                // nothing to share: the toast below says so
            }
            final Uri uri = shared;
            runOnUiThread(() -> {
                sharingLogs = false;
                if (uri == null) {
                    Toast.makeText(this, R.string.zh_logs_failed, Toast.LENGTH_SHORT).show();
                    return;
                }
                Intent send = new Intent(Intent.ACTION_SEND);
                send.setType("application/zip");
                send.putExtra(Intent.EXTRA_STREAM, uri);
                send.putExtra(Intent.EXTRA_SUBJECT, "Zero Hour Reforged logs");
                send.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
                startActivity(Intent.createChooser(send, getString(R.string.zh_logs_share)));
            });
        }, "zh-logs").start();
    }

    private void writeLogsZip(File zip) throws IOException {
        File userData = new File(root, USER_DATA);
        try (ZipOutputStream out = new ZipOutputStream(new BufferedOutputStream(new FileOutputStream(zip)))) {
            File[] logs = new File(userData, "Logs").listFiles();
            if (logs != null) {
                for (File f : logs) {
                    if (f.isFile())
                        addToZip(out, f, "Logs/" + f.getName());
                }
            }
            File options = new File(userData, "Options.ini");
            if (options.isFile())
                addToZip(out, options, "Options.ini");

            Process p = new ProcessBuilder("logcat", "-d", "-v", "time").redirectErrorStream(true).start();
            java.io.ByteArrayOutputStream buffer = new java.io.ByteArrayOutputStream();
            copy(p.getInputStream(), buffer);
            try {
                p.waitFor();
            } catch (InterruptedException e) {
                Thread.currentThread().interrupt();
            }
            String logText = buffer.toString("UTF-8");
            addBytes(out, "logcat.txt", logText.getBytes(StandardCharsets.UTF_8));
            // the same log cut down to the lines that matter for touch and online, so they can
            // be read without hunting through everything else the phone wrote
            StringBuilder wanted = new StringBuilder();
            for (String line : logText.split("\n")) {
                if (line.contains("gxtouch") || line.contains("zh-launcher"))
                    wanted.append(line).append('\n');
            }
            addBytes(out, "touch-online.txt", wanted.toString().getBytes(StandardCharsets.UTF_8));

            StringBuilder settings = new StringBuilder();
            for (Map.Entry<String, ?> entry : prefs.getAll().entrySet())
                settings.append(entry.getKey()).append(" = ").append(entry.getValue()).append('\n');
            addBytes(out, "prefs.txt", settings.toString().getBytes(StandardCharsets.UTF_8));

            String info = "package " + getPackageName() + "\n"
                + "version " + installedVersion + " (" + installedCode + ")\n"
                + "device " + android.os.Build.MANUFACTURER + " " + android.os.Build.MODEL
                + " sdk " + android.os.Build.VERSION.SDK_INT + "\n"
                + "root " + root.getAbsolutePath() + "\n"
                + "documents " + ZeroHourActivity.documentsAllowed() + "\n";
            addBytes(out, "info.txt", info.getBytes(StandardCharsets.UTF_8));
        }
    }

    private static void addBytes(ZipOutputStream out, String name, byte[] bytes) throws IOException {
        out.putNextEntry(new ZipEntry(name));
        out.write(bytes);
        out.closeEntry();
    }

    private static void addToZip(ZipOutputStream out, File file, String name) throws IOException {
        try (InputStream in = new FileInputStream(file)) {
            out.putNextEntry(new ZipEntry(name));
            copy(in, out);
            out.closeEntry();
        }
    }

    private static void addToZip(ZipOutputStream out, InputStream in, String name) throws IOException {
        try (InputStream stream = in) {
            out.putNextEntry(new ZipEntry(name));
            copy(stream, out);
            out.closeEntry();
        }
    }

    private static void copy(InputStream in, OutputStream out) throws IOException {
        byte[] buffer = new byte[65536];
        for (int n; (n = in.read(buffer)) > 0; )
            out.write(buffer, 0, n);
    }

    /** Puts the zip in Downloads and returns the URI the share sheet hands out. */
    private Uri publishToDownloads(File zip, String stamp) throws IOException {
        ContentValues values = new ContentValues();
        values.put(MediaStore.MediaColumns.DISPLAY_NAME, "zh-logs-" + stamp + ".zip");
        values.put(MediaStore.MediaColumns.MIME_TYPE, "application/zip");
        values.put(MediaStore.MediaColumns.RELATIVE_PATH, Environment.DIRECTORY_DOWNLOADS);
        Uri uri = getContentResolver().insert(MediaStore.Downloads.EXTERNAL_CONTENT_URI, values);
        if (uri == null)
            return null;
        try (OutputStream out = getContentResolver().openOutputStream(uri);
             InputStream in = new FileInputStream(zip)) {
            copy(in, out);
        }
        return uri;
    }

    private LinearLayout.LayoutParams homeRow() {
        return row(ViewGroup.LayoutParams.MATCH_PARENT, -1, HOME_GAP);
    }

    private static final float HOME_GAP = 14, BLOCK_PAD = 16, BLOCK_KEY_WIDTH = 132;

    /**
     * One way to play as a box of its own: its name and what it holds on the left, its key on the right, and under
     * them an extra row (the server) when there is one. The keys say different verbs, START and CONNECT, so the
     * two boxes never read as the same PLAY.
     */
    private LinearLayout homeBlock(String title, String about, View extra, String keyLabel, boolean primary, Runnable action) {
        LinearLayout block = new LinearLayout(this);
        block.setOrientation(LinearLayout.VERTICAL);
        block.setPadding(look.px(BLOCK_PAD), look.px(BLOCK_PAD), look.px(BLOCK_PAD), look.px(BLOCK_PAD));
        block.setBackground(look.outline(Look.FRAME));
        LinearLayout top = new LinearLayout(this);
        top.setGravity(Gravity.CENTER_VERTICAL);
        LinearLayout words = new LinearLayout(this);
        words.setOrientation(LinearLayout.VERTICAL);
        words.addView(look.caps(this, title, 20, Look.WHITE), wrap());
        TextView aboutText = look.text(this, about, Look.BODY, Look.MUTED, false);
        aboutText.setSingleLine(false);
        aboutText.setMaxLines(2);
        words.addView(aboutText, row(ViewGroup.LayoutParams.MATCH_PARENT, -1, 4));
        top.addView(words, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
        Look.Key key = look.key(this, keyLabel, primary, false);
        key.setOnClickListener(v -> action.run());
        // narrower than a foot's primary key, so the box's words keep one line
        LinearLayout.LayoutParams keyParams = new LinearLayout.LayoutParams(look.px(BLOCK_KEY_WIDTH), look.px(Look.KEY));
        keyParams.leftMargin = look.px(Look.GAP * 2);
        top.addView(key, keyParams);
        block.setTag(key); // the caller enables or dims it
        block.addView(top);
        if (extra != null)
            block.addView(extra, row(ViewGroup.LayoutParams.MATCH_PARENT, Look.KEY, 12));
        return block;
    }

    /** The server ONLINE starts: its name, players and ping, or why there is none; a tap opens the list. */
    private View serverLine() {
        List<Servers.Server> known = servers;
        if (known != null && (server == null || !known.contains(server)))
            server = Servers.pick(known, prefs.getString("onlineServer", null));
        LinearLayout line = new LinearLayout(this);
        line.setGravity(Gravity.CENTER_VERTICAL);
        line.setPadding(look.px(16), 0, look.px(16), 0);
        line.setBackground(look.outline(server != null ? Look.EDGE : Look.FRAME));
        line.addView(look.caps(this, getString(R.string.zh_server), Look.SMALL, Look.ACTIVE), wrap());
        String text = known == null && !serversAnswered ? getString(R.string.zh_servers_asking)
            : server == null ? getString(R.string.zh_servers_none)
            : serverText(server);
        TextView label = look.text(this, text, Look.BODY, server != null ? Look.WHITE : Look.MUTED, false);
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1);
        p.leftMargin = look.px(16);
        line.addView(label, p);
        if (known != null && !known.isEmpty()) {
            line.addView(look.text(this, "›", 28, Look.EDGE_LIT, true), wrap());
            line.setOnClickListener(v -> showServers());
        }
        return line;
    }

    private volatile boolean serversAnswered;

    private String serverText(Servers.Server s) {
        String ping = s.ping >= 0 ? getString(R.string.zh_ping, s.ping) : getString(R.string.zh_no_answer);
        String region = s.region.isEmpty() ? "" : " · " + s.region;
        return s.name + region + " · " + getResources().getQuantityString(R.plurals.zh_players, s.players, s.players) + " · " + ping;
    }

    /** Every server the site lists, the picked one lit; a tap on one that answers picks it and goes back home. */
    private void showServers() {
        newPanel(getString(R.string.zh_servers_title), null);
        LinearLayout rows = new LinearLayout(this);
        rows.setOrientation(LinearLayout.VERTICAL);
        android.widget.ScrollView scroll = new android.widget.ScrollView(this);
        scroll.addView(rows);
        panel.addView(scroll, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1));
        ((LinearLayout.LayoutParams) scroll.getLayoutParams()).topMargin = look.px(12);
        for (final Servers.Server s : servers) {
            boolean usable = s.online && s.ping >= 0;
            LinearLayout row = new LinearLayout(this);
            row.setGravity(Gravity.CENTER_VERTICAL);
            row.setPadding(look.px(16), 0, look.px(16), 0);
            row.setBackground(look.outline(s == server ? Look.EDGE_LIT : Look.FRAME));
            LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1);
            row.addView(look.text(this, s.name + (s.region.isEmpty() ? "" : " · " + s.region), Look.BODY,
                usable ? Look.WHITE : Look.MUTED, true), p);
            row.addView(look.text(this, getResources().getQuantityString(R.plurals.zh_players, s.players, s.players), Look.BODY, Look.SOFT, false), wrap());
            TextView ping = look.text(this, !s.online ? getString(R.string.zh_server_down)
                : s.ping >= 0 ? getString(R.string.zh_ping, s.ping) : getString(R.string.zh_no_answer), Look.BODY,
                usable ? Look.ACTIVE : Look.MUTED, false);
            ping.setGravity(Gravity.END);
            ping.setMinWidth(look.px(110));
            row.addView(ping, wrap());
            if (usable)
                row.setOnClickListener(v -> {
                    server = s;
                    home();
                });
            rows.addView(row, row(ViewGroup.LayoutParams.MATCH_PARENT, Look.KEY, rows.getChildCount() == 0 ? 0 : Look.GAP));
        }
        LinearLayout foot = foot();
        addKey(foot, getString(R.string.zh_back), false, false, this::home);
        foot.addView(spacer());
        panel.addView(foot, row(ViewGroup.LayoutParams.MATCH_PARENT, Look.PRIMARY_KEY, 12));
    }

    // ---------------------------------------------------------------------------------- layout

    /**
     * One panel at the right over the footage, as the desktop launcher's menu stands (the owner's 2026-12-05 call:
     * the launcher's screens need not fill the screen, the game's touch sheets still do): PANEL_SHARE of the width,
     * never under PANEL_MIN u nor wider than the safe area, the cutout and 36 u at the right, PANEL_MARGIN u off the
     * top and the foot. Home only stands as tall as its boxes (panelFits; the owner, same day). Its Frost follows
     * the box the panel takes once it is laid out (followPanel).
     */
    private void placePanel() {
        if (panel == null)
            return;
        int safe = screenWidth - sideInset(insetLeft) - sideInset(insetRight);
        int width = Math.min(safe, Math.max(look.px(PANEL_MIN), Math.round(screenWidth * PANEL_SHARE)));
        FrameLayout.LayoutParams p = (FrameLayout.LayoutParams) panel.getLayoutParams();
        p.width = width;
        p.height = panelFits ? ViewGroup.LayoutParams.WRAP_CONTENT : ViewGroup.LayoutParams.MATCH_PARENT;
        p.gravity = Gravity.END | Gravity.TOP;
        p.rightMargin = sideInset(insetRight);
        p.topMargin = Math.max(insetTop, look.px(PANEL_MARGIN));
        p.bottomMargin = Math.max(insetBottom, look.px(PANEL_MARGIN));
        panel.setLayoutParams(p);
    }

    /** The Frost takes the panel's laid-out box, so a panel as tall as its content is blurred no further. */
    private void followPanel(View laidOut) {
        if (frost == null || laidOut != panel)
            return;
        FrameLayout.LayoutParams f = (FrameLayout.LayoutParams) frost.getLayoutParams();
        if (f.width == laidOut.getWidth() && f.height == laidOut.getHeight() && f.leftMargin == laidOut.getLeft() && f.topMargin == laidOut.getTop())
            return;
        f.width = laidOut.getWidth();
        f.height = laidOut.getHeight();
        f.gravity = Gravity.START | Gravity.TOP;
        f.leftMargin = laidOut.getLeft();
        f.topMargin = laidOut.getTop();
        frost.setLayoutParams(f);
    }

    private boolean panelFits;

    private int sideInset(int cutout) {
        return Math.max(cutout, look.px(Look.INSET));
    }

    /** The panel's inner width in px: its box less the body's 24 u at each side. */
    private int bodyWidth() {
        int safe = screenWidth - sideInset(insetLeft) - sideInset(insetRight);
        int width = Math.min(safe, Math.max(look.px(PANEL_MIN), Math.round(screenWidth * PANEL_SHARE)));
        return width - 2 * look.px(PAD_SIDE);
    }

    // The sheet's measures: the body 24 u in from the sides, the key row 16 u off the foot.
    private static final float PAD_SIDE = 24, PAD_TOP = 20, PAD_FOOT = 16;
    private static final float PANEL_SHARE = 0.56f, PANEL_MIN = 440, PANEL_MARGIN = 24, FROST_BLUR = 6;
    private static final int PANEL_GLASS = 0x80000000;
    private Battle.Frost frost;

    /** A new panel with the title and its line; returns it for the body to go under. */
    private LinearLayout newPanel(String title, String subtitle) {
        if (scanner != null) {
            scanner.stop();
            scanner = null;
        }
        for (int i = screen.getChildCount() - 1; i >= 0; i--)
            if (screen.getChildAt(i) != battle && screen.getChildAt(i) != frost)
                screen.removeViewAt(i);
        if (battle == null) {
            battle = new Battle(this);
            screen.addView(battle, 0, new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
            frost = battle.frost(FROST_BLUR * look.u);
            screen.addView(frost, 1, new FrameLayout.LayoutParams(0, 0));
        }
        homeShown = false;
        panelFits = false;
        panel = new LinearLayout(this);
        panel.setOrientation(LinearLayout.VERTICAL);
        panel.addOnLayoutChangeListener((v, l, t, r, b, ol, ot, or, ob) -> followPanel(v));
        panel.setBackground(look.panel(PANEL_GLASS));
        panel.setPadding(look.px(PAD_SIDE), look.px(PAD_TOP), look.px(PAD_SIDE), look.px(PAD_FOOT));
        screen.addView(panel, new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        placePanel();
        panel.addView(look.caps(this, title, Look.TITLE, Look.WHITE), wrap());
        if (subtitle != null)
            panel.addView(look.text(this, subtitle, Look.BODY, Look.MUTED, false), row(ViewGroup.LayoutParams.WRAP_CONTENT, -1, 6));
        panel.addView(look.rule(this), row(ViewGroup.LayoutParams.MATCH_PARENT, 1, 10));
        return panel;
    }

    private LinearLayout.LayoutParams wrap() {
        return new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
    }

    /** width in px or a LayoutParams constant; height in u (-1 for wrap); top margin in u. */
    private LinearLayout.LayoutParams row(int width, float height, float top) {
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(width, height < 0 ? ViewGroup.LayoutParams.WRAP_CONTENT : look.px(height));
        p.topMargin = look.px(top);
        return p;
    }

    private View spacer() {
        View v = new View(this);
        v.setLayoutParams(new LinearLayout.LayoutParams(0, 0, 1));
        return v;
    }

    /** The foot: a word or a secondary key on the left, the main key on the right. */
    private LinearLayout foot() {
        LinearLayout foot = new LinearLayout(this);
        foot.setOrientation(LinearLayout.HORIZONTAL);
        foot.setGravity(Gravity.CENTER_VERTICAL);
        return foot;
    }

    private Look.Key addKey(LinearLayout foot, String label, boolean primary, boolean chevron, final Runnable action) {
        Look.Key key = look.key(this, label, primary, chevron);
        key.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                action.run();
            }
        });
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, look.px(Look.PRIMARY_KEY));
        if (foot.getChildCount() > 0)
            p.leftMargin = look.px(Look.GAP * 2);
        foot.addView(key, p);
        return key;
    }

    /** A question or a state: title, one line, the secondary key bottom left and the main key bottom right. */
    private void message(String title, String body, String no, Runnable onNo, String yes, Runnable onYes) {
        newPanel(title, null);
        if (body != null) {
            TextView t = look.text(this, body, Look.BODY, Look.SOFT, false);
            t.setSingleLine(false);
            t.setMaxLines(3);
            panel.addView(t, row(ViewGroup.LayoutParams.MATCH_PARENT, -1, 24));
        }
        panel.addView(spacer());
        LinearLayout foot = foot();
        if (no != null)
            addKey(foot, no, false, false, onNo);
        foot.addView(spacer());
        if (yes != null)
            addKey(foot, yes, true, false, onYes);
        panel.addView(foot, row(ViewGroup.LayoutParams.MATCH_PARENT, Look.PRIMARY_KEY, 0));
    }

    // ---------------------------------------------------------------------------------- scan screen

    private void showScan() {
        newPanel(getString(R.string.zh_files_title), getString(R.string.zh_files_sub));
        LinearLayout body = new LinearLayout(this);
        body.setOrientation(LinearLayout.HORIZONTAL);
        panel.addView(body, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1));
        ((LinearLayout.LayoutParams) body.getLayoutParams()).topMargin = look.px(12);

        // the viewfinder: the SCAN key until the player taps it, then the camera
        FrameLayout finder = new FrameLayout(this);
        finder.setBackgroundColor(0xFF22242A);
        finder.setForeground(look.outline(Look.FRAME));
        // 300 u on a phone; on a 16:10 or 4:3 tablet no more than 40% of the body, so the steps keep their words.
        body.addView(finder, new LinearLayout.LayoutParams(Math.min(look.px(300), bodyWidth() * 2 / 5), ViewGroup.LayoutParams.MATCH_PARENT));
        preview = new TextureView(this);
        preview.setVisibility(View.GONE);
        finder.addView(preview, new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        finder.addView(look.corners(this), new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        scanKey = look.key(this, getString(R.string.zh_scan), true, false);
        scanKey.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                scan();
            }
        });
        finder.addView(scanKey, new FrameLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, look.px(Look.PRIMARY_KEY), Gravity.CENTER));
        scanStatus = look.text(this, "", Look.SMALL, Look.WHITE, false);
        scanStatus.setGravity(Gravity.CENTER);
        FrameLayout.LayoutParams sp = new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT,
            Gravity.BOTTOM);
        sp.bottomMargin = look.px(10);
        finder.addView(scanStatus, sp);

        // the steps, the Wi-Fi line, the typed address
        LinearLayout steps = new LinearLayout(this);
        steps.setOrientation(LinearLayout.VERTICAL);
        LinearLayout.LayoutParams stepsParams = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 1);
        stepsParams.leftMargin = look.px(34);
        body.addView(steps, stepsParams);
        int[] words = { R.string.zh_step_1, R.string.zh_step_2, R.string.zh_step_3 };
        // The PC launcher's three steps seen from the phone, step 3 lit: the one done here.
        for (int i = 0; i < 3; i++) {
            LinearLayout line = new LinearLayout(this);
            line.setGravity(Gravity.CENTER_VERTICAL);
            line.addView(look.step(this, i + 1, i == 2), new LinearLayout.LayoutParams(look.px(52), look.px(52)));
            TextView t = look.text(this, getString(words[i]), 20, i == 2 ? Look.WHITE : Look.SOFT, i == 2);
            LinearLayout.LayoutParams tp = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1);
            tp.leftMargin = look.px(16);
            line.addView(t, tp);
            steps.addView(line, row(ViewGroup.LayoutParams.MATCH_PARENT, 52, i == 0 ? 0 : 14));
        }
        steps.addView(look.text(this, getString(R.string.zh_same_wifi), Look.BODY, Look.MUTED, false),
            row(ViewGroup.LayoutParams.MATCH_PARENT, -1, 18));

        addressRow = new LinearLayout(this);
        addressRow.setGravity(Gravity.CENTER_VERTICAL);
        addressRow.setVisibility(View.GONE);
        address = new EditText(this);
        address.setSingleLine(true);
        address.setHint(R.string.zh_address_hint);
        address.setHintTextColor(Look.MUTED);
        address.setTextColor(Look.WHITE);
        address.setTextSize(android.util.TypedValue.COMPLEX_UNIT_PX, Look.BODY * look.u);
        address.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_URI | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        address.setImeOptions(EditorInfo.IME_ACTION_GO | EditorInfo.IME_FLAG_NO_FULLSCREEN);
        address.setBackground(look.outline(Look.EDGE));
        address.setPadding(look.px(12), 0, look.px(12), 0);
        address.setOnEditorActionListener(new TextView.OnEditorActionListener() {
            @Override
            public boolean onEditorAction(TextView v, int actionId, android.view.KeyEvent event) {
                connect(address.getText().toString());
                return true;
            }
        });
        addressRow.addView(address, new LinearLayout.LayoutParams(0, look.px(Look.KEY), 1));
        addKey(addressRow, getString(R.string.zh_connect), false, false, new Runnable() {
            @Override
            public void run() {
                connect(address.getText().toString());
            }
        }).getLayoutParams().height = look.px(Look.KEY);
        steps.addView(addressRow, row(ViewGroup.LayoutParams.MATCH_PARENT, -1, 16));
        steps.addView(spacer());
        folderNote = look.text(this, "", Look.BODY, Look.ACTIVE, false);
        steps.addView(folderNote, row(ViewGroup.LayoutParams.MATCH_PARENT, -1, 0));

        // The key row runs the panel's whole width under the body, as on every other screen: secondary
        // bottom left, the folder import bottom right, never squeezed by the viewfinder.
        LinearLayout foot = foot();
        addKey(foot, getString(R.string.zh_address), false, false, new Runnable() {
            @Override
            public void run() {
                addressRow.setVisibility(View.VISIBLE);
                address.requestFocus();
                ((android.view.inputmethod.InputMethodManager) getSystemService(INPUT_METHOD_SERVICE))
                    .showSoftInput(address, 0);
            }
        });
        foot.addView(spacer());
        addKey(foot, getString(R.string.zh_folder), false, true, new Runnable() {
            @Override
            public void run() {
                pickFolder();
            }
        });
        panel.addView(foot, row(ViewGroup.LayoutParams.MATCH_PARENT, Look.PRIMARY_KEY, 12));
    }

    private void scan() {
        if (checkSelfPermission(Manifest.permission.CAMERA) != PackageManager.PERMISSION_GRANTED) {
            requestPermissions(new String[] { Manifest.permission.CAMERA }, CAMERA);
            return;
        }
        scanKey.setVisibility(View.GONE);
        preview.setVisibility(View.VISIBLE);
        scanStatus.setText(R.string.zh_scanning);
        scanner = new QrScanner(this, preview, this);
        scanner.start();
    }

    @Override
    public void onRequestPermissionsResult(int requestCode, String[] permissions, int[] results) {
        super.onRequestPermissionsResult(requestCode, permissions, results);
        if (requestCode == NOTIFICATIONS) {
            startGame(launchArgs);
            return;
        }
        if (requestCode != CAMERA || scanKey == null)
            return;
        if (results.length > 0 && results[0] == PackageManager.PERMISSION_GRANTED)
            scan();
        else
            onCameraFailed();
    }

    @Override
    public void onCameraFailed() {
        if (scanStatus == null)
            return;
        if (scanner != null) {
            scanner.stop();
            scanner = null;
        }
        preview.setVisibility(View.GONE);
        scanKey.setVisibility(View.VISIBLE);
        scanStatus.setText(R.string.zh_no_camera);
        addressRow.setVisibility(View.VISIBLE);
    }

    @Override
    public void onCode(String text) {
        connect(text);
    }

    private void connect(String code) {
        Transfer t = Transfer.fromCode(code, root, prefs, this);
        if (t == null) {
            if (scanner != null) {
                scanner.stop();
                scanner = null;
                preview.setVisibility(View.GONE);
                scanKey.setVisibility(View.VISIBLE);
            }
            scanStatus.setText(R.string.zh_err_code);
            return;
        }
        if (scanner != null) {
            scanner.stop();
            scanner = null;
        }
        ((android.view.inputmethod.InputMethodManager) getSystemService(INPUT_METHOD_SERVICE))
            .hideSoftInputFromWindow(screen.getWindowToken(), 0);
        start(t);
    }

    @SuppressWarnings("deprecation")
    private void pickFolder() {
        startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE), PICK_FOLDER);
    }

    @Override
    @SuppressWarnings("deprecation")
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode == PICK_FOLDER && resultCode == RESULT_OK && data != null && data.getData() != null)
            start(Transfer.fromFolder(data.getData(), getContentResolver(), root, prefs, this));
    }

    // ---------------------------------------------------------------------------------- progress screen

    private void start(Transfer t) {
        transfer = t;
        failed = false;
        showProgress(t);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        new Thread(t, "zh-transfer").start();
    }

    /**
     * The PC launcher's send screen seen from the phone: the hero square where the viewfinder was, and beside it
     * one line of state, the big percentage with the speed, the bar, and a meter for each game and the check.
     */
    private void showProgress(Transfer t) {
        newPanel(getString(R.string.zh_files_title), null);
        LinearLayout body = new LinearLayout(this);
        body.setOrientation(LinearLayout.HORIZONTAL);
        panel.addView(body, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1));
        ((LinearLayout.LayoutParams) body.getLayoutParams()).topMargin = look.px(12);
        hero = look.new Hero(this);
        body.addView(hero, new LinearLayout.LayoutParams(Math.min(look.px(300), bodyWidth() * 2 / 5), ViewGroup.LayoutParams.MATCH_PARENT));

        LinearLayout side = new LinearLayout(this);
        side.setOrientation(LinearLayout.VERTICAL);
        LinearLayout.LayoutParams sideParams = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 1);
        sideParams.leftMargin = look.px(34);
        body.addView(side, sideParams);

        status = look.text(this, getString(t.fromPc ? R.string.zh_receiving : R.string.zh_copying_folder), 20, Look.SOFT, false);
        side.addView(status, row(ViewGroup.LayoutParams.MATCH_PARENT, -1, 0));
        LinearLayout figure = new LinearLayout(this);
        figure.setGravity(Gravity.BOTTOM);
        percent = look.text(this, "0%", 56, Look.WHITE, true);
        figure.addView(percent, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
        speed = look.text(this, "", 20, Look.SOFT, false);
        speed.setPadding(0, 0, 0, look.px(8));
        figure.addView(speed, wrap());
        side.addView(figure, row(ViewGroup.LayoutParams.MATCH_PARENT, -1, 4));
        overall = look.new Meter(this, Look.EDGE_LIT);
        side.addView(overall, row(ViewGroup.LayoutParams.MATCH_PARENT, 16, 8));
        LinearLayout under = new LinearLayout(this);
        total = look.text(this, "", Look.BODY, Look.SOFT, false);
        under.addView(total, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
        now = look.text(this, "", Look.BODY, Look.MUTED, false);
        under.addView(now, wrap());
        side.addView(under, row(ViewGroup.LayoutParams.MATCH_PARENT, -1, 8));

        zeroHourState = gameRow(side, getString(R.string.zh_zero_hour), 16);
        zeroHourBar = lastBar;
        generalsState = gameRow(side, getString(R.string.zh_generals), 6);
        generalsBar = lastBar;
        // Both sources hash every file against known-files.json's list.
        shaState = gameRow(side, getString(R.string.zh_sha), 6);
        shaBar = lastBar;
        paint(t);

        LinearLayout foot = foot();
        hint = look.text(this, t.fromPc ? getString(R.string.zh_keep_on) : "", Look.BODY, Look.MUTED, false);
        foot.addView(hint, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
        cancelKey = addKey(foot, getString(R.string.zh_cancel), false, false, new Runnable() {
            @Override
            public void run() {
                if (failed)
                    showScan();
                else
                    transfer.cancelled = true;
            }
        });
        playKey = addKey(foot, getString(R.string.zh_play), false, false, new Runnable() {
            @Override
            public void run() {
                playOrRetry();
            }
        });
        playKey.setEnabled(false);
        panel.addView(foot, row(ViewGroup.LayoutParams.MATCH_PARENT, Look.PRIMARY_KEY, 12));
    }

    private Look.Meter lastBar;

    /** NAME · its bar · how much of it is in. Fixed side columns, so the three bars start and end together. */
    private TextView gameRow(LinearLayout into, String name, float top) {
        LinearLayout line = new LinearLayout(this);
        line.setGravity(Gravity.CENTER_VERTICAL);
        line.addView(look.caps(this, name, Look.SMALL, Look.ACTIVE), new LinearLayout.LayoutParams(look.px(100), ViewGroup.LayoutParams.WRAP_CONTENT));
        lastBar = look.new Meter(this, Look.EDGE);
        line.addView(lastBar, new LinearLayout.LayoutParams(0, look.px(12), 1));
        TextView state = look.text(this, "", Look.SMALL, Look.MUTED, false);
        state.setGravity(Gravity.END);
        LinearLayout.LayoutParams sp = new LinearLayout.LayoutParams(look.px(140), ViewGroup.LayoutParams.WRAP_CONTENT);
        sp.leftMargin = look.px(Look.GAP);
        line.addView(state, sp);
        into.addView(line, row(ViewGroup.LayoutParams.MATCH_PARENT, 26, top));
        return state;
    }

    @Override
    public void onProgress(final Transfer t) {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                if (t == transfer && total != null)
                    paint(t);
            }
        });
    }

    private void paint(Transfer t) {
        long all = Math.max(1, t.totalBytes);
        float fraction = t.doneBytes / (float) all;
        percent.setText(String.format(java.util.Locale.getDefault(), "%d%%", (int) (100 * t.doneBytes / all)));
        overall.set(fraction);
        hero.set(fraction, false, failed);
        if (t.totalBytes > 0)
            total.setText(getString(R.string.zh_total, Transfer.size(t.doneBytes), Transfer.size(t.totalBytes)));
        now.setText(t.doneBytes < t.totalBytes ? t.current : "");
        paintSpeed(t.bytesPerSecond, t.totalBytes - t.doneBytes);
        paintGame(zeroHourState, zeroHourBar, t.zeroHourBytes, t.zeroHourDone);
        paintGame(generalsState, generalsBar, t.generalsBytes, t.generalsDone);
        // A tick only once every file matched known-files.json; an edition not on it shows the count alone.
        boolean allChecked = t.fileCount > 0 && t.checked == t.fileCount;
        shaBar.set(t.fileCount > 0 ? t.checked / (float) t.fileCount : 0);
        shaState.setText((allChecked ? "✓ " : "") + getString(R.string.zh_count, t.checked, t.fileCount));
        shaState.setTextColor(allChecked ? Look.ACTIVE : Look.MUTED);
    }

    private void paintSpeed(double bytesPerSecond, long bytesLeft) {
        if (bytesPerSecond <= 0)
            return;
        long left = (long) (bytesLeft / bytesPerSecond);
        String time = left >= 120 ? getString(R.string.zh_minutes, (int) (left / 60)) : getString(R.string.zh_seconds, (int) left);
        speed.setText(getString(R.string.zh_speed, String.format(java.util.Locale.getDefault(), "%.1f", bytesPerSecond / 1e6), time));
    }

    private void paintGame(TextView state, Look.Meter bar, long bytes, long done) {
        bar.set(bytes > 0 ? done / (float) bytes : 0);
        boolean in = bytes > 0 && done >= bytes;
        state.setText(in ? "✓ " + Transfer.size(bytes) : bytes > 0 ? getString(R.string.zh_total, Transfer.size(done), Transfer.size(bytes)) : "");
        state.setTextColor(in ? Look.ACTIVE : Look.MUTED);
    }

    @Override
    public void onFinished(final Transfer t, final int error, final String detail) {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                if (t != transfer || playKey == null)
                    return;
                getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
                paint(t);
                if (error == -1) {
                    showScan();
                    return;
                }
                if (error != 0) {
                    failed = true;
                    hero.set(t.doneBytes / (float) Math.max(1, t.totalBytes), false, true);
                    status.setText(detail != null ? getString(error, detail) : getString(error));
                    status.setTextColor(Look.WHITE);
                    hint.setText("");
                    cancelKey.setLabel(getString(R.string.zh_back));
                    playKey.setLabel(getString(R.string.zh_retry));
                    playKey.setPrimary(true);
                    playKey.setEnabled(true);
                    return;
                }
                if (!Transfer.complete(root, prefs)) {
                    // A folder brought one game; the other is still to come.
                    showScan();
                    folderNote.setText(R.string.zh_pick_generals);
                    return;
                }
                // Every file in: the PC's green check, here in the menu's lime.
                hero.set(1, true, false);
                status.setText(R.string.zh_all_in);
                status.setTextColor(Look.ACTIVE);
                overall.setFill(Look.ACTIVE);
                speed.setText("");
                now.setText("");
                hint.setText("");
                cancelKey.setVisibility(View.GONE);
                playKey.setPrimary(true);
                playKey.setEnabled(true);
            }
        });
    }

    private void playOrRetry() {
        if (failed)
            start(transfer.again()); // the same source; what is already here is kept or resumed
        else
            files(); // on to the game data
    }

    // ---------------------------------------------------------------------------------- game data

    private GameData data;
    private TextView filesState;
    private Look.Meter filesBar;

    /**
     * 4. The fork's own data in step with this APK's version on the channel (GameData). No list, or no entry for
     * this version, plays with the data that is here; with none here it asks for the connection once.
     */
    private void syncData() {
        final Map<String, String> paths = GameData.paths(this);
        if (paths == null) {
            home(); // a build without the list: the data is pushed by hand
            return;
        }
        final GameData d = GameData.forVersion(this, root, list, installedVersion, this);
        if (d == null) {
            dataOffline();
            return;
        }
        data = d;
        showSplash(getString(R.string.zh_data_checking), null);
        new Thread(() -> {
            int count;
            try {
                count = d.plan(paths);
            } catch (Exception e) {
                count = -1;
            }
            final int n = count;
            runOnUiThread(() -> {
                if (d != data)
                    return;
                if (n == 0)
                    home();
                else if (n < 0)
                    dataOffline();
                else
                    startData(d);
            });
        }, "zh-data-plan").start();
    }

    private void dataOffline() {
        if (GameData.present(root)) {
            home();
            return;
        }
        message(getString(R.string.zh_data_title), getString(R.string.zh_data_needs_net), getString(R.string.zh_play_anyway), this::home,
            getString(R.string.zh_retry), () -> {
                message(getString(R.string.zh_data_title), getString(R.string.zh_checking), null, null, null, null);
                new Thread(() -> {
                    list = Channel.read(LauncherActivity.this);
                    runOnUiThread(this::syncData);
                }, "zh-data-list").start();
            });
    }

    private void startData(GameData d) {
        data = d;
        failed = false;
        showData(d);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        new Thread(d, "zh-data").start();
    }

    /** The transfer screen's layout: the hero square, the state, the percentage and speed, the bar, the files count. */
    private void showData(final GameData d) {
        newPanel(getString(R.string.zh_data_title), null);
        LinearLayout body = new LinearLayout(this);
        body.setOrientation(LinearLayout.HORIZONTAL);
        panel.addView(body, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1));
        ((LinearLayout.LayoutParams) body.getLayoutParams()).topMargin = look.px(12);
        hero = look.new Hero(this);
        body.addView(hero, new LinearLayout.LayoutParams(Math.min(look.px(300), bodyWidth() * 2 / 5), ViewGroup.LayoutParams.MATCH_PARENT));

        LinearLayout side = new LinearLayout(this);
        side.setOrientation(LinearLayout.VERTICAL);
        LinearLayout.LayoutParams sideParams = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 1);
        sideParams.leftMargin = look.px(34);
        body.addView(side, sideParams);

        status = look.text(this, getString(R.string.zh_data_fetching, d.version), 20, Look.SOFT, false);
        side.addView(status, row(ViewGroup.LayoutParams.MATCH_PARENT, -1, 0));
        LinearLayout figure = new LinearLayout(this);
        figure.setGravity(Gravity.BOTTOM);
        percent = look.text(this, "0%", 56, Look.WHITE, true);
        // The percentage keeps its width ("100%" was cut to "10..." beside a long speed); the speed gives way.
        figure.addView(percent, wrap());
        speed = look.text(this, "", 20, Look.SOFT, false);
        speed.setPadding(look.px(16), 0, 0, look.px(8));
        speed.setGravity(Gravity.END);
        figure.addView(speed, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
        side.addView(figure, row(ViewGroup.LayoutParams.MATCH_PARENT, -1, 4));
        overall = look.new Meter(this, Look.EDGE_LIT);
        side.addView(overall, row(ViewGroup.LayoutParams.MATCH_PARENT, 16, 8));
        LinearLayout under = new LinearLayout(this);
        total = look.text(this, "", Look.BODY, Look.SOFT, false);
        under.addView(total, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
        now = look.text(this, "", Look.BODY, Look.MUTED, false);
        now.setSingleLine(true);
        now.setEllipsize(android.text.TextUtils.TruncateAt.START);
        under.addView(now, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
        side.addView(under, row(ViewGroup.LayoutParams.MATCH_PARENT, -1, 8));
        filesState = gameRow(side, getString(R.string.zh_data_files), 16);
        filesBar = lastBar;
        paintData(d);

        LinearLayout foot = foot();
        hint = look.text(this, "", Look.BODY, Look.MUTED, false);
        foot.addView(hint, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
        // Cancel keeps every file already in and plays with what is here; after a failure it reads PLAY ANYWAY.
        cancelKey = addKey(foot, getString(R.string.zh_cancel), false, false, () -> {
            if (failed)
                home();
            else
                d.cancelled = true;
        });
        playKey = addKey(foot, getString(R.string.zh_play), false, false, () -> {
            if (!failed) {
                home();
                return;
            }
            try {
                startData(data.again(this, root));
            } catch (org.json.JSONException e) {
                home();
            }
        });
        playKey.setEnabled(false);
        panel.addView(foot, row(ViewGroup.LayoutParams.MATCH_PARENT, Look.PRIMARY_KEY, 12));
    }

    private void paintData(GameData d) {
        long all = Math.max(1, d.totalBytes);
        float fraction = d.doneBytes / (float) all;
        percent.setText(String.format(java.util.Locale.getDefault(), "%d%%", (int) (100 * d.doneBytes / all)));
        overall.set(fraction);
        hero.set(fraction, false, failed);
        total.setText(getString(R.string.zh_total, Transfer.size(d.doneBytes), Transfer.size(d.totalBytes)));
        now.setText(d.doneBytes < d.totalBytes ? d.current : "");
        paintSpeed(d.bytesPerSecond, d.totalBytes - d.doneBytes);
        filesBar.set(d.fileCount > 0 ? d.filesDone / (float) d.fileCount : 0);
        filesState.setText(getString(R.string.zh_count, d.filesDone, d.fileCount));
    }

    @Override
    public void onProgress(final GameData d) {
        runOnUiThread(() -> {
            if (d == data && filesState != null)
                paintData(d);
        });
    }

    @Override
    public void onFinished(final GameData d, final String failedFile) {
        runOnUiThread(() -> {
            if (d != data || playKey == null)
                return;
            getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
            if (d.cancelled) {
                home();
                return;
            }
            paintData(d);
            if (failedFile != null) {
                failed = true;
                hero.set(d.doneBytes / (float) Math.max(1, d.totalBytes), false, true);
                status.setText(getString(R.string.zh_data_failed, new File(failedFile).getName()));
                status.setTextColor(Look.WHITE);
                status.setSingleLine(false);
                status.setMaxLines(2);
                speed.setText("");
                cancelKey.setLabel(getString(R.string.zh_play_anyway));
                playKey.setLabel(getString(R.string.zh_retry));
                playKey.setPrimary(true);
                playKey.setEnabled(true);
                return;
            }
            hero.set(1, true, false);
            status.setText(R.string.zh_data_done);
            status.setTextColor(Look.ACTIVE);
            overall.setFill(Look.ACTIVE);
            filesState.setTextColor(Look.ACTIVE);
            filesBar.setFill(Look.ACTIVE);
            speed.setText("");
            now.setText("");
            cancelKey.setVisibility(View.GONE);
            playKey.setPrimary(true);
            playKey.setEnabled(true);
        });
    }
}
