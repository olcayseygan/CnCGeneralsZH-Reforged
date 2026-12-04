package io.github.olcayseygan.zerohourreforged;

import android.content.ContentResolver;
import android.content.SharedPreferences;
import android.database.Cursor;
import android.net.Uri;
import android.os.StatFs;
import android.provider.DocumentsContract;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.InetAddress;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.util.ArrayList;
import java.util.HashSet;
import java.util.List;
import java.util.Locale;
import java.util.Set;
import java.util.regex.Pattern;

import org.libsdl.app.R;

/**
 * Brings the player's own .big files into the app's data root: Zero Hour's into files/, the base game's into
 * files/ZH_Generals/. Two sources.
 *
 * The PC launcher's "Send to phone" (the contract both sides build to): its QR code reads
 * zhr-transfer://<lan-ip>:<port>/<token>; GET /manifest?t=<token> answers
 * {"version":1,"files":[{"name":"INIZH.big","dir":"","size":123,"sha256":"hex"}, ...]}, GET /file?t=<token>&i=<n>
 * streams file n and honours Range, GET /done?t=<token> ends the session once every file is in, and a wrong token
 * is a 403. Each file lands as <name>.part, resumes from
 * its length after a break, and is renamed only when its sha256 matches the manifest.
 *
 * Or a folder the player picks with the system file picker (SAF): its retail *.big, and a ZH_Generals folder in
 * it if there is one. A folder holding INIZH.big is Zero Hour's, one holding INI.big without it the base game's.
 *
 * run() works on its own thread and reports through the listener from that thread.
 */
final class Transfer implements Runnable {
    interface Listener {
        void onProgress(Transfer transfer);

        /** error 0 means every file is in place. */
        void onFinished(Transfer transfer, int error, String detail);
    }

    static final String BASE_DIR = "ZH_Generals";
    private static final Pattern NAME = Pattern.compile("[A-Za-z0-9 _().-]{1,96}\\.[Bb][Ii][Gg]");
    private static final Pattern SHA256 = Pattern.compile("[0-9a-f]{64}");
    private static final Pattern TOKEN = Pattern.compile("[A-Za-z0-9_-]{4,128}");
    private static final int ATTEMPTS = 4;

    // launcher/lib.js RETAIL_ARCHIVES, lower-cased: every .big a retail install holds. Nothing else is copied, from
    // either source: the game mounts every *.big in its folder, a GenPatcher or another pack's archive there once
    // redefined a science and crashed the INI load, and the fork's own Reforged*.big come with the APK.
    private static final Set<String> RETAIL = new HashSet<>();

    // online/known-files.json "files", "<path> <sha256>": the retail archives as the server knows them. A file
    // counts as checked only on a match. A miss is not refused, since Origin, CD and other language editions are
    // not on it yet; the server's login check is what refuses. Copy the list again when that file grows.
    private static final Set<String> KNOWN = new HashSet<>(), KNOWN_PATHS = new HashSet<>();

    static {
        for (String name : new String[] { "AudioZH", "gensecZH", "INIZH", "MapsZH", "Music", "MusicZH", "PatchData",
            "PatchINI", "PatchWindow", "PatchZH", "ShadersZH", "SpeechZH", "TerrainZH", "TexturesZH", "W3DZH", "WindowZH",
            "Audio", "gensec", "INI", "maps", "Patch", "shaders", "Speech", "Terrain", "Textures", "W3D", "Window" })
            RETAIL.add(name.toLowerCase(Locale.ROOT) + ".big");
        for (String language : new String[] { "English", "German", "German2", "French", "Spanish", "Italian", "Korean",
            "Chinese", "Brazilian", "Polish", "Russian" })
            for (String kind : new String[] { "", "Audio", "Speech", "W3D" }) {
                RETAIL.add((kind + language).toLowerCase(Locale.ROOT) + ".big");
                RETAIL.add((kind + language).toLowerCase(Locale.ROOT) + "zh.big");
            }
        for (String entry : new String[] {
            "audioenglishzh.big 85109b5cb4a5ef75c5fdd1fe1a66957d951f98f028e10e3729dddc2309402914",
            "audiozh.big 6fbd05e43491bfd5f56c9250c3f9c30fc3061cd5867cb912c46486fc78f5e8c7",
            "englishzh.big d3904216ac210a363d9e0e46980c6ef70232046ba713ea137e8a87cbd57a32d6",
            "genseczh.big ac2aaf5536a2f748dc99178aa431280f26d9d85179e6c2abedf5adfabc971b15",
            "inizh.big 1a6d41a7a2cb31e67ad2f868aca9264ad069c275e0074f8a0d970a336071e9a0",
            "mapszh.big 35cc8947f34f363d69f5045b9ac65f6ee164b8d5a382a1f7af213dbc2a744b96",
            "music.big 3f2af9c6dcc2b35852556bdc020c95e43c2f43127c50dbff018e12a2bed6116f",
            "musiczh.big 5aa7b8408e5cf61fd53633f6e6310c76d79e74d75dd3286b6e9b9c718d9c5b5e",
            "patchdata.big 90952433efe55a774ed3f8375b7700b0a16c8206a760b5cdb3d8707a0e66fc0b",
            "patchini.big 16028d315c8c4d279beed15f1836a8998ff5c9a4d0d621d4a3d37213a0d9fe62",
            "patchwindow.big 385767596cf1ff114c530ff73f83d63257c8d509dbcb8ef9f18858b1dcabbc89",
            "patchzh.big 450276fbabd19f79dc0143f70fe755e44a99b22c552bc00c5854fc810e615722",
            "shaderszh.big 6246a6906f93261669c8c19e021c8d3484a6f7449bd5e253c8e998c1a9d31d6e",
            "speechenglishzh.big 5b3c8b1819b1ddfeaf6045a4a5dfb9cb47ad16a508dbf17c317e11b9d310a14f",
            "speechzh.big 4498097a3c294bc638e72e09e967bb417b0c9b171b4eee95e2c6c0bffef68fa2",
            "terrainzh.big 501ef71d12e7a1398800231f2526d47e8e583607f843a2ebcb0c622e26fc73b3",
            "textureszh.big aa975400abd70e45e13eacf4ab22505ea322941dfc492097c68245cd35d4b791",
            "w3denglishzh.big f5d164d1e294f26744e2b87ecfbe13e68affaf5ceb4cf12f43005beb8f54defd",
            "w3dzh.big e308c3aeb49d023ffd98b50400f24643a782a68ac4d2e53171c17fc45d73fdc6",
            "windowzh.big 68b519f28d012cd297fae2663d431a4b0e6e416aa7bb1a57a79e5500ebcc14b4",
            "zh_generals/0!russian.big c92336aa21bb10b66a66a7fc87b7447a276af7f05dece95f18e9b82b19c7dd42",
            "zh_generals/00russian.big cb6d71011070d5e7561f054502c1de002d926a5908e4bd009b43f82e5e4ba1cf",
            "zh_generals/audio.big d522df264149e3e27fd46f027548cc38bd60614a43666555219b7b1d45fb3bad",
            "zh_generals/audioenglish.big 39d67dba96111178fcceefae2bedb2dc65b55b968741162c714b333c0b0f5f2e",
            "zh_generals/audiogerman2.big 6401a761a7a6166f63d7cf081a47b0215ba0ae8b1211eb54b4ab6d690a41e5d6",
            "zh_generals/english.big 218440f15bd2f718c6897f631eeacb8a42378679bcc0a6aa8a9cf83d0798f543",
            "zh_generals/gensec.big b3baa19899073a3b7ef5fe4347137a09a3f0ef5613175538ccd2b641f9734c9a",
            "zh_generals/german2.big 0cd9300e0b89ca65217ead48e95b2d2e08d5098184df41a0ac5bb301dd3c87e6",
            "zh_generals/ini.big bff8d621088b25fd8b041c8acca020a020fabc66f972ab2bd131fc67d905a72c",
            "zh_generals/maps.big 8a241df0c87ea47f6ad992984ea73dabf4f2ac5f96f8924f30bb0bf5fc4ac4d1",
            "zh_generals/music.big c1e162b8a7575d98d9e20c7ef582e3edc96b35e3d071d821b01c5426d3c55450",
            "zh_generals/patch.big 28dc194412f96dc1f66412430cf74f2d89ad0cdabf70d2c8d1179d8e51743494",
            "zh_generals/shaders.big b982d3a99c8fae32a6d07ab0994274c1754a0fb08f69646f96d698b3986fe2a5",
            "zh_generals/speech.big 5106e92a91b1159fd861d5e4475beb6e7e05b0d5ac43d65520e02d89e39e33d4",
            "zh_generals/speechenglish.big b48ede709de86437a9cff23bd27586a03f86e2b009e0773816af48496bb10ae2",
            "zh_generals/speechgerman2.big 65e666e91759407c0a6d61dd76053e8d877a6c8593d65e35176dc4f716e71234",
            "zh_generals/terrain.big 4c203b31ccbf7f4a41ca0288d3e782a356a0f75f3315c05a83d7364e19f86f71",
            "zh_generals/textures.big 1303e92c57c9cf4e24bf85b342bd58799924565796f3a4aef65dd4a9967aad5b",
            "zh_generals/w3d.big 87727b698089cdc32bc378b1746bf315c2a920d5df33cace0d7085e027b67d36",
            "zh_generals/window.big 344f830ce00eabc247524b5e8b1305f10fe8c742a667e238d3a9c1c63fbe6479" }) {
            KNOWN.add(entry);
            KNOWN_PATHS.add(entry.substring(0, entry.indexOf(' ')));
        }
    }

    private static final class Item {
        String name, dir, sha256;
        long size;
        int index;
        Uri document;
    }

    /** The path the way known-files.json writes it: lower case, the base game's under zh_generals/. */
    private static String knownPath(Item item) {
        String name = item.name.toLowerCase(Locale.ROOT);
        return item.dir.isEmpty() ? name : item.dir.toLowerCase(Locale.ROOT) + "/" + name;
    }

    /** A retail archive by name, or a path known-files.json lists (the base game's Russian 0!/00 archives). */
    private static boolean retail(Item item) {
        return RETAIL.contains(item.name.toLowerCase(Locale.ROOT)) || KNOWN_PATHS.contains(knownPath(item));
    }

    /** launcher/transfer.js isBaseGameArchive: no ZH in the name and not one of Zero Hour's unsuffixed four. */
    private static boolean baseGame(String name) {
        String lower = name.toLowerCase(Locale.ROOT);
        return !lower.endsWith("zh.big") && !ZH_UNSUFFIXED.contains(lower);
    }

    private static final Set<String> ZH_UNSUFFIXED = new HashSet<>(java.util.Arrays.asList(
        "music.big", "patchdata.big", "patchini.big", "patchwindow.big"));

    private static boolean known(Item item, String sha256) {
        return KNOWN.contains(knownPath(item) + " " + sha256);
    }

    // What the screen reads. Written by the worker, read by the UI thread; a torn read shows one stale number.
    volatile long totalBytes, doneBytes;
    volatile long zeroHourBytes, zeroHourDone, generalsBytes, generalsDone;
    // checked: files whose sha256 is a retail one known-files.json lists, from either source.
    volatile int zeroHourFiles, generalsFiles, checked, fileCount;
    volatile String current = "";
    volatile double bytesPerSecond;
    volatile boolean cancelled;
    final boolean fromPc;
    final String source;

    private final File root;
    private final SharedPreferences prefs;
    private final Listener listener;
    private final String host, token;
    private final int port;
    private final ContentResolver resolver;
    private final Uri tree;
    private final List<Item> items = new ArrayList<>();
    private long sessionStart, sessionBytes, lastReport;

    private Transfer(File root, SharedPreferences prefs, Listener listener, String host, int port, String token,
        ContentResolver resolver, Uri tree, String source) {
        this.root = root;
        this.prefs = prefs;
        this.listener = listener;
        this.host = host;
        this.port = port;
        this.token = token;
        this.resolver = resolver;
        this.tree = tree;
        this.fromPc = host != null;
        this.source = source;
    }

    /** The QR text or what the player typed: zhr-transfer://ip:port/token, or ip:port/token. Null if neither. */
    static Transfer fromCode(String code, File root, SharedPreferences prefs, Listener listener) {
        if (code == null)
            return null;
        String s = code.trim();
        if (s.toLowerCase(Locale.ROOT).startsWith("zhr-transfer://"))
            s = s.substring("zhr-transfer://".length());
        int slash = s.indexOf('/');
        int colon = slash > 0 ? s.lastIndexOf(':', slash) : -1;
        if (slash < 0 || colon <= 0)
            return null;
        String host = s.substring(0, colon), token = s.substring(slash + 1);
        while (token.endsWith("/"))
            token = token.substring(0, token.length() - 1);
        int port;
        try {
            port = Integer.parseInt(s.substring(colon + 1, slash));
        } catch (NumberFormatException e) {
            return null;
        }
        if (port < 1 || port > 65535 || !TOKEN.matcher(token).matches() || !host.matches("[A-Za-z0-9.-]{1,253}"))
            return null;
        return new Transfer(root, prefs, listener, host, port, token, null, null, host);
    }

    static Transfer fromFolder(Uri tree, ContentResolver resolver, File root, SharedPreferences prefs, Listener listener) {
        return new Transfer(root, prefs, listener, null, 0, null, resolver, tree, "");
    }

    /** The same source once more, after a failure; finished files are kept and a broken one resumes. */
    Transfer again() {
        return new Transfer(root, prefs, listener, host, port, token, resolver, tree, source);
    }

    /** The game can start: both games' INI archives are there and no import was left half done. */
    static boolean complete(File root, SharedPreferences prefs) {
        return new File(root, "INIZH.big").isFile() && new File(new File(root, BASE_DIR), "INI.big").isFile()
            && !prefs.getBoolean("importOpen", false);
    }

    @Override
    public void run() {
        int error;
        String detail = null;
        prefs.edit().putBoolean("importOpen", true).apply();
        try {
            error = fromPc ? listFromPc() : listFromFolder();
            if (error != 0 && !current.isEmpty())
                detail = current;
            if (error == 0) {
                long need = 0;
                for (Item item : items)
                    need += item.size - alreadyHave(item);
                root.mkdirs();
                if (new StatFs(root.getPath()).getAvailableBytes() < need + (64L << 20)) {
                    error = R.string.zh_err_space;
                    detail = size(need);
                }
            }
            sessionStart = System.nanoTime();
            for (int i = 0; error == 0 && i < items.size() && !cancelled; i++) {
                Item item = items.get(i);
                current = item.name;
                error = fetch(item);
                if (error != 0)
                    detail = item.name;
            }
        } catch (IOException e) {
            error = fromPc ? R.string.zh_err_connect : R.string.zh_err_copy;
        }
        if (cancelled && error == 0)
            error = -1;
        // Folder imports finish one game at a time; the screen asks for the other folder if one is missing.
        if (error == 0)
            prefs.edit().putBoolean("importOpen", false).apply();
        listener.onFinished(this, error, detail);
        if (error == 0 && fromPc)
            done(); // after the screen has its answer: a PC gone quiet must not hold up PLAY
    }

    // ---------------------------------------------------------------------------------- the list

    private int listFromPc() throws IOException {
        InetAddress address = InetAddress.getByName(host);
        // Only a machine on this network: the code cannot point the phone at the internet.
        if (!(address.isSiteLocalAddress() || address.isLinkLocalAddress() || address.isLoopbackAddress()))
            return R.string.zh_err_code;
        HttpURLConnection c = open("/manifest?t=" + token);
        try {
            int status = c.getResponseCode();
            if (status == 403)
                return R.string.zh_err_token;
            if (status != 200)
                return R.string.zh_err_connect;
            ByteArrayOutputStream body = new ByteArrayOutputStream();
            try (InputStream in = c.getInputStream()) {
                byte[] buffer = new byte[16384];
                for (int n; (n = in.read(buffer)) > 0;) {
                    body.write(buffer, 0, n);
                    if (body.size() > (1 << 20))
                        return R.string.zh_err_manifest;
                }
            }
            JSONArray files = new JSONObject(new String(body.toByteArray(), StandardCharsets.UTF_8)).getJSONArray("files");
            for (int i = 0; i < files.length(); i++) {
                JSONObject f = files.getJSONObject(i);
                Item item = new Item();
                item.index = i;
                item.name = f.getString("name");
                item.dir = f.optString("dir", "");
                item.size = f.getLong("size");
                item.sha256 = f.getString("sha256").toLowerCase(Locale.ROOT);
                // Names come from another machine: plain .big names into one of the two folders, nothing else.
                if (!NAME.matcher(item.name).matches() || !(item.dir.isEmpty() || item.dir.equals(BASE_DIR))
                    || item.size <= 0 || !SHA256.matcher(item.sha256).matches())
                    return R.string.zh_err_manifest;
                // The launcher sends retail archives only; one that is not is left on the PC all the same.
                if (retail(item))
                    items.add(item);
            }
        } catch (org.json.JSONException e) {
            return R.string.zh_err_manifest;
        } finally {
            c.disconnect();
        }
        if (items.isEmpty())
            return R.string.zh_err_manifest;
        count();
        return 0;
    }

    private int listFromFolder() {
        List<Item> top = children(DocumentsContract.getTreeDocumentId(tree));
        Item baseFolder = null;
        boolean zeroHour = false, generals = false;
        for (Item item : top) {
            if (item.size < 0 && item.name.equalsIgnoreCase(BASE_DIR))
                baseFolder = item;
            zeroHour |= item.name.equalsIgnoreCase("INIZH.big");
            generals |= item.name.equalsIgnoreCase("INI.big");
        }
        if (!zeroHour && !generals)
            return R.string.zh_err_folder;
        // A copied install keeps both games' archives side by side (INIZH.big and INI.big): the base game's go to
        // ZH_Generals all the same, split by name as launcher/transfer.js isBaseGameArchive does, and a
        // ZH_Generals folder beside them is not read twice.
        boolean copied = zeroHour && generals;
        List<Item> base = zeroHour && !copied && baseFolder != null
            ? children(DocumentsContract.getDocumentId(baseFolder.document)) : new ArrayList<>();
        for (Item item : top)
            item.dir = !zeroHour || (copied && baseGame(item.name)) ? BASE_DIR : "";
        for (Item item : base)
            item.dir = BASE_DIR;
        top.addAll(base);
        for (Item item : top) {
            if (item.size < 0 || !NAME.matcher(item.name).matches() || !retail(item))
                continue;
            // A provider that reports no size gives 0, and a copy of 0 bytes would put an empty archive in place.
            if (item.size == 0) {
                current = item.name;
                return R.string.zh_err_check;
            }
            items.add(item);
        }
        count();
        return 0;
    }

    /** A folder's entries; a folder comes back with size -1. */
    private List<Item> children(String documentId) {
        List<Item> out = new ArrayList<>();
        Uri uri = DocumentsContract.buildChildDocumentsUriUsingTree(tree, documentId);
        String[] columns = { DocumentsContract.Document.COLUMN_DOCUMENT_ID, DocumentsContract.Document.COLUMN_DISPLAY_NAME,
            DocumentsContract.Document.COLUMN_MIME_TYPE, DocumentsContract.Document.COLUMN_SIZE };
        try (Cursor cursor = resolver.query(uri, columns, null, null, null)) {
            while (cursor != null && cursor.moveToNext()) {
                Item item = new Item();
                item.document = DocumentsContract.buildDocumentUriUsingTree(tree, cursor.getString(0));
                item.name = cursor.getString(1);
                boolean folder = DocumentsContract.Document.MIME_TYPE_DIR.equals(cursor.getString(2));
                item.size = folder ? -1 : cursor.getLong(3);
                if (item.name != null)
                    out.add(item);
            }
        }
        return out;
    }

    private void count() {
        for (Item item : items) {
            totalBytes += item.size;
            if (item.dir.isEmpty()) {
                zeroHourFiles++;
                zeroHourBytes += item.size;
            } else {
                generalsFiles++;
                generalsBytes += item.size;
            }
        }
        fileCount = items.size();
    }

    // ---------------------------------------------------------------------------------- one file

    private File target(Item item) {
        return item.dir.isEmpty() ? new File(root, item.name) : new File(new File(root, item.dir), item.name);
    }

    private String verifiedKey(Item item) {
        return "sha:" + item.dir + "/" + item.name;
    }

    /** In place from an earlier run and checked then. */
    private boolean verified(Item item) {
        return fromPc && target(item).length() == item.size && item.sha256.equals(prefs.getString(verifiedKey(item), null));
    }

    private long alreadyHave(Item item) {
        File file = target(item);
        if (verified(item))
            return item.size;
        File part = new File(file.getPath() + ".part");
        return fromPc && part.length() <= item.size ? part.length() : 0;
    }

    private int fetch(Item item) throws IOException {
        File file = target(item);
        file.getParentFile().mkdirs();
        // Checked on an earlier run, or put there another way (adb) and the same bytes: kept, not fetched again.
        if (verified(item) || (fromPc && file.length() == item.size && item.sha256.equals(hex(hash(file, sha256()).digest())))) {
            prefs.edit().putString(verifiedKey(item), item.sha256).apply();
            advance(item, item.size, false);
            if (known(item, item.sha256))
                checked++;
            return 0;
        }
        File part = new File(file.getPath() + ".part");
        IOException last = null;
        for (int attempt = 0; attempt < ATTEMPTS && !cancelled; attempt++) {
            try {
                int error = fromPc ? download(item, part) : copy(item, part);
                if (error != 0 || cancelled)
                    return error;
                if (!part.renameTo(file)) {
                    file.delete();
                    if (!part.renameTo(file))
                        return R.string.zh_err_copy;
                }
                if (fromPc)
                    prefs.edit().putString(verifiedKey(item), item.sha256).apply();
                return 0;
            } catch (IOException e) {
                last = e;
                rewind(item);
            }
        }
        if (cancelled)
            return 0;
        throw last != null ? last : new IOException("cancelled");
    }

    /** Takes back what this file counted so far, before a retry counts it again. */
    private long counted;

    private void rewind(Item item) {
        advance(item, -counted, false);
    }

    private int download(Item item, File part) throws IOException {
        long have = part.length();
        if (have > item.size) {
            part.delete();
            have = 0;
        }
        MessageDigest sha = sha256();
        // The bytes already on the phone go into the hash first, so a resumed file is still checked whole.
        if (have > 0)
            hash(part, sha);
        counted = 0;
        advance(item, have, false);
        // A whole .part (the app stopped before the rename) needs no request, only the check below.
        HttpURLConnection c = have < item.size ? open("/file?t=" + token + "&i=" + item.index) : null;
        if (c != null) try {
            if (have > 0)
                c.setRequestProperty("Range", "bytes=" + have + "-");
            int status = c.getResponseCode();
            if (status == 403)
                return R.string.zh_err_token;
            if (status == 200 && have > 0) {
                // No range from this sender: start the file over.
                advance(item, -have, false);
                have = 0;
                sha.reset();
            } else if (status != 200 && status != 206) {
                return R.string.zh_err_connect;
            }
            try (InputStream in = c.getInputStream(); OutputStream out = new FileOutputStream(part, have > 0)) {
                pump(in, out, sha, item, item.size - have);
            }
        } finally {
            c.disconnect();
        }
        if (part.length() != item.size || !hex(sha.digest()).equals(item.sha256)) {
            part.delete();
            advance(item, -counted, false);
            return R.string.zh_err_check;
        }
        // The manifest's hash only proves the bytes crossed whole; checked means the retail file as the server knows it.
        if (known(item, item.sha256))
            checked++;
        report(true);
        return 0;
    }

    private int copy(Item item, File part) throws IOException {
        counted = 0;
        MessageDigest sha = sha256();
        try (InputStream in = resolver.openInputStream(item.document); OutputStream out = new FileOutputStream(part, false)) {
            if (in == null)
                return R.string.zh_err_copy;
            pump(in, out, sha, item, item.size);
        }
        if (!cancelled && known(item, hex(sha.digest())))
            checked++;
        report(true);
        return 0;
    }

    private void pump(InputStream in, OutputStream out, MessageDigest sha, Item item, long expected) throws IOException {
        byte[] buffer = new byte[1 << 16];
        long left = expected;
        for (int n; left > 0 && !cancelled && (n = in.read(buffer, 0, (int) Math.min(buffer.length, left))) > 0;) {
            out.write(buffer, 0, n);
            if (sha != null)
                sha.update(buffer, 0, n);
            left -= n;
            sessionBytes += n;
            advance(item, n, true);
        }
        if (left > 0 && !cancelled)
            throw new IOException("the stream ended " + left + " bytes short");
    }

    private void advance(Item item, long bytes, boolean throttled) {
        counted += bytes;
        doneBytes += bytes;
        if (item.dir.isEmpty())
            zeroHourDone += bytes;
        else
            generalsDone += bytes;
        report(!throttled);
    }

    private void report(boolean now) {
        long t = System.nanoTime();
        if (!now && t - lastReport < 200_000_000L)
            return;
        lastReport = t;
        double seconds = (t - sessionStart) / 1e9;
        if (seconds > 1)
            bytesPerSecond = sessionBytes / seconds;
        listener.onProgress(this);
    }

    // ---------------------------------------------------------------------------------- helpers

    private HttpURLConnection open(String path) throws IOException {
        String literal = host.contains(":") ? "[" + host + "]" : host;
        HttpURLConnection c = (HttpURLConnection) new URL("http", literal, port, path).openConnection();
        c.setConnectTimeout(5000);
        c.setReadTimeout(20000);
        c.setUseCaches(false);
        c.setRequestProperty("Accept-Encoding", "identity");
        return c;
    }

    /** Every file in and checked: the PC ends its session now rather than after a quiet minute. Best effort. */
    private void done() {
        try {
            HttpURLConnection c = open("/done?t=" + token);
            try {
                c.getResponseCode();
            } finally {
                c.disconnect();
            }
        } catch (IOException e) {
            // the PC times the session out by itself
        }
    }

    private static MessageDigest hash(File file, MessageDigest sha) throws IOException {
        try (InputStream in = new FileInputStream(file)) {
            byte[] buffer = new byte[1 << 16];
            for (int n; (n = in.read(buffer)) > 0;)
                sha.update(buffer, 0, n);
        }
        return sha;
    }

    private static MessageDigest sha256() {
        try {
            return MessageDigest.getInstance("SHA-256");
        } catch (java.security.NoSuchAlgorithmException e) {
            throw new IllegalStateException(e);
        }
    }

    static String hex(byte[] bytes) {
        StringBuilder s = new StringBuilder(bytes.length * 2);
        for (byte b : bytes)
            s.append(String.format(Locale.ROOT, "%02x", b & 0xff));
        return s.toString();
    }

    /** 907 MB, 2.13 GB, in the phone's own number format. */
    static String size(long bytes) {
        if (bytes >= 1000L * 1000 * 1000)
            return String.format(Locale.getDefault(), "%.2f GB", bytes / 1e9);
        return String.format(Locale.getDefault(), "%,d MB", Math.round(bytes / 1e6));
    }
}
