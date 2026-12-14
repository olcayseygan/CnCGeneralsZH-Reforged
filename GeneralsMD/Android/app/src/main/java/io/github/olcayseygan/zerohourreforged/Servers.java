package io.github.olcayseygan.zerohourreforged;

import android.content.Context;
import android.util.Log;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.Inet4Address;
import java.net.InetAddress;
import java.net.InetSocketAddress;
import java.net.Socket;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.Future;
import java.util.regex.Pattern;

/**
 * The site's game servers for Play online, as the desktop launcher reads them (launcher/online.js): the list from
 * the site beside the channel, a TCP connect to each online one's own port for its ping, and the one to start on.
 * The site's address is the channel's host, so nothing of it is written here.
 */
final class Servers {
    /** The launcher's log tag: what the online path did, for the shared diagnostics. */
    static final String TAG = "zh-launcher";

    static final class Server {
        String name, region, host;
        int port, players;
        boolean online;
        /** Milliseconds, -1 when it did not answer or was not asked. */
        int ping = -1;
    }

    private static final String SERVERS_PATH = "/api/online/servers";
    // The site answers the server list slowly -- measured at about 25 seconds -- and a short wait
    // reads as "no internet": the list comes back empty and ONLINE stays disabled.  The fetch
    // runs off the UI thread, so the longer wait costs nothing while it is down.
    private static final int PING_TIMEOUT_MS = 3000, LIST_TIMEOUT_MS = 45000, LIST_LIMIT = 1 << 20;
    // A list longer than this is the site gone wrong, not a fleet; the rest read as not answering.
    private static final int MAX_PINGED = 16;
    // The host goes onto the game's command line, split on spaces: names and IPv4 only.
    private static final Pattern PLAIN_HOST = Pattern.compile("^[A-Za-z0-9.-]+$");

    private Servers() {}

    /** The servers with their pings, or null when the site did not answer. Blocks: call it off the UI thread. */
    static List<Server> load(Context context) {
        String channel = Channel.channelUrl(context);
        if (channel == null) {
            Log.w(TAG, "server list: no channel url");
            return null;
        }
        List<Server> servers;
        try {
            URL site = new URL(channel);
            String url = site.getProtocol() + "://" + site.getAuthority() + SERVERS_PATH;
            long started = System.nanoTime();
            byte[] body = get(url);
            Log.i(TAG, "server list " + url + ": " + body.length + " bytes in "
                + ((System.nanoTime() - started) / 1000000) + " ms");
            servers = parse(new String(body, StandardCharsets.UTF_8));
        } catch (IOException | org.json.JSONException e) {
            Log.w(TAG, "server list failed", e);
            return null;
        }
        ping(servers);
        for (Server s : servers)
            Log.i(TAG, "server " + s.name + " " + s.host + ":" + s.port + " online=" + s.online + " ping=" + s.ping);
        return servers;
    }

    /** Rows missing a name, a plain host or a usable port are left out, so one bad row hides one server. */
    static List<Server> parse(String body) throws org.json.JSONException {
        JSONArray rows = new JSONArray(body);
        List<Server> servers = new ArrayList<>();
        for (int i = 0; i < rows.length(); i++) {
            JSONObject row = rows.optJSONObject(i);
            if (row == null)
                continue;
            String name = row.optString("name", ""), host = row.optString("host", "");
            int port = row.optInt("port", 0);
            if (name.isEmpty() || !PLAIN_HOST.matcher(host).matches() || port <= 0 || port >= 65536)
                continue;
            Server s = new Server();
            s.name = name;
            s.region = row.optString("region", "");
            s.host = host;
            s.port = port;
            s.players = Math.max(0, row.optInt("players", 0));
            s.online = row.optBoolean("online", false);
            servers.add(s);
        }
        return servers;
    }

    /** The last one played while it is up and answers, else the online one with the lowest ping; null if none answered. */
    static Server pick(List<Server> servers, String lastName) {
        Server best = null;
        for (Server s : servers) {
            if (!s.online || s.ping < 0)
                continue;
            if (s.name.equals(lastName))
                return s;
            if (best == null || s.ping < best.ping)
                best = s;
        }
        return best;
    }

    /** What the game gets for Play online: the service and the online login straight away. */
    static String launchArguments(Server s) {
        return "-online " + s.host + ":" + s.port + " -onlinelogin";
    }

    private static void ping(List<Server> servers) {
        ExecutorService pool = Executors.newFixedThreadPool(Math.max(1, Math.min(MAX_PINGED, servers.size())));
        try {
            List<Future<Integer>> answers = new ArrayList<>();
            List<Server> asked = new ArrayList<>();
            for (final Server s : servers) {
                if (!s.online || asked.size() >= MAX_PINGED)
                    continue;
                asked.add(s);
                answers.add(pool.submit(() -> pingOne(s.host, s.port)));
            }
            for (int i = 0; i < asked.size(); i++) {
                try {
                    asked.get(i).ping = answers.get(i).get();
                } catch (Exception e) {
                    asked.get(i).ping = -1;
                }
            }
        } finally {
            pool.shutdownNow();
        }
    }

    /** A TCP connect to the game server's own port, the name resolved to IPv4 first so the lookup is not counted. */
    private static int pingOne(String host, int port) {
        try {
            InetAddress address = null;
            for (InetAddress a : InetAddress.getAllByName(host))
                if (a instanceof Inet4Address) {
                    address = a;
                    break;
                }
            if (address == null)
                return -1;
            try (Socket socket = new Socket()) {
                long started = System.nanoTime();
                socket.connect(new InetSocketAddress(address, port), PING_TIMEOUT_MS);
                return (int) Math.max(1, Math.round((System.nanoTime() - started) / 1e6));
            }
        } catch (IOException e) {
            return -1;
        }
    }

    private static byte[] get(String url) throws IOException {
        HttpURLConnection c = (HttpURLConnection) new URL(url).openConnection();
        c.setConnectTimeout(LIST_TIMEOUT_MS);
        c.setReadTimeout(LIST_TIMEOUT_MS);
        c.setUseCaches(false);
        try (InputStream in = c.getInputStream()) {
            if (c.getResponseCode() != HttpURLConnection.HTTP_OK)
                throw new IOException(url + ": HTTP " + c.getResponseCode());
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            byte[] buffer = new byte[16384];
            for (int n; (n = in.read(buffer)) > 0;) {
                out.write(buffer, 0, n);
                if (out.size() > LIST_LIMIT)
                    throw new IOException(url + ": larger than " + LIST_LIMIT + " bytes");
            }
            return out.toByteArray();
        } finally {
            c.disconnect();
        }
    }
}
