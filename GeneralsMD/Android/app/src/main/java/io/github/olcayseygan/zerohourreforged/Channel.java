package io.github.olcayseygan.zerohourreforged;

import android.app.PendingIntent;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageInstaller;
import android.os.Build;
import android.util.Base64;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.io.RandomAccessFile;
import java.net.HttpURLConnection;
import java.net.URL;
import java.net.URLEncoder;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.text.SimpleDateFormat;
import java.util.Arrays;
import java.util.Date;
import java.util.Locale;
import java.util.TimeZone;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

import org.libsdl.app.R;

/**
 * The release channel and the crash service, as the desktop launcher talks to them (launcher/update.js,
 * launcher/report.js). Their addresses and the channel's ed25519 key are not in this public source: build-android.sh
 * hands them to Gradle as resources, and an APK built without them checks for nothing and sends nothing.
 *
 * _versions.json and its _versions.json.sig (base64 ed25519 over the file's bytes) are read whole, once a start
 * (read). The newest APK is the first entry of the "android" array, in the shape the site and deploy.js --android
 * give every platform build: {"version":"v4.6.0","folder":"game-android/v4.6.0","files":[{"path":"x.apk",
 * "size":n,"sha256":"hex"}]}. The APK is checked against that sha256 and handed to the system installer, which
 * asks the player as it always does. The game data comes from the same list's "game" entries (GameData).
 * docs/plans/ANDROID-UPDATES.md in the workspace has the whole design.
 */
final class Channel {
    static final class Update {
        String version, name, file, sha256;
        long code, size;
        /** The HTTP status the download was refused with, 0 when it was not: 403 while the site keeps the folder to testers. */
        volatile int refused;
    }

    interface Progress {
        void onBytes(long done, long total);
    }

    private static final Pattern VERSION = Pattern.compile("^v?(\\d+)\\.(\\d+)(?:\\.(\\d+))?");
    // Plain http only on this device, for a test channel served over adb reverse; anything else is https.
    private static final Pattern LOOPBACK = Pattern.compile("^http://(127\\.0\\.0\\.1|localhost)(:\\d+)?/");

    private Channel() {}

    static String channelUrl(Context context) {
        String url = context.getString(R.string.zh_channel_url).trim();
        url = url.endsWith("/") ? url : url + "/";
        return url.startsWith("https://") || LOOPBACK.matcher(url).find() ? url : null;
    }

    /** 4.5.2 -> 40502, the same rule build-android.sh gives the APK's versionCode. */
    static long versionCode(String version) {
        Matcher m = VERSION.matcher(version == null ? "" : version.trim());
        if (!m.find())
            return -1;
        long build = m.group(3) != null ? Long.parseLong(m.group(3)) : 0;
        return Long.parseLong(m.group(1)) * 10000 + Long.parseLong(m.group(2)) * 100 + build;
    }

    /** The signed list, or null: no channel, no network or a bad signature. */
    static JSONObject read(Context context) {
        String channel = channelUrl(context);
        byte[] key = publicKey(context.getString(R.string.zh_channel_pubkey));
        if (channel == null || key == null)
            return null;
        try {
            byte[] manifest = get(channel + "_versions.json", 4 << 20);
            byte[] signature = Base64.decode(new String(get(channel + "_versions.json.sig", 4096), StandardCharsets.US_ASCII).trim(), Base64.DEFAULT);
            return Ed25519.verify(key, manifest, signature) ? new JSONObject(new String(manifest, StandardCharsets.UTF_8)) : null;
        } catch (Exception e) {
            return null;
        }
    }

    /** The newer APK the list offers, or null. */
    static Update check(Context context, JSONObject list, long installedCode) {
        JSONArray android = list != null ? list.optJSONArray("android") : null;
        if (android == null || android.length() == 0)
            return null;
        try {
            JSONObject newest = android.getJSONObject(0);
            JSONArray files = newest.getJSONArray("files");
            for (int i = 0; i < files.length(); i++) {
                JSONObject f = files.getJSONObject(i);
                if (!f.getString("path").toLowerCase(Locale.ROOT).endsWith(".apk"))
                    continue;
                Update u = new Update();
                u.version = newest.getString("version");
                u.code = versionCode(u.version);
                u.name = f.getString("path");
                u.file = newest.getString("folder") + "/" + u.name;
                u.size = f.getLong("size");
                u.sha256 = f.getString("sha256").toLowerCase(Locale.ROOT);
                boolean valid = u.code > installedCode && u.sha256.matches("[0-9a-f]{64}") && u.size > 0
                    && fileUrl(channelUrl(context), u.file) != null;
                return valid ? u : null;
            }
        } catch (Exception e) {
            // a malformed entry offers nothing
        }
        return null;
    }

    /**
     * Where a tester fetches the APK when the channel folder refuses the app: the site's own download route, beside
     * the channel on the same host, which asks for the sign-in.
     */
    static String siteDownload(Context context, Update u) {
        try {
            URL channel = new URL(channelUrl(context));
            return channel.getProtocol() + "://" + channel.getAuthority() + "/download/android/"
                + URLEncoder.encode(u.name, "UTF-8").replace("+", "%20");
        } catch (IOException | NullPointerException e) {
            return null;
        }
    }

    /** The public key as build-android.sh passes it: the PEM's base64 body (SPKI, 44 bytes) or the raw 32. */
    private static byte[] publicKey(String text) {
        try {
            byte[] der = Base64.decode(text.trim(), Base64.DEFAULT);
            return der.length >= 32 ? Arrays.copyOfRange(der, der.length - 32, der.length) : null;
        } catch (IllegalArgumentException e) {
            return null;
        }
    }

    /** A path inside the channel, each segment encoded; null for anything that would step out of it. */
    static String fileUrl(String channel, String path) {
        StringBuilder url = new StringBuilder(channel);
        String[] segments = path.split("[\\\\/]");
        for (int i = 0; i < segments.length; i++) {
            String s = segments[i];
            if (s.isEmpty() || s.equals(".") || s.equals("..") || s.contains(":"))
                return null;
            try {
                url.append(i > 0 ? "/" : "").append(URLEncoder.encode(s, "UTF-8").replace("+", "%20"));
            } catch (java.io.UnsupportedEncodingException e) {
                return null;
            }
        }
        return url.toString();
    }

    /** The APK into the cache, checked against the channel's sha256; null on any failure. */
    static File download(Context context, Update u, Progress progress) {
        File apk = new File(context.getCacheDir(), "update.apk");
        try {
            HttpURLConnection c = (HttpURLConnection) new URL(fileUrl(channelUrl(context), u.file)).openConnection();
            c.setConnectTimeout(10000);
            c.setReadTimeout(30000);
            MessageDigest sha = MessageDigest.getInstance("SHA-256");
            long done = 0;
            int status = c.getResponseCode();
            if (status != 200) {
                u.refused = status;
                c.disconnect();
                return null;
            }
            try (InputStream in = c.getInputStream(); OutputStream out = new FileOutputStream(apk)) {
                byte[] buffer = new byte[1 << 16];
                for (int n; (n = in.read(buffer)) > 0;) {
                    out.write(buffer, 0, n);
                    sha.update(buffer, 0, n);
                    done += n;
                    if (done > u.size)
                        return null;
                    progress.onBytes(done, u.size);
                }
            } finally {
                c.disconnect();
            }
            if (done != u.size || !Transfer.hex(sha.digest()).equals(u.sha256)) {
                apk.delete();
                return null;
            }
            return apk;
        } catch (Exception e) {
            apk.delete();
            return null;
        }
    }

    /** Hands the APK to the system installer; the answer comes back to LauncherActivity as ACTION_INSTALL_STATUS. */
    static boolean install(Context context, File apk) {
        PackageInstaller installer = context.getPackageManager().getPackageInstaller();
        PackageInstaller.SessionParams params = new PackageInstaller.SessionParams(PackageInstaller.SessionParams.MODE_FULL_INSTALL);
        params.setAppPackageName(context.getPackageName());
        try {
            int id = installer.createSession(params);
            try (PackageInstaller.Session session = installer.openSession(id)) {
                try (InputStream in = new FileInputStream(apk); OutputStream out = session.openWrite("base.apk", 0, apk.length())) {
                    byte[] buffer = new byte[1 << 16];
                    for (int n; (n = in.read(buffer)) > 0;)
                        out.write(buffer, 0, n);
                    session.fsync(out);
                }
                Intent status = new Intent(context, LauncherActivity.class).setAction(LauncherActivity.ACTION_INSTALL_STATUS);
                PendingIntent pending = PendingIntent.getActivity(context, id, status,
                    PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_MUTABLE);
                session.commit(pending.getIntentSender());
            }
            return true;
        } catch (IOException | RuntimeException e) {
            return false;
        }
    }

    // ---------------------------------------------------------------------------------- crash report

    static final String CRASH_FILE = "ReleaseCrashInfo.txt";
    private static final String LOG_FILE = "DebugLogFile.txt";
    private static final String REPORT_FILE_NAME = "zhreforged-crash-report.txt";
    // As launcher/report.js: the crash file's start, the log's last 400 lines, under the server's 512 KB.
    private static final int CRASH_LIMIT = 32 * 1024, LOG_LIMIT = 64 * 1024, LOG_LINES = 400;

    static String crashUrl(Context context) {
        String url = context.getString(R.string.zh_crash_url).trim();
        return url.startsWith("https://") ? url : null;
    }

    /** The report text, in report.js's layout so the site files it the same way. */
    static String crashReport(File userData, String installedVersion) {
        String crash = readStart(new File(userData, CRASH_FILE), CRASH_LIMIT);
        String log = tailLines(readEnd(new File(userData, LOG_FILE), LOG_LIMIT * 4), LOG_LINES);
        if (log != null && log.length() > LOG_LIMIT)
            log = log.substring(log.length() - LOG_LIMIT);
        SimpleDateFormat iso = new SimpleDateFormat("yyyy-MM-dd'T'HH:mm:ss'Z'", Locale.ROOT);
        iso.setTimeZone(TimeZone.getTimeZone("UTC"));
        return String.join("\r\n",
            "Zero Hour Reforged crash report",
            "Written: " + iso.format(new Date()),
            "",
            "Result: closed with a crash report, exit code unknown",
            "Installed build: " + installedVersion,
            "Started: Android app",
            "Android: " + Build.VERSION.RELEASE + " (API " + Build.VERSION.SDK_INT + ") " + Build.MANUFACTURER + " " + Build.MODEL
                + " " + String.join(",", Build.SUPPORTED_ABIS),
            "",
            "---- " + CRASH_FILE + " ----",
            crash != null ? crash : "(not written)",
            "",
            "---- " + LOG_FILE + ", last " + LOG_LINES + " lines ----",
            log != null ? log : "(not written)",
            "");
    }

    /** POSTs the report as the launcher does: multipart, one "report" file. True on a 2xx. */
    static boolean sendCrash(String url, String report) {
        String boundary = "zhr" + Long.toHexString(System.nanoTime());
        ByteArrayOutputStream body = new ByteArrayOutputStream();
        byte[] head = ("--" + boundary + "\r\nContent-Disposition: form-data; name=\"report\"; filename=\"" + REPORT_FILE_NAME
            + "\"\r\nContent-Type: text/plain\r\n\r\n").getBytes(StandardCharsets.UTF_8);
        body.write(head, 0, head.length);
        byte[] text = report.getBytes(StandardCharsets.UTF_8);
        body.write(text, 0, text.length);
        byte[] tail = ("\r\n--" + boundary + "--\r\n").getBytes(StandardCharsets.UTF_8);
        body.write(tail, 0, tail.length);
        try {
            HttpURLConnection c = (HttpURLConnection) new URL(url).openConnection();
            c.setConnectTimeout(10000);
            c.setReadTimeout(20000);
            c.setDoOutput(true);
            c.setRequestMethod("POST");
            c.setRequestProperty("Content-Type", "multipart/form-data; boundary=" + boundary);
            c.setFixedLengthStreamingMode(body.size());
            try (OutputStream out = c.getOutputStream()) {
                body.writeTo(out);
            }
            int status = c.getResponseCode();
            c.disconnect();
            return status >= 200 && status < 300;
        } catch (IOException e) {
            return false;
        }
    }

    private static String readStart(File file, int limit) {
        if (!file.isFile())
            return null;
        try (InputStream in = new FileInputStream(file)) {
            byte[] buffer = new byte[(int) Math.min(limit, file.length())];
            int got = 0;
            for (int n; got < buffer.length && (n = in.read(buffer, got, buffer.length - got)) > 0;)
                got += n;
            return new String(buffer, 0, got, StandardCharsets.UTF_8);
        } catch (IOException e) {
            return null;
        }
    }

    private static String readEnd(File file, int limit) {
        if (!file.isFile())
            return null;
        try (RandomAccessFile f = new RandomAccessFile(file, "r")) {
            long length = f.length();
            byte[] buffer = new byte[(int) Math.min(limit, length)];
            f.seek(length - buffer.length);
            f.readFully(buffer);
            return new String(buffer, StandardCharsets.UTF_8);
        } catch (IOException e) {
            return null;
        }
    }

    private static String tailLines(String text, int lines) {
        if (text == null)
            return null;
        int at = text.length();
        for (int i = 0; i <= lines && at > 0; i++)
            at = text.lastIndexOf('\n', at - 1);
        return at > 0 ? text.substring(at + 1) : text;
    }

    private static byte[] get(String url, int limit) throws IOException {
        HttpURLConnection c = (HttpURLConnection) new URL(url).openConnection();
        c.setConnectTimeout(3000);
        c.setReadTimeout(5000);
        c.setUseCaches(false);
        try (InputStream in = c.getInputStream()) {
            if (c.getResponseCode() != 200)
                throw new IOException(url + ": HTTP " + c.getResponseCode());
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            byte[] buffer = new byte[16384];
            for (int n; (n = in.read(buffer)) > 0;) {
                out.write(buffer, 0, n);
                if (out.size() > limit)
                    throw new IOException(url + ": too large");
            }
            return out.toByteArray();
        } finally {
            c.disconnect();
        }
    }
}
