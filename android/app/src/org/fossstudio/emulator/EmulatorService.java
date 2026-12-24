// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
package org.fossstudio.emulator;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Intent;
import android.content.pm.ServiceInfo;
import android.os.Build;
import android.os.Handler;
import android.os.IBinder;
import android.os.Looper;
import android.os.PowerManager;

/** Mantem o processo vivo enquanto o aparelho esta ligado e mostra a notificacao com "Desligar". */
public final class EmulatorService extends Service {
    private static final String STOP = "stop", CHANNEL = "run";
    private final Handler handler = new Handler(Looper.getMainLooper());
    private PowerManager.WakeLock wake;

    private final Runnable watch = new Runnable() {
        @Override
        public void run() {
            Session s = Session.get();
            if (!s.active()) {
                stopSelf();
                return;
            }
            // sem trava de energia quando pausado
            if (s.state() == Session.State.PAUSED) {
                if (wake.isHeld()) wake.release();
            } else if (!wake.isHeld()) {
                wake.acquire(12 * 60 * 60 * 1000L);
            }
            handler.postDelayed(this, 1000);
        }
    };

    @Override
    public void onCreate() {
        super.onCreate();
        wake = getSystemService(PowerManager.class).newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "fossstudio:emulador");
        wake.setReferenceCounted(false);
        getSystemService(NotificationManager.class)
                .createNotificationChannel(new NotificationChannel(CHANNEL, "Aparelho ligado", NotificationManager.IMPORTANCE_LOW));
    }

    @Override
    public int onStartCommand(Intent intent, int flags, int startId) {
        PendingIntent open = PendingIntent.getActivity(this, 0, new Intent(this, RunActivity.class), PendingIntent.FLAG_IMMUTABLE);
        PendingIntent stop = PendingIntent.getService(this, 1, new Intent(this, EmulatorService.class).setAction(STOP), PendingIntent.FLAG_IMMUTABLE);
        Notification n = new Notification.Builder(this, CHANNEL)
                .setSmallIcon(R.drawable.status)
                .setContentTitle(Session.get().title())
                .setContentText("Aparelho ligado")
                .setContentIntent(open)
                .setOngoing(true)
                .addAction(new Notification.Action.Builder(null, "Desligar", stop).build())
                .build();
        if (Build.VERSION.SDK_INT >= 34) startForeground(1, n, ServiceInfo.FOREGROUND_SERVICE_TYPE_SPECIAL_USE);
        else startForeground(1, n);
        if (intent != null && STOP.equals(intent.getAction())) Session.get().stop();
        handler.removeCallbacks(watch);
        handler.post(watch);
        return START_NOT_STICKY;
    }

    @Override
    public void onDestroy() {
        handler.removeCallbacks(watch);
        if (wake.isHeld()) wake.release();
        super.onDestroy();
    }

    @Override
    public IBinder onBind(Intent intent) { return null; }
}
