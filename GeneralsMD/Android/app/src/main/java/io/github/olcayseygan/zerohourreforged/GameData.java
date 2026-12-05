package io.github.olcayseygan.zerohourreforged;

import android.content.Context;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.HashSet;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.Set;

/**
 * The fork's own data, files/overlay/, kept to the APK's version from the channel as the PC launcher keeps a game
 * folder. Which files and which bytes: assets/overlay.txt, the paths and sha256 build-android.sh staged. Where from:
 * the signed list's game entry of this APK's version, whose folder on the channel holds every one of them, since they
 * are also files of the PC payload (deploy.js --android refuses a release where they are not). A file only comes
 * when the list carries the very bytes the APK names, so a development build is never set back to a release's older
 * copy. A file whose sha256 already matches stays; one that does not downloads to <path>.part, resuming with a Range
 * request, and replaces the old one only once its sha256 matches. A file under overlay/ the APK's list does not name is deleted: a stale
 * loose INI changes the multiplayer INI CRC. overlay-state.json in the app's private folder remembers each file's
 * sha256 by size and modification time, so a start with nothing new hashes nothing.
 */
final class GameData implements Runnable {
    interface Listener {
        void onProgress(GameData data);

        /** failed is the file that would not come, or null when every file is in. */
        void onFinished(GameData data, String failed);
    }

    static final String FOLDER = "overlay";
    private static final String LIST_ASSET = "overlay.txt";
    private static final String STATE_FILE = "overlay-state.json";
    private static final String PART = ".part";
    private static final int ATTEMPTS = 3;
    private static final long PROGRESS_EVERY_MS = 100;

    private static final class Item {
        String path, sha256;
        long size;
    }

    final File overlay;
    final String version;
    private final File stateFile;
    private final String channel, folder;
    private final JSONObject entry;
    private final Listener listener;
    private final List<Item> todo = new ArrayList<>();
    private JSONObject state = new JSONObject();

    volatile long totalBytes, doneBytes;
    volatile int fileCount, filesDone;
    volatile double bytesPerSecond;
    volatile String current = "";
    volatile boolean cancelled;

    private GameData(Context context, File root, JSONObject entry, Listener listener) throws JSONException {
        this.overlay = new File(root, FOLDER);
        this.stateFile = new File(context.getFilesDir(), STATE_FILE);
        this.channel = Channel.channelUrl(context);
        this.entry = entry;
        this.folder = entry.getString("folder");
        this.version = entry.getString("version");
        this.listener = listener;
    }

    /**
     * The files this APK plays with, path to sha256, from build-android.sh's "<sha256>  <path>" lines; null for a
     * build that carries no list (then nothing is kept in step).
     */
    static Map<String, String> paths(Context context) {
        Map<String, String> paths = new LinkedHashMap<>();
        try (BufferedReader in = new BufferedReader(new InputStreamReader(context.getAssets().open(LIST_ASSET), StandardCharsets.UTF_8))) {
            for (String line; (line = in.readLine()) != null;) {
                if (line.length() > 66 && line.charAt(64) == ' ' && line.charAt(65) == ' ')
                    paths.put(line.substring(66), line.substring(0, 64).toLowerCase(Locale.ROOT));
            }
        } catch (IOException e) {
            return null;
        }
        return paths.isEmpty() ? null : paths;
    }

    /** Whether any of the fork's data is here: enough to play when the channel cannot be read. */
    static boolean present(File root) {
        String[] names = new File(root, FOLDER).list();
        return names != null && names.length > 0;
    }

    /** The list's game entry of this APK's version, or null: no list, or the channel no longer lists it. */
    static GameData forVersion(Context context, File root, JSONObject list, String installedVersion, Listener listener) {
        long wanted = Channel.versionCode(installedVersion);
        JSONArray games = list != null ? list.optJSONArray("game") : null;
        if (games == null || wanted <= 0)
            return null;
        try {
            for (int i = 0; i < games.length(); i++) {
                JSONObject game = games.getJSONObject(i);
                if (Channel.versionCode(game.getString("version")) == wanted && game.getJSONArray("files").length() > 0)
                    return new GameData(context, root, game, listener);
            }
        } catch (JSONException e) {
            // a malformed list keeps nothing in step
        }
        return null;
    }

    /** Works out what is missing or changed and removes what the APK does not name. Off the UI thread. */
    int plan(Map<String, String> paths) throws JSONException, IOException {
        Map<String, JSONObject> listed = new HashMap<>();
        JSONArray files = entry.getJSONArray("files");
        for (int i = 0; i < files.length(); i++) {
            JSONObject f = files.getJSONObject(i);
            listed.put(f.getString("path").replace('\\', '/'), f);
        }
        JSONObject known = loadState();
        Set<String> fetching = new HashSet<>();
        for (Map.Entry<String, String> wanted : paths.entrySet()) {
            String path = wanted.getKey();
            File local = new File(overlay, path);
            if (local.isFile() && wanted.getValue().equals(knownSha(local, path, known)))
                continue;
            // Fetched only when the channel holds the very bytes this APK was built with. Anything else (a
            // development build against a release, a file the release lacks) keeps what is here.
            JSONObject f = listed.get(path);
            if (f == null || !wanted.getValue().equals(f.getString("sha256").toLowerCase(Locale.ROOT))
                || Channel.fileUrl(channel, folder + "/" + path) == null)
                continue;
            Item item = new Item();
            item.path = path;
            item.size = f.getLong("size");
            item.sha256 = wanted.getValue();
            todo.add(item);
            fetching.add(path + PART);
            totalBytes += item.size;
        }
        fileCount = todo.size();
        removeStale(overlay, "", paths.keySet(), fetching);
        return fileCount;
    }

    @Override
    public void run() {
        long started = System.nanoTime(), received = 0, lastProgress = 0;
        long completed = 0;
        for (Item item : todo) {
            if (cancelled)
                break;
            current = item.path;
            File target = new File(overlay, item.path);
            File part = new File(target.getPath() + PART);
            File parent = target.getParentFile();
            if (parent != null)
                parent.mkdirs();
            boolean in = false;
            for (int attempt = 0; attempt < ATTEMPTS && !in && !cancelled; attempt++) {
                long have = part.isFile() ? part.length() : 0;
                if (have > item.size) {
                    part.delete();
                    have = 0;
                }
                try {
                    if (have < item.size) {
                        HttpURLConnection c = (HttpURLConnection) new URL(Channel.fileUrl(channel, folder + "/" + item.path)).openConnection();
                        c.setConnectTimeout(10000);
                        c.setReadTimeout(30000);
                        c.setUseCaches(false);
                        c.setRequestProperty("Accept-Encoding", "identity");
                        if (have > 0)
                            c.setRequestProperty("Range", "bytes=" + have + "-");
                        try {
                            int status = c.getResponseCode();
                            boolean append = status == 206 && have > 0
                                && String.valueOf(c.getHeaderField("Content-Range")).startsWith("bytes " + have + "-");
                            if (status == 416 || (status == 206 && !append)) {
                                part.delete();
                                continue;
                            }
                            if (status != 200 && !append)
                                throw new IOException(item.path + ": HTTP " + status);
                            if (!append)
                                have = 0; // the whole file, from its first byte
                            try (InputStream body = c.getInputStream(); OutputStream out = new FileOutputStream(part, append)) {
                                byte[] buffer = new byte[1 << 16];
                                for (int n; (n = body.read(buffer)) > 0 && !cancelled;) {
                                    out.write(buffer, 0, n);
                                    have += n;
                                    received += n;
                                    if (have > item.size)
                                        throw new IOException(item.path + ": longer than the list says");
                                    doneBytes = completed + have;
                                    long now = System.nanoTime();
                                    bytesPerSecond = received / Math.max(1e-3, (now - started) / 1e9);
                                    if (now - lastProgress > PROGRESS_EVERY_MS * 1000000) {
                                        lastProgress = now;
                                        listener.onProgress(this);
                                    }
                                }
                            }
                        } finally {
                            c.disconnect();
                        }
                    }
                    if (have == item.size && item.sha256.equals(sha256(part))) {
                        target.delete();
                        in = part.renameTo(target);
                        if (in)
                            remember(target, item.path, item.sha256, state);
                    } else if (have == item.size) {
                        part.delete(); // whole and wrong: the next try starts from nothing
                    }
                } catch (IOException e) {
                    // dropped: the next try asks for the rest
                }
            }
            if (!in) {
                doneBytes = completed;
                saveState();
                listener.onFinished(this, cancelled ? null : item.path);
                return;
            }
            completed += item.size;
            doneBytes = completed;
            filesDone++;
            listener.onProgress(this);
        }
        saveState();
        listener.onFinished(this, null);
    }

    /** Again from where this one stopped: the same entry, the .part files resumed. */
    GameData again(Context context, File root) throws JSONException {
        GameData d = new GameData(context, root, entry, listener);
        d.todo.addAll(todo.subList(filesDone, todo.size()));
        d.state = state;
        d.fileCount = d.todo.size();
        for (Item item : d.todo)
            d.totalBytes += item.size;
        return d;
    }

    // ---------------------------------------------------------------------------------- state and hashing

    /** The cached sha256 while size and modification time are unchanged, else hashed now; noted in state. */
    private String knownSha(File file, String path, JSONObject known) throws IOException {
        JSONArray k = known.optJSONArray(path);
        if (k != null && k.optLong(0) == file.length() && k.optLong(1) == file.lastModified())
            return remember(file, path, k.optString(2), state);
        return remember(file, path, sha256(file), state);
    }

    private static String remember(File file, String path, String sha, JSONObject into) {
        try {
            into.put(path, new JSONArray().put(file.length()).put(file.lastModified()).put(sha));
        } catch (JSONException e) {
            // only a cache
        }
        return sha;
    }

    private JSONObject loadState() {
        try (InputStream in = new FileInputStream(stateFile)) {
            byte[] bytes = new byte[(int) stateFile.length()];
            int got = 0;
            for (int n; got < bytes.length && (n = in.read(bytes, got, bytes.length - got)) > 0;)
                got += n;
            return new JSONObject(new String(bytes, 0, got, StandardCharsets.UTF_8));
        } catch (IOException | JSONException e) {
            return new JSONObject();
        }
    }

    private void saveState() {
        File temp = new File(stateFile.getPath() + ".new");
        try (OutputStream out = new FileOutputStream(temp)) {
            out.write(state.toString().getBytes(StandardCharsets.UTF_8));
        } catch (IOException e) {
            return;
        }
        temp.renameTo(stateFile);
    }

    private static void removeStale(File dir, String prefix, Set<String> keep, Set<String> fetching) {
        File[] entries = dir.listFiles();
        if (entries == null)
            return;
        for (File f : entries) {
            String path = prefix + f.getName();
            if (f.isDirectory())
                removeStale(f, path + "/", keep, fetching);
            else if (!keep.contains(path) && !fetching.contains(path))
                f.delete();
        }
    }

    static String sha256(File file) throws IOException {
        try (InputStream in = new FileInputStream(file)) {
            MessageDigest sha = MessageDigest.getInstance("SHA-256");
            byte[] buffer = new byte[1 << 16];
            for (int n; (n = in.read(buffer)) > 0;)
                sha.update(buffer, 0, n);
            return Transfer.hex(sha.digest());
        } catch (NoSuchAlgorithmException e) {
            throw new IOException(e);
        }
    }
}
