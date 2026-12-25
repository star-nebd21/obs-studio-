/*
 * plan.md  3-5/"English text"
 *  HOME  low memory killer 8.20  `has died: cch CRE`
 *
 *  specialUse3-5 P-18-a  mediaProjection
 *   * microphone  RECORD_AUDIO
 *   * dataSync  6h/24h
 *   * specialUseAPI 34  + FOREGROUND_SERVICE_SPECIAL_USE
 *      + PROPERTY_SPECIAL_USE_FGS_SUBTYPE    OBS "/"
 *   * mediaProjection  3-5 "English text"P-18
 *     "token  startForeground"
 *     "VirtualDisplay"  ****b109
 *     `MediaProjectionManager.getMediaProjection()`  IMediaProjection.start()
 *      specialUse  SecurityException ObsProjectionHost.takeToken
 *    specialUse|mediaProjection
 *  specialUse ObsProjectionHost.projectionActive() ****
 * "English text"
 * ensureProjectionForeground()  retypeIfNeeded()
 *  cmake/android/AndroidManifest.xml SecurityException
 *
 * start/stop  nativeQt GUI Service  Android
 * startForegroundService()  5  startForeground() onStartCommand
 *
 *
 * OBS "English text"
 */
package com.obsproject.studio;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.pm.ServiceInfo;
import android.os.Build;
import android.os.Handler;
import android.os.IBinder;
import android.os.Looper;
import android.os.PowerManager;
import android.util.Log;

public final class ObsForegroundService extends Service {
    private static final String TAG = "OBS-keepalive";

    private static final String CHANNEL_ID = "obs.keepalive";
    private static final int NOTIF_ID = 0x0B51;
    private static final String WAKELOCK_TAG = "obs:keepalive";

    /** "English text" native streaming/recording/ */
    private static final String EXTRA_STATE = "obs.state";

    /** onCreate onDestroy  describe()  */
    private static volatile ObsForegroundService instance;

    /** native  volatile */
    private static volatile int startRequests = 0;
    private static volatile int stopRequests = 0;
    private static volatile int createdCount = 0;
    private static volatile int destroyedCount = 0;
    private static volatile String lastState = "<idle>";
    private static volatile String lastError = "<none>";
    private static volatile boolean wakeLockHeld = false;
    /**  startForeground() API 33  <none> */
    private static volatile String lastPromoteType = "<none>";
    /** "English text"   */
    private static volatile Runnable pendingAfterPromote = null;
    /**    */
    private static volatile boolean startedForProjection = false;

    private PowerManager.WakeLock wakeLock;
    private NotificationManager nm;

    /* ===================== native  ===================== */

    /**
     * ctx  applicationContext Activity
     *  false  lastError Android 12+
     * ForegroundServiceStartNotAllowedException  OBS "/"
     *
     */
    public static synchronized boolean start(Context ctx, String state) {
        if (ctx == null) {
            lastError = "start(null context)";
            Log.e(TAG, lastError);
            return false;
        }
        final Context app = ctx.getApplicationContext();
        final Intent it = new Intent(app, ObsForegroundService.class);
        it.putExtra(EXTRA_STATE, state == null ? "running" : state);
        startRequests++;
        lastState = state;
        try {
            app.startForegroundService(it);
            Log.i(TAG, "startForegroundService #" + startRequests + " state=" + lastState);
            return true;
        } catch (Throwable t) {
            lastError = "startForegroundService :" + t;
            Log.e(TAG, lastError, t);
            return false;
        }
    }

    public static synchronized boolean stop(Context ctx) {
        stopRequests++;
        if (ctx == null) {
            lastError = "stop(null context)";
            return false;
        }
        try {
            ctx.getApplicationContext().stopService(new Intent(ctx.getApplicationContext(),
                                                               ObsForegroundService.class));
            Log.i(TAG, "stopService #" + stopRequests);
            return true;
        } catch (Throwable t) {
            lastError = "stopService :" + t;
            Log.e(TAG, lastError, t);
            return false;
        }
    }

    /**  native  blog  */
    public static synchronized String describe() {
        return "start=" + startRequests + " stop=" + stopRequests + " created=" + createdCount
               + " destroyed=" + destroyedCount + " running=" + (instance != null)
               + " state=" + lastState + "=" + lastPromoteType + " wakelock=" + wakeLockHeld
               + " err=" + lastError;
    }

    public static synchronized boolean isRunning() {
        return instance != null;
    }

    /**
     *  / P-18-a
     *
     * Android 14+ "English text" mediaProjection
     *    specialUse
     *  VirtualDisplay
     *
     *
     *  start()  startForeground
     * ObsProjectionHost  Activity  post
     */
    public static void retypeIfNeeded() {
        final ObsForegroundService svc = instance;
        if (svc == null) {
            Log.i(TAG, "start");
            return;
        }
        new Handler(Looper.getMainLooper()).post(new Runnable() {
            @Override
            public void run() {
                if (instance != svc) {
                    Log.i(TAG, "English text");
                    return;
                }
                Log.i(TAG, "English text" + describe());
                svc.promoteToForeground();
            }
        });
    }

    /* ===================== Service  ===================== */

    @Override
    public void onCreate() {
        super.onCreate();
        instance = this;
        createdCount++;
        nm = (NotificationManager) getSystemService(Context.NOTIFICATION_SERVICE);
        createChannel();
        acquireWakeLock();
        Log.i(TAG, "onCreate #" + createdCount + " " + describe());
    }

    @Override
    public int onStartCommand(Intent it, int flags, int startId) {
        final String state = (it != null) ? it.getStringExtra(EXTRA_STATE) : null;
        if (state != null)
            lastState = state;
        /* startForegroundService  5  startForeground
         *  ANR/API 26  */
        final boolean promoted = promoteToForeground();
        if (!promoted) {
            stopSelf(startId);
        }
        /* "English text"ensureProjectionForeground
         *   START_STICKY  onStartCommand intent  null
         *  getMediaProjection  IllegalStateException */
        final Runnable pending = pendingAfterPromote;
        pendingAfterPromote = null;
        if (pending != null && promoted) {
            Log.i(TAG, "English text");
            pending.run();
        } else if (pending != null) {
            Log.e(TAG, "English text");
            releaseProjectionForeground(getApplicationContext());
        }
        return START_STICKY;
    }

    @Override
    public void onDestroy() {
        destroyedCount++;
        releaseWakeLock();
        if (nm != null)
            nm.cancel(NOTIF_ID);
        instance = null;
        Log.i(TAG, "onDestroy #" + destroyedCount + " " + describe());
        super.onDestroy();
    }

    @Override
    public IBinder onBind(Intent it) {
        return null; //  startService ，
    }

    /* =====================  ===================== */

    /**
     * API 34+  foregroundServiceType  SecurityException
     *
     * "English text"Android 14+ ****
     *  mediaProjection  OBS
     *  specialUse/
     *  foregroundServiceType  specialUse|mediaProjection
     *  =  SecurityException
     */
    private boolean promoteToForeground() {
        /*  projectionActive()"English text" hasProjection()
         *    b109
         *  ObsProjectionHost.takeToken  */
        final boolean projecting = ObsProjectionHost.projectionActive();
        /* "xxx" screen-capture
         *   22:28:23   "English text" specialUse
         *       "screen-capture"
         *        d "English text"
         *   "English text"
         *        running
         * /   */
        if (projecting) {
            if ("running".equals(lastState) || "<idle>".equals(lastState))
                lastState = "screen-capture";
        } else if ("screen-capture".equals(lastState)) {
            lastState = "running";
        }
        final Notification n = buildNotification();
        int type = ServiceInfo.FOREGROUND_SERVICE_TYPE_SPECIAL_USE;
        if (projecting)
            type |= ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PROJECTION;
        final String typeName = projecting ? "specialUse|mediaProjection" : "specialUse";
        try {
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.UPSIDE_DOWN_CAKE) {
                lastPromoteType = typeName;
                startForeground(NOTIF_ID, n, type);
            } else {
                startForeground(NOTIF_ID, n);
            }
            lastError = "<none>";
            Log.i(TAG, "startForeground =" + typeName);
            return true;
        } catch (Throwable t) {
            lastError = "startForeground :" + t;
            Log.e(TAG, lastError, t);
            return false;
        }
    }

    /* --------- P-18-a"English text" --------- */

    /**
     * "mediaProjection" after
     *
     * Android 15  **getMediaProjection ** SecurityException
     *  ObsProjectionHost.takeToken "English text"
     *
     *
     *   * /  promoteToForeground()
     *      Handler
     *   *   "English text"release  pendingAfterPromote
     *      startForegroundService onStartCommand
     *  pendingAfterPromote "English text"
     */
    public static synchronized void ensureProjectionForeground(Context ctx, Runnable after) {
        final ObsForegroundService svc = instance;
        if (svc != null) {
            new Handler(Looper.getMainLooper()).post(new Runnable() {
                @Override
                public void run() {
                    if (svc.promoteToForeground())
                        after.run();
                    else {
                        Log.e(TAG, "English text" + lastError);
                        releaseProjectionForeground(svc.getApplicationContext());
                    }
                }
            });
            return;
        }
        startedForProjection = true;
        pendingAfterPromote = after;
        if (!start(ctx, "screen-capture")) {
            /*
               startedForProjection  —— ， */
            pendingAfterPromote = null;
            startedForProjection = false;
            Log.e(TAG, "English text" + lastError);
            releaseProjectionForeground(ctx);
        }
    }

    /**
     *  /
     *  ensureProjectionForeground
     *
     * / mediaProjection
     */
    public static synchronized void releaseProjectionForeground(Context ctx) {
        final boolean wasOurs = startedForProjection;
        startedForProjection = false;
        pendingAfterPromote = null;
        if (wasOurs && instance != null && ctx != null) {
            Log.i(TAG, "English text");
            stop(ctx);
            return;
        }
        retypeIfNeeded();
    }

    private void createChannel() {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.O)
            return;
        try {
            NotificationChannel ch = new NotificationChannel(CHANNEL_ID, "OBS",
                                                             NotificationManager.IMPORTANCE_LOW);
            ch.setDescription("OBS /");
            ch.setShowBadge(false);
            nm.createNotificationChannel(ch);
        } catch (Throwable t) {
            lastError = ":" + t;
            Log.e(TAG, lastError, t);
        }
    }

    private Notification buildNotification() {
        /*  Qt QtActivity  Qt  bindings
         *  Activity  component  */
        PendingIntent pi = null;
        try {
            Intent open = new Intent();
            open.setComponent(new ComponentName(getPackageName(),
                                                "org.qtproject.qt.android.bindings.QtActivity"));
            open.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_RESET_TASK_IF_NEEDED);
            int pf = PendingIntent.FLAG_UPDATE_CURRENT;
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S)
                pf |= PendingIntent.FLAG_IMMUTABLE; // API 31+
            pi = PendingIntent.getActivity(this, 0, open, pf);
        } catch (Throwable t) {
            Log.w(TAG, "PendingIntent :" + t);
        }

        Notification.Builder b;
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            b = new Notification.Builder(this, CHANNEL_ID);
        } else {
            b = new Notification.Builder(this);
        }
        b.setSmallIcon(R.drawable.obs_keepalive)
         .setContentTitle("OBS Studio")
         .setContentText("English text" + lastState + "English text")
         .setOngoing(true)
         .setOnlyAlertOnce(true)
         .setShowWhen(false)
         .setCategory(Notification.CATEGORY_SERVICE);
        if (pi != null)
            b.setContentIntent(pi);
        return b.build();
    }

    private void acquireWakeLock() {
        try {
            PowerManager pm = (PowerManager) getSystemService(Context.POWER_SERVICE);
            wakeLock = pm.newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, WAKELOCK_TAG);
            wakeLock.setReferenceCounted(false);
            wakeLock.acquire();
            wakeLockHeld = true;
            Log.i(TAG, "PARTIAL_WAKE_LOCK");
        } catch (Throwable t) {
            lastError = "wakelock :" + t;
            Log.e(TAG, lastError, t);
        }
    }

    private void releaseWakeLock() {
        wakeLockHeld = false;
        if (wakeLock == null)
            return;
        try {
            if (wakeLock.isHeld())
                wakeLock.release();
        } catch (Throwable t) {
            Log.w(TAG, "wakelock :" + t);
        }
        wakeLock = null;
    }
}
