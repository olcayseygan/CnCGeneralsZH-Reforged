package io.github.olcayseygan.zerohourreforged;

import android.Manifest;
import android.app.Activity;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageInfo;
import android.content.pm.PackageInstaller;
import android.content.pm.PackageManager;
import android.graphics.Insets;
import android.os.Bundle;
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

import java.io.File;

import org.libsdl.app.R;

/**
 * The launcher's jobs on the phone (docs/plans/ANDROID-PORT.md, "Masaüstü başlatıcısının işleri Android'de"),
 * in the one APK, before the game: the previous run's crash report, sent only when the player says so; a newer
 * APK from the signed channel, offered to the system installer; and on the first run the game's own .big files,
 * from the PC launcher over Wi-Fi or from a folder. When none of them has anything to ask, it goes straight on to
 * ZeroHourActivity. Laid out in the touch unit of ANDROID-TOUCH-MENUS.md: title top left, the main key bottom
 * right, the secondary one bottom left.
 */
public class LauncherActivity extends Activity implements Transfer.Listener, QrScanner.Listener {
    static final String ACTION_INSTALL_STATUS = "io.github.olcayseygan.zerohourreforged.INSTALL_STATUS";
    private static final int PICK_FOLDER = 1, CAMERA = 2, NOTIFICATIONS = 3;
    private static final String USER_DATA = "Command and Conquer Generals Zero Hour Data";

    private Look look;
    private SharedPreferences prefs;
    private File root;
    private FrameLayout screen;
    private LinearLayout panel;
    private int insetLeft, insetTop, insetRight, insetBottom, screenWidth;
    private long installedCode;
    private String installedVersion = "unknown";

    // update check, started at once and waited for after the crash question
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

    // progress screen
    private Transfer transfer;
    private TextView source, speed, total, percent, hint, zeroHourWhat, zeroHourState, generalsWhat, generalsState, shaWhat, shaState;
    private Look.Meter overall, zeroHourBar, generalsBar, shaBar;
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
                    update = Channel.check(LauncherActivity.this, installedCode);
                    updateChecked = true;
                    runOnUiThread(new Runnable() {
                        @Override
                        public void run() {
                            if (waitingForUpdate)
                                offerUpdate();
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
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (scanner != null && preview != null && preview.getVisibility() == View.VISIBLE)
            scanner.start();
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

    /** 2. A newer APK, once the check started in onCreate has answered (a few seconds at most). */
    private void askUpdate() {
        if (updateChecked) {
            offerUpdate();
            return;
        }
        waitingForUpdate = true;
        message(getString(R.string.zh_checking), null, null, null, null, null);
    }

    private void offerUpdate() {
        waitingForUpdate = false;
        final Channel.Update u = update;
        if (u == null || prefs.getLong("updateDeclined", 0) == u.code) {
            files();
            return;
        }
        message(getString(R.string.zh_update_title), getString(R.string.zh_update_body, u.version, Transfer.size(u.size)),
            getString(R.string.zh_later), new Runnable() {
                @Override
                public void run() {
                    prefs.edit().putLong("updateDeclined", u.code).apply();
                    files();
                }
            },
            getString(R.string.zh_update), new Runnable() {
                @Override
                public void run() {
                    downloadUpdate(u);
                }
            });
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
                        if (apk == null || !Channel.install(LauncherActivity.this, apk))
                            updateFailed();
                        // else the installer answers through ACTION_INSTALL_STATUS
                    }
                });
            }
        }, "zh-apk").start();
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
            getString(R.string.zh_play), new Runnable() {
                @Override
                public void run() {
                    files();
                }
            });
    }

    /** 3. The game files: present, or the scan screen. */
    private void files() {
        if (Transfer.complete(root, prefs))
            startGame();
        else
            showScan();
    }

    private void startGame() {
        // Once, before the first game: the notice a network match shows while it plays on behind another app
        // (MatchKeepAliveService). Refused, the match still plays on; only the notice is hidden.
        if (prefs != null && !prefs.getBoolean("askedNotifications", false)
            && checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED) {
            prefs.edit().putBoolean("askedNotifications", true).apply();
            requestPermissions(new String[] { Manifest.permission.POST_NOTIFICATIONS }, NOTIFICATIONS);
            return;
        }
        Intent game = new Intent(this, ZeroHourActivity.class);
        String args = getIntent() != null ? getIntent().getStringExtra("args") : null;
        if (args != null)
            game.putExtra("args", args);
        startActivity(game);
        finish();
    }

    // ---------------------------------------------------------------------------------- layout

    /**
     * The panel is the whole safe area, as the game's touch sheets are (TouchBox::sheet, the owner's
     * 2026-12-04 decision): the OS cutout, never less than the spec's 36 u at the sides, top to bottom
     * inside the cutout, nothing of the backdrop showing between it and the inset.
     */
    private void placePanel() {
        if (panel == null)
            return;
        FrameLayout.LayoutParams p = (FrameLayout.LayoutParams) panel.getLayoutParams();
        p.leftMargin = sideInset(insetLeft);
        p.rightMargin = sideInset(insetRight);
        p.topMargin = insetTop;
        p.bottomMargin = insetBottom;
        panel.setLayoutParams(p);
    }

    private int sideInset(int cutout) {
        return Math.max(cutout, look.px(Look.INSET));
    }

    /** The panel's inner width in px: the safe area less the body's 24 u at each side. */
    private int bodyWidth() {
        return screenWidth - sideInset(insetLeft) - sideInset(insetRight) - 2 * look.px(PAD_SIDE);
    }

    // The sheet's measures: the body 24 u in from the sides, the key row 16 u off the foot.
    private static final float PAD_SIDE = 24, PAD_TOP = 20, PAD_FOOT = 16;

    /** A new panel with the title and its line; returns it for the body to go under. */
    private LinearLayout newPanel(String title, String subtitle) {
        if (scanner != null) {
            scanner.stop();
            scanner = null;
        }
        screen.removeAllViews();
        panel = new LinearLayout(this);
        panel.setOrientation(LinearLayout.VERTICAL);
        panel.setBackground(look.panel());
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
        for (int i = 0; i < 3; i++) {
            LinearLayout line = new LinearLayout(this);
            line.setGravity(Gravity.CENTER_VERTICAL);
            line.addView(look.step(this, i + 1, i == 2), new LinearLayout.LayoutParams(look.px(41), look.px(41)));
            TextView t = look.text(this, getString(words[i]), Look.BODY, i == 2 ? Look.WHITE : Look.SOFT, false);
            LinearLayout.LayoutParams tp = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1);
            tp.leftMargin = look.px(15);
            line.addView(t, tp);
            steps.addView(line, row(ViewGroup.LayoutParams.MATCH_PARENT, 41, i == 0 ? 0 : 15));
        }
        steps.addView(look.text(this, getString(R.string.zh_same_wifi), Look.BODY, Look.MUTED, false),
            row(ViewGroup.LayoutParams.MATCH_PARENT, -1, 20));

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
            startGame();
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

    private void showProgress(Transfer t) {
        newPanel(getString(R.string.zh_files_title), getString(R.string.zh_files_sub));
        LinearLayout top = new LinearLayout(this);
        top.setGravity(Gravity.CENTER_VERTICAL);
        source = look.text(this, t.fromPc ? getString(R.string.zh_copying_from, t.source) : getString(R.string.zh_copying_folder),
            Look.BODY, Look.WHITE, false);
        top.addView(source, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
        speed = look.text(this, "", Look.BODY, Look.MUTED, false);
        top.addView(speed, wrap());
        panel.addView(top, row(ViewGroup.LayoutParams.MATCH_PARENT, -1, 16));

        LinearLayout figure = new LinearLayout(this);
        figure.setGravity(Gravity.BOTTOM);
        total = look.text(this, "", Look.TITLE, Look.WHITE, true);
        figure.addView(total, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
        percent = look.text(this, "", 20, Look.EDGE_LIT, true);
        figure.addView(percent, wrap());
        panel.addView(figure, row(ViewGroup.LayoutParams.MATCH_PARENT, -1, 14));
        overall = look.new Meter(this, Look.EDGE_LIT);
        panel.addView(overall, row(ViewGroup.LayoutParams.MATCH_PARENT, 14, 10));

        TextView[] zh = gameRow(getString(R.string.zh_zero_hour));
        zeroHourWhat = zh[0];
        zeroHourState = zh[1];
        zeroHourBar = lastBar;
        TextView[] gen = gameRow(getString(R.string.zh_generals));
        generalsWhat = gen[0];
        generalsState = gen[1];
        generalsBar = lastBar;
        // Both sources hash every file against known-files.json's list.
        TextView[] sha = gameRow(getString(R.string.zh_sha));
        shaWhat = sha[0];
        shaState = sha[1];
        shaBar = lastBar;

        panel.addView(spacer());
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
        panel.addView(foot, row(ViewGroup.LayoutParams.MATCH_PARENT, Look.PRIMARY_KEY, 0));
    }

    private Look.Meter lastBar;

    /** NAME · what · its bar · its state. */
    private TextView[] gameRow(String name) {
        LinearLayout line = new LinearLayout(this);
        line.setGravity(Gravity.CENTER_VERTICAL);
        // Fixed columns so the three bars start and end together; on a 4:3 tablet the counts column
        // gives way first, to 30% of the body, still wide enough for "23 files · 1.6 GB", and the bar keeps the rest.
        line.addView(look.caps(this, name, Look.SMALL, Look.ACTIVE), new LinearLayout.LayoutParams(look.px(120), ViewGroup.LayoutParams.WRAP_CONTENT));
        TextView what = look.text(this, "", Look.BODY, Look.SOFT, false);
        line.addView(what, new LinearLayout.LayoutParams(Math.min(look.px(250), bodyWidth() * 3 / 10), ViewGroup.LayoutParams.WRAP_CONTENT));
        lastBar = look.new Meter(this, Look.EDGE);
        line.addView(lastBar, new LinearLayout.LayoutParams(0, look.px(12), 1));
        TextView state = look.text(this, "", Look.SMALL, Look.MUTED, false);
        state.setGravity(Gravity.END);
        LinearLayout.LayoutParams sp = new LinearLayout.LayoutParams(look.px(130), ViewGroup.LayoutParams.WRAP_CONTENT);
        sp.leftMargin = look.px(Look.GAP * 2);
        line.addView(state, sp);
        panel.addView(line, row(ViewGroup.LayoutParams.MATCH_PARENT, 36, 8));
        return new TextView[] { what, state };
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
        total.setText(getString(R.string.zh_total, Transfer.size(t.doneBytes), Transfer.size(t.totalBytes)));
        percent.setText(String.format(java.util.Locale.getDefault(), "%d%%", (int) (100 * t.doneBytes / all)));
        overall.set(t.doneBytes / (float) all);
        if (t.bytesPerSecond > 0) {
            long left = (long) ((t.totalBytes - t.doneBytes) / t.bytesPerSecond);
            String time = left >= 120 ? getString(R.string.zh_minutes, (int) (left / 60)) : getString(R.string.zh_seconds, (int) left);
            speed.setText(getString(R.string.zh_speed, String.format(java.util.Locale.getDefault(), "%.1f", t.bytesPerSecond / 1e6), time));
        }
        paintGame(t, zeroHourWhat, zeroHourState, zeroHourBar, t.zeroHourFiles, t.zeroHourBytes, t.zeroHourDone, true);
        paintGame(t, generalsWhat, generalsState, generalsBar, t.generalsFiles, t.generalsBytes, t.generalsDone, false);
        if (shaBar != null) {
            shaWhat.setText(getString(R.string.zh_checked_count, t.checked, t.fileCount));
            shaBar.set(t.fileCount > 0 ? t.checked / (float) t.fileCount : 0);
        }
    }

    private void paintGame(Transfer t, TextView what, TextView state, Look.Meter bar, int files, long bytes, long done, boolean zeroHour) {
        what.setText(getString(R.string.zh_files_size, files, Transfer.size(bytes)));
        bar.set(bytes > 0 ? done / (float) bytes : 0);
        if (bytes > 0 && done >= bytes) {
            // "checked" only once every file matched known-files.json; an edition not on it gets the tick alone.
            state.setText(t.fileCount > 0 && t.checked == t.fileCount ? "✓ " + getString(R.string.zh_checked) : "✓");
            state.setTextColor(Look.ACTIVE);
        } else if (done > 0) {
            state.setText(getString(R.string.zh_now, t.current));
            state.setTextColor(Look.MUTED);
        } else {
            state.setText("");
        }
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
                    hint.setText(detail != null ? getString(error, detail) : getString(error));
                    hint.setTextColor(Look.WHITE);
                    cancelKey.setLabel(getString(R.string.zh_back));
                    failed = true;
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
            startGame();
    }
}
