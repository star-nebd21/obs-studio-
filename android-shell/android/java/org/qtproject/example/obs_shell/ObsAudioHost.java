/*
 * Android plan.md    2  A4
 *
 *  ObsUsbHost  Framework
 * RECORD_AUDIO  OBS import QtContext  native
 * android-shell/obs_audio_host.cpp QtNative.getContext()
 *
 *  USB  android-35  android.jar
 *   1)  AudioManager.getDevices(GET_DEVICES_INPUTS)plan.md
 *      listDevices()  SDK 35  AudioManager javap  listDevices
 *       .qoder/a4-java-audio-api.log
 *   2) AudioManager  String  BECOMING_NOISY /
 *      HEADSET_PLUG / HDMI_AUDIO_PLUG / SCO_* / MICROPHONE_MUTE_CHANGED
 *      ACTION_AUDIO_DEVICE_ADDED
 *      registerAudioDeviceCallback(AudioDeviceCallback, Handler)
 *      "English text""/"
 */
package org.qtproject.example.obs_shell;

import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.pm.PackageManager;
import android.media.AudioDeviceCallback;
import android.media.AudioDeviceInfo;
import android.media.AudioManager;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;

public final class ObsAudioHost {
    private static final String TAG = "OBS-audio";

    /**  receiver  */
    public static final String TEST_UPDATE_ACTION = "org.qtproject.example.obs_shell.AUDIO_TEST_UPDATE";

    /** native  16 */
    private static final int MAX_ENTRIES = 16;

    private static Context context;
    private static AudioManager manager;
    private static boolean callbackRegistered = false;
    private static boolean receiverRegistered = false;
    private static DeviceCallback callback;
    private static AudioReceiver receiver;

    private static int deviceCallbacks = 0;
    private static int hotplugEvents = 0;
    private static String lastAction = "<none>";
    private static int lastCallbackOnMain = -1; // -1 =

    private ObsAudioHost() {}

    /** native  obs_startup  */
    public static synchronized boolean install(Context ctx) {
        if (ctx == null) {
            Log.e(TAG, "install(null)   Context");
            return false;
        }
        context = ctx.getApplicationContext();
        manager = (AudioManager) context.getSystemService(Context.AUDIO_SERVICE);
        if (manager == null) {
            Log.e(TAG, "getSystemService(AUDIO_SERVICE)  null");
            return false;
        }

        if (!callbackRegistered) {
            callback = new DeviceCallback();
            /*  Handler looper
             *  native A3  */
            manager.registerAudioDeviceCallback(callback, new Handler(Looper.getMainLooper()));
            callbackRegistered = true;
        }

        if (!receiverRegistered) {
            receiver = new AudioReceiver();
            IntentFilter f = new IntentFilter();
            f.addAction(AudioManager.ACTION_HEADSET_PLUG);
            f.addAction(AudioManager.ACTION_MICROPHONE_MUTE_CHANGED);
            f.addAction(AudioManager.ACTION_AUDIO_BECOMING_NOISY);
            f.addAction(TEST_UPDATE_ACTION);
            /* Android 14
               NOT_EXPORTED ，（ ObsUsbHost ） */
            int flags = 0;
            if (Build.VERSION.SDK_INT >= 33)
                flags = Context.RECEIVER_NOT_EXPORTED;
            context.registerReceiver(receiver, f, flags);
            receiverRegistered = true;
        }

        Log.i(TAG, "callback=" + callbackRegistered + " receiver=" + receiverRegistered
                       + "=" + inputs().length + " RECORD_AUDIO=" + hasRecordPermission());
        return true;
    }

    public static synchronized boolean isInstalled() {
        return manager != null && callbackRegistered && receiverRegistered;
    }

    public static synchronized int deviceCallbacks() {
        return deviceCallbacks;
    }

    public static synchronized int hotplugEvents() {
        return hotplugEvents;
    }

    public static synchronized String lastAction() {
        return lastAction;
    }

    /**  AudioDeviceCallback -1  / 0  / 1  */
    public static synchronized int lastCallbackOnMain() {
        return lastCallbackOnMain;
    }

    /**  onReceive"+  +" */
    public static synchronized boolean sendTestUpdate() {
        if (context == null) {
            Log.e(TAG, "sendTestUpdate() install()");
            return false;
        }
        context.sendBroadcast(new Intent(TEST_UPDATE_ACTION).setPackage(context.getPackageName()));
        return true;
    }

    /** RECORD_AUDIO  Android 10+  */
    public static synchronized boolean hasRecordPermission() {
        if (context == null)
            return false;
        return context.checkSelfPermission("android.permission.RECORD_AUDIO") == PackageManager.PERMISSION_GRANTED;
    }

    public static synchronized int deviceCount() {
        return manager == null ? -1 : inputs().length;
    }

    /** GET_DEVICES_INPUTS=1 javap manager  */
    private static AudioDeviceInfo[] inputs() {
        return manager.getDevices(AudioManager.GET_DEVICES_INPUTS);
    }

    /** "id|type|isSource|product|label"  ';' native  */
    public static synchronized String snapshot() {
        if (manager == null)
            return "";
        StringBuilder sb = new StringBuilder();
        AudioDeviceInfo[] all = inputs();
        for (int i = 0; i < all.length && i < MAX_ENTRIES; i++) {
            AudioDeviceInfo d = all[i];
            if (sb.length() > 0)
                sb.append(ENTRY_SEP);
            String product = scrub(safeProductName(d));
            sb.append(d.getId()).append(FIELD_SEP).append(d.getType()).append(FIELD_SEP)
              .append(d.isSource() ? "1" : "0").append(FIELD_SEP).append(product).append(FIELD_SEP)
              .append(scrub(labelOf(d, product)));
        }
        if (all.length > MAX_ENTRIES)
            Log.w(TAG, "English text" + all.length + "English text" + MAX_ENTRIES + "native");
        return sb.toString();
    }

    /* ---  ---------------------------------------------------------- */

    private static final char ENTRY_SEP = ';';
    private static final char FIELD_SEP = '|';

    /** /HAL
     *  ObsUsbHost  scrub  */
    private static String scrub(String s) {
        if (s == null)
            return "";
        StringBuilder out = new StringBuilder(s.length());
        for (int i = 0; i < s.length(); i++) {
            char c = s.charAt(i);
            out.append(c == ENTRY_SEP || c == FIELD_SEP || Character.isISOControl(c) ? ' ' : c);
        }
        return out.toString();
    }

    /** getProductName()  RECORD_AUDIO  null  SecurityException */
    private static String safeProductName(AudioDeviceInfo d) {
        try {
            CharSequence cs = d.getProductName();
            return cs == null ? "" : cs.toString();
        } catch (SecurityException e) {
            return "";
        }
    }

    private static String labelOf(AudioDeviceInfo d, String product) {
        StringBuilder sb = new StringBuilder();
        sb.append(typeName(d.getType()));
        if (!product.isEmpty())
            sb.append(' ').append(product);
        sb.append("（id=").append(d.getId()).append(", type=").append(d.getType());
        if (!d.isSource())
            sb.append(",");
        sb.append('）');
        return sb.toString();
    }

    /**  javap android.media.AudioDeviceInfo.qoder/a4-java-audio-api.log
     *  AAudio.h  AAudio_DeviceType  */
    private static String typeName(int t) {
        switch (t) {
            case 0: return "English text";
            case 1: return "English text";
            case 2: return "English text";
            case 3: return "English text";
            case 4: return "English text";
            case 5: return "English text";
            case 6: return "English text";
            case 7: return "SCO";
            case 8: return "A2DP";
            case 9: return "HDMI";
            case 10: return "HDMI ARC";
            case 11: return "USB";
            case 12: return "USB";
            case 13: return "English text";
            case 15: return "English text";
            case 16: return "FM";
            case 17: return "TV";
            case 18: return "English text";
            case 19: return "English text";
            case 20: return "IP";
            case 21: return "BUS";
            case 22: return "USB";
            case 23: return "English text";
            case 25: return "English text";
            case 26: return "LE";
            case 27: return "LE";
            case 29: return "HDMI eARC";
            default: return "type=" + t;
        }
    }

    private static void refresh(String why) {
        lastAction = why;
        hotplugEvents++;
        Log.i(TAG, "English text" + why + "English text" + (manager == null ? -1 : inputs().length)
                       + "RECORD_AUDIO=" + hasRecordPermission());
    }

    private static final class DeviceCallback extends AudioDeviceCallback {
        @Override
        public void onAudioDevicesAdded(AudioDeviceInfo[] added) {
            record("added");
            refresh("AudioDeviceCallback.added/" + (added == null ? 0 : added.length));
        }

        @Override
        public void onAudioDevicesRemoved(AudioDeviceInfo[] removed) {
            record("removed");
            refresh("AudioDeviceCallback.removed/" + (removed == null ? 0 : removed.length));
        }

        /** native "English text" */
        private void record(String what) {
            synchronized (ObsAudioHost.class) {
                deviceCallbacks++;
                lastCallbackOnMain =
                    (Looper.myLooper() == Looper.getMainLooper()) ? 1 : 0;
            }
        }
    }

    private static final class AudioReceiver extends BroadcastReceiver {
        @Override
        public void onReceive(Context ctx, Intent intent) {
            String action = intent == null ? "<null>" : intent.getAction();
            if (action == null)
                action = "<null>";
            refresh("broadcast/" + action);
        }
    }
}
