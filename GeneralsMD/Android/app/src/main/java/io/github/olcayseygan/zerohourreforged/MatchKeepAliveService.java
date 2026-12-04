package io.github.olcayseygan.zerohourreforged;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Intent;
import android.content.pm.ServiceInfo;
import android.os.Build;
import android.os.IBinder;
import android.util.Log;

import org.libsdl.app.R;

/**
 * Holds the process up while a network match plays on behind another app. A cached background process is frozen
 * (or killed by an OEM's task killer) within a minute, and the match would stop answering its peers; a foreground
 * service keeps it runnable. ZeroHourActivity.setMatchKeepAlive starts and stops it, the game's SdlGameEngine.cpp
 * calls that on entering and leaving the background in a network match.
 *
 * The stop arrives as an intent rather than stopService: Android crashes an app whose service started with
 * startForegroundService is brought down before it called startForeground, and intents arrive in order.
 */
public final class MatchKeepAliveService extends Service {
    static final String ACTION_STOP = "io.github.olcayseygan.zerohourreforged.MATCH_KEEP_ALIVE_STOP";
    private static final String TAG = "ZeroHourReforged";
    private static final String CHANNEL = "match";
    private static final int NOTIFICATION = 1;

    @Override
    public int onStartCommand(Intent intent, int flags, int startId) {
        if (intent != null && ACTION_STOP.equals(intent.getAction())) {
            stopForeground(STOP_FOREGROUND_REMOVE);
            stopSelf();
            return START_NOT_STICKY;
        }
        NotificationManager manager = getSystemService(NotificationManager.class);
        manager.createNotificationChannel(new NotificationChannel(CHANNEL, getString(R.string.zh_app_name),
            NotificationManager.IMPORTANCE_LOW));
        // A tap goes back to the game; ZeroHourActivity is singleInstance, so this is the running one.
        PendingIntent back = PendingIntent.getActivity(this, 0, new Intent(this, ZeroHourActivity.class),
            PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT);
        Notification notice = new Notification.Builder(this, CHANNEL)
            .setSmallIcon(R.mipmap.ic_launcher)
            .setContentTitle(getString(R.string.zh_app_name))
            .setContentIntent(back)
            .setOngoing(true)
            .build();
        try {
            if (Build.VERSION.SDK_INT >= 34)
                startForeground(NOTIFICATION, notice, ServiceInfo.FOREGROUND_SERVICE_TYPE_SPECIAL_USE);
            else
                startForeground(NOTIFICATION, notice);
        } catch (RuntimeException e) {
            // ForegroundServiceStartNotAllowedException or a refused type: the match runs on the process's own standing.
            Log.w(TAG, "match keep-alive refused", e);
            stopSelf();
        }
        return START_NOT_STICKY;
    }

    @Override
    public IBinder onBind(Intent intent) {
        return null;
    }
}
