/*
 * plan.md  3-5  3
 *
 * A1~A4  RECORD_AUDIO  **adb pm grant **
 * ObsAudioHost.hasRecordPermission() "English text""English text" OBS
 * /aaudio "RECORD_AUDIO"
 *
 * QtActivity  onRequestPermissionsResult  Qt  delegate
 *  checkSelfPermission describe()
 *
 *
 * P-17 RECORD_AUDIOAAudio + POST_NOTIFICATIONSAPI 33+ 3-5
 *  13/14 + CAMERA
 *  09-07 "5"
 *   plan.md  P-17
 *  requestCamera()Camera2  Java NDK  checkSelfPermission
 * "English text" App
 *
 * requestPermissions  Activity  UI  postToUi
 */
package com.obsproject.studio;

import android.app.Activity;
import android.content.Context;
import android.content.pm.PackageManager;
import android.os.Build;
import android.util.Log;

import java.util.ArrayList;
import java.util.List;

public final class ObsPermissionHost {
    private static final String TAG = "OBS-perm";

    private static final String PERM_RECORD = "android.permission.RECORD_AUDIO";
    private static final String PERM_NOTIFY = "android.permission.POST_NOTIFICATIONS";
    private static final String PERM_CAMERA = "android.permission.CAMERA";

    private static final int REQUEST_CODE = 0x0B52;

    private static volatile int requestCount = 0;
    private static volatile int lastMissing = -1;
    private static volatile String lastAction = "<none>";
    private static volatile String lastError = "<none>";
    /**  CAMERA"English text" */
    private static volatile boolean cameraAsked = false;

    private ObsPermissionHost() {}

    /**  true =  */
    public static synchronized boolean requestStartup(final Activity act) {
        if (act == null) {
            lastError = "requestStartup(null activity)   QtNative.activity()";
            Log.e(TAG, lastError);
            return false;
        }
        final String[] missing = missingStartupPermissions(act);
        lastMissing = missing.length;
        for (int i = 0; i < missing.length; i++) {
            if (PERM_CAMERA.equals(missing[i]))
                cameraAsked = true; // ， requestCamera "English text"
        }
        if (missing.length == 0) {
            lastAction = "English text";
            Log.i(TAG, lastAction);
            return true;
        }
        requestCount++;
        act.runOnUiThread(new Runnable() {
            @Override
            public void run() {
                try {
                    act.requestPermissions(missing, REQUEST_CODE);
                    lastAction = "English text" + join(missing);
                    Log.i(TAG, lastAction);
                } catch (Throwable t) {
                    lastError = "requestPermissions :" + t;
                    Log.e(TAG, lastError, t);
                }
            }
        });
        return true;
    }

    public static synchronized boolean hasRecordPermission(Context ctx) {
        return ctx != null && ctx.checkSelfPermission(PERM_RECORD) == PackageManager.PERMISSION_GRANTED;
    }

    public static synchronized boolean hasCameraPermission(Context ctx) {
        return ctx != null && ctx.checkSelfPermission(PERM_CAMERA) == PackageManager.PERMISSION_GRANTED;
    }

    /**
     *  CAMERA  libobs  obs_android_camera_request_permission
     *  0=1=-1= Activity
     *
     * "English text""English text"requestPermissions
     * ****"English text"
     * shouldShowRequestPermissionRationale   "English text" true
     *  +  false=
     *  rationale  false
     * cameraAsked  requestStartupCAMERA
     */
    public static synchronized int requestCamera(final Activity act) {
        if (act == null) {
            lastError = "requestCamera(null activity)   QtNative.activity()";
            Log.e(TAG, lastError);
            return -1;
        }
        if (act.checkSelfPermission(PERM_CAMERA) == PackageManager.PERMISSION_GRANTED) {
            lastAction = "CAMERA";
            Log.i(TAG, lastAction);
            return 0;
        }
        final boolean dead = cameraAsked && !act.shouldShowRequestPermissionRationale(PERM_CAMERA);
        cameraAsked = true;
        if (dead) {
            lastAction = "CAMERA  >  > OBS Studio >";
            Log.w(TAG, lastAction);
            return -1;
        }
        requestCount++;
        act.runOnUiThread(new Runnable() {
            @Override
            public void run() {
                try {
                    act.requestPermissions(new String[] {PERM_CAMERA}, REQUEST_CODE);
                    lastAction = "android.permission.CAMERA";
                    Log.i(TAG, lastAction);
                } catch (Throwable t) {
                    lastError = "requestPermissions(CAMERA) :" + t;
                    Log.e(TAG, lastError, t);
                }
            }
        });
        return 1;
    }

    /** API 33  true */
    public static synchronized boolean hasNotificationPermission(Context ctx) {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.TIRAMISU)
            return true;
        return ctx != null && ctx.checkSelfPermission(PERM_NOTIFY) == PackageManager.PERMISSION_GRANTED;
    }

    public static synchronized String describe(Context ctx) {
        return "=" + granted(ctx, PERM_RECORD) + "=" + granted(ctx, PERM_NOTIFY)
               + "=" + granted(ctx, PERM_CAMERA) + (cameraAsked ? "()" : "()")
               + "=" + requestCount + "=" + lastMissing
               + "=" + lastAction + "=" + lastError;
    }

    /* =====================  ===================== */

    private static String[] missingStartupPermissions(Context ctx) {
        List<String> out = new ArrayList<String>();
        if (!hasRecordPermission(ctx))
            out.add(PERM_RECORD);
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU && !hasNotificationPermission(ctx))
            out.add(PERM_NOTIFY);
        if (!hasCameraPermission(ctx))
            out.add(PERM_CAMERA);
        return out.toArray(new String[out.size()]);
    }

    private static String granted(Context ctx, String perm) {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.M)
            return "n/a";
        return ctx != null && ctx.checkSelfPermission(perm) == PackageManager.PERMISSION_GRANTED ? "English text"
                                                                                                  : "English text";
    }

    private static String join(String[] a) {
        StringBuilder sb = new StringBuilder();
        for (int i = 0; i < a.length; i++) {
            if (i > 0)
                sb.append(',');
            sb.append(a[i]);
        }
        return sb.toString();
    }
}
