package site.multitap.piccolo;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.content.pm.ServiceInfo;
import android.net.wifi.WifiManager;
import android.os.Build;
import android.os.Bundle;
import android.os.IBinder;
import android.os.PowerManager;
import android.util.Log;

// piccolo's notification (piccolo's app_background.h says when: as long as a
// game is open, and behind the other apps with a device connected): a
// foreground service, so Android is less likely to end the process. Its
// notification brings piccolo back when tapped and has buttons for that, for
// the game's PAUSE or RESUME and for QUIT. While the game goes on for other
// devices behind the other apps, it also keeps the processor and the Wi-Fi on
// with the screen off. The service does nothing else: the game and the network
// are piccolo's own threads, in the same process.
//
// Everything here runs on the UI thread. Denied notifications change nothing
// but what shows: the service holds the process all the same (Android 13+
// lists it under "Active apps").
public class KeepAliveService extends Service {
    private static final String TAG = "piccolo";
    private static final String CHANNEL = "background";
    private static final int NOTIFICATION = 1;
    private static final String ACTION_QUIT = "site.multitap.piccolo.QUIT";
    private static final String ACTION_PAUSE = "site.multitap.piccolo.PAUSE";
    private static final String ACTION_RESUME = "site.multitap.piccolo.RESUME";
    private static final String ICON = "site.multitap.piccolo.NOTIFICATION_ICON";

    // What the notification says (piccolo's AndroidNotice).
    static class Notice {
        String title = "";
        String text = "";
        String show = "";        // the buttons' labels
        String pause = "";       // "": no such button
        String quit = "";
        boolean resumes = false;   // `pause` asks to go on
        boolean awake = false;
    }

    // What piccolo asked for last. Stopping waits for the service to have
    // shown its notification: Android ends an app whose foreground service is
    // stopped before that.
    private static boolean wanted = false;
    private static Notice notice = new Notice();
    private static KeepAliveService running = null;

    private PowerManager.WakeLock wake_lock = null;
    private WifiManager.WifiLock wifi_lock = null;

    // Android 8+: where the user silences or hides the notification. Low: no
    // sound and nothing pops up. Made while the activity shows: on Android 13+
    // that is when the system asks whether notifications may show.
    static void createChannel(Context context) {
        if (Build.VERSION.SDK_INT < 26) {
            return;
        }
        NotificationChannel channel = new NotificationChannel(
            CHANNEL, context.getString(context.getApplicationInfo().labelRes), NotificationManager.IMPORTANCE_LOW);
        channel.setShowBadge(false);
        ((NotificationManager) context.getSystemService(Context.NOTIFICATION_SERVICE)).createNotificationChannel(channel);
    }

    static void keep(Context context, Notice new_notice) {
        wanted = true;
        notice = new_notice;
        if (running != null) {
            running.show();
            return;
        }
        Intent start = new Intent(context, KeepAliveService.class);
        try {
            // (targetSdk 31+ may start it only with piccolo on the screen: with a game it is.)
            if (Build.VERSION.SDK_INT >= 26) {
                context.startForegroundService(start);
            } else {
                context.startService(start);
            }
        } catch (Exception e) {
            Log.w(TAG, "background: the service didn't start: " + e);
        }
    }

    static void letGo() {
        wanted = false;
        if (running != null) {
            running.end();
        }
    }

    @Override
    public int onStartCommand(Intent intent, int flags, int startId) {
        if (intent != null && ACTION_QUIT.equals(intent.getAction())) {
            PiccoloActivity.quitFromNotification();
            return START_NOT_STICKY;
        }
        if (intent != null && (ACTION_PAUSE.equals(intent.getAction()) || ACTION_RESUME.equals(intent.getAction()))) {
            PiccoloActivity.pauseFromNotification(ACTION_RESUME.equals(intent.getAction()));
            return START_NOT_STICKY;   // piccolo then says what the notification shows
        }
        running = this;
        show();
        if (!wanted) {
            end();   // piccolo came back before the service started
        }
        return START_NOT_STICKY;   // without piccolo's process there is nothing to hold
    }

    @Override
    public IBinder onBind(Intent intent) {
        return null;
    }

    @Override
    public void onDestroy() {
        if (running == this) {
            running = null;
        }
        hold(false);
        super.onDestroy();
    }

    private void end() {
        hold(false);
        stopForeground(true);
        stopSelf();
        running = null;
    }

    private void show() {
        // FLAG_IMMUTABLE is Android 6's.
        int flags = PendingIntent.FLAG_UPDATE_CURRENT | (Build.VERSION.SDK_INT >= 23 ? PendingIntent.FLAG_IMMUTABLE : 0);
        Intent back = new Intent(this, PiccoloActivity.class);
        PendingIntent on_tap = PendingIntent.getActivity(this, 0, back, flags);

        Notification.Builder builder = Build.VERSION.SDK_INT >= 26 ? new Notification.Builder(this, CHANNEL)
                                                                   : new Notification.Builder(this);
        int icon = icon();
        builder.setSmallIcon(icon)
            .setContentTitle(notice.title)
            .setContentText(notice.text)
            .setContentIntent(on_tap)
            .setOngoing(true)
            .setShowWhen(false)
            .setVisibility(Notification.VISIBILITY_PUBLIC)
            .addAction(icon, notice.show, on_tap);
        if (!notice.pause.isEmpty()) {
            builder.addAction(icon, notice.pause, asks(notice.resumes ? ACTION_RESUME : ACTION_PAUSE, flags));
        }
        builder.addAction(icon, notice.quit, asks(ACTION_QUIT, flags));
        builder.addExtras(forTelevision());
        if (Build.VERSION.SDK_INT < 26) {
            builder.setPriority(Notification.PRIORITY_LOW);   // Android 8+: the channel's
        }
        if (Build.VERSION.SDK_INT >= 31) {
            // Android 12+ may wait 10 seconds otherwise, and it is the way back.
            builder.setForegroundServiceBehavior(Notification.FOREGROUND_SERVICE_IMMEDIATE);
        }
        startForeground(NOTIFICATION, builder.build());
        hold(notice.awake);
    }

    // A TV's panel leaves out every notification that doesn't say it is for a
    // TV. What says so (Notification.TvExtender, with these keys) isn't in the
    // SDK. Other devices ignore it.
    private static Bundle forTelevision() {
        Bundle television = new Bundle();
        television.putInt("flags", 1);                          // FLAG_AVAILABLE_ON_TV
        television.putString("channel_id", CHANNEL);
        television.putBoolean("suppressShowOverApps", true);    // in the panel only, never over an app
        Bundle extras = new Bundle();
        extras.putBundle("android.tv.EXTENSIONS", television);
        return extras;
    }

    // A button that asks this service (onStartCommand) for `action`.
    private PendingIntent asks(String action, int flags) {
        Intent ask = new Intent(this, KeepAliveService.class);
        ask.setAction(action);
        return PendingIntent.getService(this, 0, ask, flags);
    }

    // The icon's resource as the manifest names it: a debug or legacy build
    // renames the package, so it can't be looked up by name.
    private int icon() {
        try {
            ServiceInfo info = getPackageManager().getServiceInfo(new ComponentName(this, KeepAliveService.class),
                                                                  PackageManager.GET_META_DATA);
            int icon = info.metaData != null ? info.metaData.getInt(ICON) : 0;
            if (icon != 0) {
                return icon;
            }
        } catch (PackageManager.NameNotFoundException e) {
            Log.w(TAG, "background: no notification icon: " + e);
        }
        return getApplicationInfo().icon;   // never 0: Android refuses a notification without one
    }

    // The processor and the Wi-Fi with the screen off. On Android 14+ no lock
    // keeps the Wi-Fi at full speed then, and Android's Doze (a device left
    // alone, unplugged) still cuts the network after a while.
    private void hold(boolean on) {
        try {
            if (on && wake_lock == null) {
                PowerManager power = (PowerManager) getSystemService(Context.POWER_SERVICE);
                wake_lock = power.newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "piccolo:game");
                wake_lock.acquire();
                WifiManager wifi = (WifiManager) getApplicationContext().getSystemService(Context.WIFI_SERVICE);
                if (wifi != null) {
                    wifi_lock = wifi.createWifiLock(WifiManager.WIFI_MODE_FULL_HIGH_PERF, "piccolo:game");
                    wifi_lock.acquire();
                }
            } else if (!on) {
                if (wifi_lock != null && wifi_lock.isHeld()) {
                    wifi_lock.release();
                }
                if (wake_lock != null && wake_lock.isHeld()) {
                    wake_lock.release();
                }
                wifi_lock = null;
                wake_lock = null;
            }
        } catch (Exception e) {
            Log.w(TAG, "background: wake locks: " + e);
        }
    }
}
