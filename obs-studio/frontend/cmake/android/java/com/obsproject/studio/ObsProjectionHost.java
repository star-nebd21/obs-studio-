/*
 * plan.md  P-18-a
 *
 *  Activity ObsPermissionHost "English text"
 * checkSelfPermission ObsPermissionHost
 * "English text"**MediaProjection **   token
 *  onActivityResult  Intent  token  API
 * "English text" onActivityResult
 *  QtActivity  Qt  delegateObsPermissionHost
 *    Activity PendingIntent
 * org.qtproject.qt.android.bindings.QtActivity  Activity
 *  startActivityForResult MediaProjection
 *
 *
 *   1) ****  " getMediaProjection
 *      IllegalStateException"20:54:52 ****
 *       onStop  2 ms  requestConsent
 *      `projection != null`  0"English text"
 *      "English text""onStop" takeToken
 *
 *   2) **** mediaProjection  specialUse
 *      getMediaProjection  SecurityException takeToken
 *      "English text""VD"
 *      b109 SecurityException   b110  20:48:57.883
 *      "English text" onStop
 * registerCallback  VirtualDisplay b
 *  registerCallback  "English text"
 *
 * Activity native Qt GUI  requestConsent/
 * hasProjection/describe synchronized requestConsent
 * "English text"
 */
package com.obsproject.studio;

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.hardware.display.DisplayManager;
import android.hardware.display.VirtualDisplay;
import android.media.AudioAttributes;
import android.media.AudioFormat;
import android.media.AudioManager;
import android.media.AudioPlaybackCaptureConfiguration;
import android.media.AudioRecord;
import android.media.AudioTrack;
import android.media.projection.MediaProjection;
import android.media.projection.MediaProjectionManager;
import android.os.Build;
import android.os.Bundle;
import android.util.Log;
import android.view.Surface;

public final class ObsProjectionHost extends Activity {
    private static final String TAG = "OBS-screen";
    private static final int REQUEST_CODE = 0x0B53;

    /**   volatile  */
    private static volatile MediaProjection projection;

    /**
     * "English text" projection
     * ** VirtualDisplay**b109  takeToken
     *  mediaProjection "
     * "
     * onCreate
     */
    private static volatile boolean wantProjection;

    /**  Activity */
    private static volatile MediaProjectionManager sMpm;

    /**  ObsPermissionHost/ObsForegroundService  */
    private static volatile int consentRequests = 0;
    private static volatile int consentResults = 0;
    private static volatile int lastResultCode = -1;
    private static volatile String lastAction = "<none>";
    private static volatile String lastError = "<none>";

    /**
     * "English text" onCreate  myGen
     *  Activity****
     *  RESULT_CANCELED   09-07 22:39:42.662  .664  22:37:32
     *  22:38:12 .665  RESULT_OK 3 ms
     *  main onCreate / onActivityResult
     */
    private static int consentGen = 0;

    /**  */
    private int myGen = 0;

    /* =====================  native /  ===================== */

    /**
     *  0=1= hasProjection()
     * -1= Context  startActivity
     *
     * libobs  obs_android_screen_request_consent()
     *  ObsPermissionHost.requestCamera()  "English text"
     * "English text"
     *
     * ctx  applicationContext  requestCamera  Activity
     * requestPermissions NEW_TASK
     */
    public static synchronized int requestConsent(Context ctx) {
        if (projection != null) {
            lastAction = "English text";
            Log.i(TAG, lastAction);
            return 0;
        }
        if (ctx == null) {
            lastError = "requestConsent(null context)";
            Log.e(TAG, lastError);
            return -1;
        }
        consentRequests++;
        try {
            Intent it = new Intent(ctx.getApplicationContext(), ObsProjectionHost.class);
            it.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            ctx.getApplicationContext().startActivity(it);
            lastAction = "Activity";
            Log.i(TAG, lastAction);
            return 1;
        } catch (Throwable t) {
            lastError = "startActivity(ObsProjectionHost) :" + t;
            Log.e(TAG, lastError, t);
            return -1;
        }
    }

    /**   "VirtualDisplay" */
    public static synchronized boolean hasProjection() {
        return projection != null;
    }

    /**  b  VirtualDisplay  stop */
    public static synchronized MediaProjection getProjection() {
        return projection;
    }

    /* ===================== P-18-b ===================== */

    /**
     * "English text"
     *    P-18-d
     * Surface  native  ANativeWindow_toSurface  AImageReader
     * VirtualDisplay
     */
    private static volatile VirtualDisplay display;
    private static volatile Surface captureSurface;

    private static android.view.Display defaultDisplay(Context ctx) {
        if (ctx == null)
            return null;
        final DisplayManager dm = (DisplayManager) ctx.getApplicationContext().getSystemService(
            Context.DISPLAY_SERVICE);
        return (dm == null) ? null : dm.getDisplay(android.view.Display.DEFAULT_DISPLAY);
    }

    /**
     *  {, , dpi, }  captureSize
     *  display_size  getter
     *
     *  getMode() b113
     *   21:32:46.285 "= 720x1280@180" getMode()
     *   getPhysicalWidth/Height **** 720x1280
     *    VD/ 90
     *     mode  getRotation()
     *  mode  getRealSize mode  `wm density`
     *    Qt 1067x667 getRealSize  API 30
     *   "English text"
     *
     *   "getRealSize"
     */
    private static int[] measureCapture(Context ctx) {
        final android.view.Display d = defaultDisplay(ctx);
        if (d == null) {
            lastError = "measureCaptureDISPLAY_SERVICE";
            Log.e(TAG, lastError);
            return new int[] { 0, 0, 0, 0 };
        }

        int w = 0, h = 0, mw = 0, mh = 0;
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
            final android.view.Display.Mode m = d.getMode();
            if (m != null) {
                mw = m.getPhysicalWidth();
                mh = m.getPhysicalHeight();
                w = mw;
                h = mh;
            }
        }
        android.graphics.Point rs = new android.graphics.Point();
        d.getRealSize(rs); // ，
        if (w <= 0 || h <= 0) {
            w = rs.x;
            h = rs.y;
        }

        final int rot = d.getRotation();
        /*  Surface  Display   getRotation()  @Surface.Rotation
         *  Display.ROTATION_90 javap  android-35  android.jarDisplay
         * getRotation()ROTATION_0/90/180/270  Surface 0= 1= 2= 3= */
        if (rot == android.view.Surface.ROTATION_90 || rot == android.view.Surface.ROTATION_270) {
            final int t = w;
            w = h;
            h = t;
        }

        android.util.DisplayMetrics dm = new android.util.DisplayMetrics();
        d.getRealMetrics(dm);
        /* ****d
         *  */
        final int dpi = dm.densityDpi;
        if (w != lastMeasured[0] || h != lastMeasured[1] || dpi != lastMeasured[2] || rot != lastMeasured[3]) {
            lastMeasured = new int[] { w, h, dpi, rot };
            Log.i(TAG, "mode=" + mw + "x" + mh + "=" + rot + " ⇒ " + w + "x" + h + " @" + dpi +
                               "（getRealSize=" + rs.x + "x" + rs.y + "）");
        }
        return new int[] { w, h, dpi, rot };
    }

    /**  {, , dpi, }"English text" */
    private static int[] lastMeasured = new int[4];

    /**
     *  JNI  {, , dpi, }
     *
     *  captureWidth/Height/Dpi b d ****
     * /
     * "English text"P-8
     */
    public static synchronized int[] captureSize(Context ctx) {
        return measureCapture(ctx);
    }

    /**
     * flags  0MediaProjection VIRTUAL_DISPLAY_FLAG_AUTO_MIRROR
     *  "English text""English text"
     *  false  describe() native "English text"
     */
    public static synchronized boolean startCapture(Context ctx, Surface s, int w, int h, int dpi) {
        if (projection == null) {
            lastError = "startCapture";
            Log.e(TAG, lastError);
            return false;
        }
        if (s == null || w <= 0 || h <= 0) {
            lastError = "startCapture surface=" + s + " " + w + "x" + h;
            Log.e(TAG, lastError);
            return false;
        }
        if (display != null)
            stopCapture("English text");
        captureSurface = s;
        try {
            /* (..., Surface, Callback, Handler)API 21
             * javac ": String,int,int,int,int,Surface,Callback,Handler"
             * callback  null takeToken  onStop
             *  */
            display = projection.createVirtualDisplay("obs-screen", w, h, (dpi > 0) ? dpi : 160, 0, s, null, null);
        } catch (Throwable t) {
            lastError = "createVirtualDisplay :" + t;
            Log.e(TAG, lastError, t);
            display = null;
            captureSurface = null;
            return false;
        }
        if (display == null) {
            lastError = "createVirtualDisplay  null";
            Log.e(TAG, lastError);
            captureSurface = null;
            return false;
        }
        lastAction = "English text" + w + "x" + h + "@" + dpi;
        Log.i(TAG, lastAction);
        return true;
    }

    /** **** release    */
    public static synchronized void stopCapture(String why) {
        if (display == null && captureSurface == null)
            return;
        if (display != null) {
            try {
                display.release();
            } catch (Throwable t) {
                lastError = "VirtualDisplay.release() :" + t;
                Log.e(TAG, lastError, t);
            }
            display = null;
        }
        captureSurface = null;
        Log.i(TAG, "English text" + why + "）");
    }

    /**  hasProjection() */
    public static synchronized boolean hasCapture() {
        return display != null;
    }

    /**
     * P-18-d native
     * **** false  "English text"
     *  true
     */
    public static synchronized boolean stopProjection(String why) {
        if (projection == null && !wantProjection)
            return false;
        stopCapture("English text" + why + "）"); // ：，
        if (projection != null) {
            try {
                projection.stop();
            } catch (Throwable t) {
                lastError = "MediaProjection.stop() :" + t;
                Log.e(TAG, lastError, t);
            }
        }
        projection = null;
        wantProjection = false; // ， mediaProjection
        lastAction = "English text" + why + "）";
        Log.i(TAG, lastAction);
        ObsForegroundService.retypeIfNeeded(); //  mediaProjection
        return true;
    }

    /* ===================== P-18-eAudioPlaybackCapture =====================
     *
     * ** Java **Java  AudioRecord
     *  PCM native
     *  Javanative  JNI  obs-android.h
     *
     * AudioPlaybackCapture  MediaProjection
     *  startAudio  projection==null"English text"onStop****
     *    native  stop_audio
     *  join  */

    private static final Object AUDIO_LOCK = new Object();

    /**  int16 AudioRecord.read  */
    private static short[] audioRing;
    private static int audioHead, audioTail, audioFilled, audioDropped;

    /**  null "English text" startAudio  */
    private static volatile AudioRecord audioRecord;
    private static volatile boolean audioRunning;
    private static Thread audioThread;
    private static volatile int audioRate, audioChannels;

    /**
     *  {, } null lastError
     *  captureSize ** JNI**
     */
    public static synchronized int[] startAudio()
    {
        if (audioRecord != null) {
            /*  native  */
            return new int[] { audioRate, audioChannels };
        }
        if (projection == null) {
            lastError = "startAudio";
            Log.e(TAG, lastError);
            return null;
        }
        try {
            /* ****"English text"
             * java.lang.IllegalArgumentException: Cannot build AudioMixingRule with no rules.
             * AudioMixingRule  build  match  usage
             * MEDIA / GAME / UNKNOWN  usage ****
             *  */
            final AudioPlaybackCaptureConfiguration capCfg = new AudioPlaybackCaptureConfiguration.Builder(
                                                               projection)
                                                               .addMatchingUsage(AudioAttributes.USAGE_MEDIA)
                                                               .addMatchingUsage(AudioAttributes.USAGE_GAME)
                                                               .addMatchingUsage(AudioAttributes.USAGE_UNKNOWN)
                                                               .build();

            int rate = AudioTrack.getNativeOutputSampleRate(AudioManager.USE_DEFAULT_STREAM_TYPE);
            if (rate <= 0)
                rate = 48000;
            int minBuf = -1;
            AudioRecord rec = null;
            /*  48k
             * 44.1k  */
            for (final int tryRate : new int[] { rate, 44100 }) {
                minBuf = AudioRecord.getMinBufferSize(tryRate, AudioFormat.CHANNEL_IN_STEREO,
                                                      AudioFormat.ENCODING_PCM_16BIT);
                if (minBuf <= 0)
                    continue;
                final AudioFormat fmt = new AudioFormat.Builder().setEncoding(AudioFormat.ENCODING_PCM_16BIT)
                                              .setSampleRate(tryRate)
                                              .setChannelMask(AudioFormat.CHANNEL_IN_STEREO)
                                              .build();
                /*  javap  **setAudioPlaybackCaptureConfig**
                 *  setPlaybackCaptureConfiguration  android.jarAPI 35
                 * "API"
                 *  20  */
                rec = new AudioRecord.Builder().setAudioFormat(fmt).setAudioPlaybackCaptureConfig(capCfg).build();
                if (rec != null && rec.getState() == AudioRecord.STATE_INITIALIZED) {
                    rate = tryRate;
                    break;
                }
                if (rec != null)
                    rec.release();
                rec = null;
            }
            if (rec == null) {
                lastError = "startAudioAudioRecord 48k/44.1k  getMinBufferSize=" +
                            minBuf + "）";
                Log.e(TAG, lastError);
                return null;
            }
            /*  build  AudioRecord  STOPPED "English text"
             * == STOPPED != STOPPED  startRecording()
             * "RECORDING"r_submix
             *  start    */
            if (rec.getRecordingState() == AudioRecord.RECORDSTATE_STOPPED)
                rec.startRecording();
            if (rec.getRecordingState() != AudioRecord.RECORDSTATE_RECORDING) {
                lastError = "startAudioAudioRecord  RECORDING rate=" + rec.getSampleRate() +
                            " ch=" + rec.getChannelCount() + " state=" + rec.getState() + "）";
                Log.e(TAG, lastError);
                rec.release();
                return null;
            }

            /* AudioRecord
             * /drain  */
            audioRate = rec.getSampleRate();
            audioChannels = rec.getChannelCount();
            if (audioRate <= 0 || audioChannels <= 0) {
                lastError = "startAudio rate=" + audioRate + " ch=" + audioChannels;
                Log.e(TAG, lastError);
                rec.release();
                return null;
            }
            /*  500 msnative  10 ms
             * "English text" */
            synchronized (AUDIO_LOCK) {
                audioRing = new short[500 * audioRate / 1000 * audioChannels];
                audioHead = audioTail = audioFilled = audioDropped = 0;
            }
            audioRecord = rec;
            audioRunning = true;
            /* rec  effectively final
             *  final "English text" */
            final AudioRecord started = rec;
            audioThread = new Thread(new Runnable() {
                @Override
                public void run() {
                    audioLoop(started);
                }
            }, "obs-screen-audio");
            audioThread.start();
            lastAction = "English text" + audioRate + "Hz×" + audioChannels;
            Log.i(TAG, lastAction);
            return new int[] { audioRate, audioChannels };
        } catch (Throwable t) {
            lastError = "startAudio :" + t;
            Log.e(TAG, lastError, t);
            audioRecord = null;
            audioRunning = false;
            return null;
        }
    }

    /** stopAudio  join AUDIO_LOCK  */
    private static void audioLoop(AudioRecord rec)
    {
        final int chunk = Math.max(1, rec.getBufferSizeInFrames()) * audioChannels;
        final short[] buf = new short[Math.min(chunk, 8192)];
        while (audioRunning) {
            final int n = rec.read(buf, 0, buf.length);
            if (n == 0)
                continue;
            if (n < 0) {
                /* ERROR_DEAD_OBJECT "English text"
                 *  stopAudionative  */
                Log.w(TAG, "read()=" + n + "English text");
                break;
            }
            synchronized (AUDIO_LOCK) {
                if (audioRing == null)
                    break;
                int free = audioRing.length - audioFilled;
                if (free < n) {
                    final int drop = n - free;
                    audioTail = (audioTail + drop) % audioRing.length;
                    audioFilled -= drop;
                    audioDropped += drop;
                    if ((audioDropped % (audioRate * audioChannels)) < n)
                        Log.w(TAG, "English text" + audioDropped + "short");
                }
                final int first = Math.min(n, audioRing.length - audioHead);
                System.arraycopy(buf, 0, audioRing, audioHead, first);
                if (first < n)
                    System.arraycopy(buf, first, audioRing, 0, n - first);
                audioHead = (audioHead + n) % audioRing.length;
                audioFilled += Math.min(n, audioRing.length - audioFilled);
            }
        }
        audioRunning = false;
    }

    /** ****native  */
    public static synchronized void stopAudio()
    {
        if (audioRecord == null && audioThread == null)
            return;
        audioRunning = false;
        final Thread t = audioThread;
        audioThread = null;
        if (t != null) {
            try {
                t.join(2000);
            } catch (InterruptedException e) {
                Thread.currentThread().interrupt();
            }
            if (t.isAlive())
                Log.w(TAG, "join(2000) AudioRecord  read");
        }
        final AudioRecord rec = audioRecord;
        audioRecord = null;
        synchronized (AUDIO_LOCK) {
            audioRing = null;
            audioHead = audioTail = audioFilled = 0;
        }
        if (rec != null) {
            try {
                if (rec.getRecordingState() == AudioRecord.RECORDSTATE_RECORDING)
                    rec.stop();
            } catch (Throwable e) {
                Log.e(TAG, "AudioRecord.stop() :" + e, e);
            }
            try {
                rec.release();
            } catch (Throwable e) {
                Log.e(TAG, "AudioRecord.release() :" + e, e);
            }
        }
        Log.i(TAG, "English text" + audioDropped + " short）");
    }

    /**
     *  maxFrames  int16****0 =
     * out
     */
    public static int drainAudio(short[] out, int maxFrames)
    {
        final int ch = audioChannels;
        if (ch <= 0 || out == null || maxFrames <= 0)
            return 0;
        final int wantShorts = Math.min(maxFrames, out.length / ch) * ch;
        synchronized (AUDIO_LOCK) {
            if (audioRing == null || audioFilled <= 0 || wantShorts <= 0)
                return 0;
            final int n = Math.min(wantShorts, audioFilled);
            final int first = Math.min(n, audioRing.length - audioTail);
            System.arraycopy(audioRing, audioTail, out, 0, first);
            if (first < n)
                System.arraycopy(audioRing, 0, out, first, n - first);
            audioTail = (audioTail + n) % audioRing.length;
            audioFilled -= n;
            return n / ch;
        }
    }

    /**
     * **"English text""English text"** mediaProjection
     *  hasProjection()    takeToken
     */
    public static synchronized boolean projectionActive() {
        return wantProjection || projection != null;
    }

    /**  native  blog */
    public static synchronized String describe() {
        /* resultCode RESULT_OK  -1 lastResultCode  -1
         * "English text""English text"20:48
         * "resultCode=-1""=" */
        String verdict;
        if (consentResults == 0)
            verdict = "English text";
        else if (lastResultCode == RESULT_OK)
            verdict = "RESULT_OK";
        else if (lastResultCode == RESULT_CANCELED)
            verdict = "RESULT_CANCELED";
        else
            verdict = "English text";
        return "=" + (projection != null ? "English text" : "English text") + "=" + (wantProjection ? "English text" : "English text")
               + "=" + (display != null ? "English text" : "English text") + "=" + consentRequests + "=" + consentResults
               + "resultCode=" + verdict + "(" + lastResultCode + ")"
               + "=" + lastAction + "=" + lastError;
    }

    /* ===================== Activity  ===================== */

    @Override
    protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        /*  requestConsent
         * `am start -n com.obsproject.studio/.ObsProjectionHost`  Activity
         * "English text" */
        wantProjection = true;
        myGen = ++consentGen;
        try {
            /*  applicationContext  Activity  finish
             *  Activity  Context */
            sMpm = (MediaProjectionManager) getApplicationContext().getSystemService(
                Context.MEDIA_PROJECTION_SERVICE);
            if (sMpm == null) {
                lastError = "MediaProjectionManager";
                wantProjection = false;
                Log.e(TAG, lastError);
                finish();
                return;
            }
            Intent ask = sMpm.createScreenCaptureIntent();
            startActivityForResult(ask, REQUEST_CODE);
            Log.i(TAG, "createScreenCaptureIntent  startActivityForResult");
        } catch (Throwable t) {
            lastError = ":" + t;
            wantProjection = false;
            Log.e(TAG, lastError, t);
            finish();
        }
    }

    @Override
    protected void onActivityResult(int req, int result, Intent data) {
        consentResults++;
        lastResultCode = result;
        /*
         *
         * "English text"getMediaProjection  b109
         * SecurityException mediaProjection
         * RESULT_OK  */
        final boolean stale = (myGen != consentGen);
        if (req != REQUEST_CODE) {
            lastError = "requestCode=" + req + "English text";
            Log.w(TAG, lastError);
            if (!stale) {
                wantProjection = false;
                ObsForegroundService.retypeIfNeeded();
            }
            finish();
            return;
        }
        if (result != RESULT_OK || data == null) {
            // "English text"  "English text"
            lastAction = "resultCode=" + result + "，data=" + (data == null ? "null" : "English text") + "）"
                         + (stale ? "Activity" : "");
            Log.i(TAG, lastAction);
            /*  RESULT_OK
             *  */
            if (!stale) {
                wantProjection = false;
                ObsForegroundService.retypeIfNeeded();
            }
            finish();
            return;
        }
        /*  takeToken
         *  mediaProjection /
         *    ensureProjectionForeground  */
        Log.i(TAG, "English text");
        final Context app = getApplicationContext();
        ObsForegroundService.ensureProjectionForeground(app, new Runnable() {
            @Override
            public void run() {
                takeToken(app, result, data);
            }
        });
        finish(); // ，（）
    }

    /**
     * b109 09-07 20:29:32.468Android 15 / API 35MuMu
     *  specialUse  getMediaProjection
     *   java.lang.SecurityException: Media projections require a foreground service of type
     *   ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PROJECTION
     *  IMediaProjection$Stub$Proxy.start()  MediaProjection.&lt;init&gt;
     * MediaProjectionManager.getMediaProjection()   onActivityResult
     *  **** VirtualDisplay ObsProjectionHost
     * ObsForegroundService
     *
     * registerCallback  VD  VD
     *  registerCallback    onStop  hasProjection()
     * "English text"
     */
    private static synchronized void takeToken(Context app, int resultCode, Intent data) {
        try {
            MediaProjection p = sMpm.getMediaProjection(resultCode, data);
            if (p == null) {
                lastError = "getMediaProjection  nullRESULT_OK";
                Log.e(TAG, lastError);
                giveUpToken(app, "getMediaProjection  null");
                return;
            }
            /* 20:54:52.132
             *  getMediaProjection  2 ms onStop
             *
             * dumpsys media_projection  TYPE_SCREEN_CAPTUREhasProjection()
             *  specialUse0x40000020  0x40000000 Android 14+  */
            final MediaProjection mine = p;
            p.registerCallback(new MediaProjection.Callback() {
                @Override
                public void onStop() {
                    final boolean current;
                    final String line;
                    synchronized (ObsProjectionHost.class) {
                        current = (projection == mine);
                        if (current) {
                            stopCapture("English text"); // ，
                            projection = null;
                            wantProjection = false;
                            lastAction = "onStop";
                            line = lastAction;
                        } else {
                            line = "onStop"
                                   + "English text";
                        }
                    }
                    if (current) {
                        Log.w(TAG, line);
                        ObsForegroundService.retypeIfNeeded(); //
                    } else {
                        Log.i(TAG, line);
                    }
                }
            }, null);
            projection = p;
            lastAction = "English text" + Build.VERSION.SDK_INT + "English text";
            Log.i(TAG, lastAction + " " + describe());
        } catch (Throwable t) {
            lastError = "/registerCallback :" + t;
            Log.e(TAG, lastError, t);
            giveUpToken(app, "English text");
        }
    }

    /** **** */
    private static synchronized void giveUpToken(Context app, String why) {
        projection = null;
        wantProjection = false;
        Log.w(TAG, "English text" + why + "English text");
        ObsForegroundService.releaseProjectionForeground(app);
    }
}
