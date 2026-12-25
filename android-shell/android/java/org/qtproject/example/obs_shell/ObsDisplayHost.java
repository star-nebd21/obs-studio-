/*
 * Android plan.md    3 swapchain
 *
 *  Activity  SurfaceView Surface  nativenative
 * android-shell/obs_display_host.cpp ANativeWindow_fromSurface  ANativeWindow*
 *  gs_init_data.window.surface libobs  gs_swapchain_create
 * M2  cur_swap==NULL 1x1 pbuffer
 *
 *  .qoder/s1-display-api.log
 *   1) Context  ActivityaddContentView  android.app.Activity
 *      application Context    attach  Activity
 *   2) SurfaceView  Qt  setZOrderOnTop(true)
 *       z  addView
 *   3) android.view.Surface  SDK 35 javap /release/isValid
 *       surfaceChanged
 *      native "Java""ANativeWindow_getWidth"
 *
 * attach/detach  native / post
 * Android  UI runOnUiThread surface
 */
package org.qtproject.example.obs_shell;

import android.app.Activity;
import android.graphics.PixelFormat;
import android.os.SystemClock;
import android.util.Log;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.ViewGroup;
import android.widget.FrameLayout;

import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;

public final class ObsDisplayHost {
    private static final String TAG = "OBS-display";

    /**  UI  addView/removeView  */
    private static final long UI_POST_MS = 5000;
    /**  surfaceChanged */
    private static final long SURFACE_WAIT_MS = 8000;
    /** detach  surfaceDestroyed  */
    private static final long DESTROY_WAIT_MS = 3000;

    private static Activity activity;
    private static SurfaceView view;
    private static SurfaceHolder holder;
    private static final Callbacks callbacks = new Callbacks();

    private static volatile CountDownLatch sizeLatch;

    private static int surfaceWidth = -1;
    private static int surfaceHeight = -1;
    private static int surfaceFormat = 0;
    private static int createdCount = 0;
    private static int changedCount = 0;
    private static int destroyedCount = 0;
    private static int attachCount = 0;
    private static String lastAction = "<none>";

    private ObsDisplayHost() {}

    private static final class Callbacks implements SurfaceHolder.Callback {
        @Override
        public void surfaceCreated(SurfaceHolder h) {
            synchronized (ObsDisplayHost.class) {
                createdCount++;
                lastAction = "surfaceCreated#" + createdCount;
                Log.i(TAG, lastAction);
                // created  attach  -1x-1
                // "Java  ANativeWindow"
            }
        }

        @Override
        public void surfaceChanged(SurfaceHolder h, int fmt, int w, int ht) {
            synchronized (ObsDisplayHost.class) {
                changedCount++;
                surfaceWidth = w;
                surfaceHeight = ht;
                surfaceFormat = fmt;
                lastAction = "surfaceChanged#" + changedCount + " " + w + "x" + ht + " fmt=" + fmt;
                Log.i(TAG, lastAction);
                // surfaceChanged SDK 35  Surface
                // getWidth/getHeight
                if (sizeLatch != null)
                    sizeLatch.countDown();
            }
        }

        @Override
        public void surfaceDestroyed(SurfaceHolder h) {
            synchronized (ObsDisplayHost.class) {
                destroyedCount++;
                surfaceWidth = -1;
                surfaceHeight = -1;
                lastAction = "surfaceDestroyed#" + destroyedCount;
                Log.i(TAG, lastAction);
            }
        }
    }

    /**  Android  UI  surface  */
    private static boolean postToUi(Activity act, Runnable body, long timeoutMs) {
        if (act == null)
            return false;
        final CountDownLatch done = new CountDownLatch(1);
        act.runOnUiThread(new Runnable() {
            @Override
            public void run() {
                body.run();
                done.countDown();
            }
        });
        try {
            return done.await(timeoutMs, TimeUnit.MILLISECONDS);
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
            return false;
        }
    }

    /**
     *  widthDp x heightDp  SurfaceView  Activity  surface
     *  false Activity  null / UI
     *  surface
     */
    public static boolean attach(final Activity act, int widthDp, int heightDp) {
        synchronized (ObsDisplayHost.class) {
            if (act == null) {
                lastAction = "attach(null activity)";
                Log.e(TAG, lastAction);
                return false;
            }
            if (view != null) {
                Log.w(TAG, "attach");
            }
        }
        detach();

        final int pxW = (int) TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, widthDp,
                                                        act.getResources().getDisplayMetrics());
        final int pxH = (int) TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, heightDp,
                                                        act.getResources().getDisplayMetrics());

        final CountDownLatch latch = new CountDownLatch(1);
        final SurfaceHolder[] postedHolder = new SurfaceHolder[1];
        final int seq;

        synchronized (ObsDisplayHost.class) {
            sizeLatch = latch;
            activity = act;
            seq = ++attachCount;
        }

        final boolean posted = postToUi(act, new Runnable() {
            @Override
            public void run() {
                SurfaceView v = new SurfaceView(act);
                v.setZOrderOnTop(true);
                SurfaceHolder sh = v.getHolder();
                sh.setFormat(PixelFormat.OPAQUE);
                sh.addCallback(callbacks);
                // " OBS
                // Qt "
                FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams(pxW, pxH, Gravity.CENTER);
                synchronized (ObsDisplayHost.class) {
                    view = v;
                    holder = sh;
                }
                act.addContentView(v, lp);
                postedHolder[0] = sh;
                lastAction = "addContentView#" + seq + " " + pxW + "x" + pxH + "px (" + widthDp + "x"
                             + heightDp + "dp)";
                Log.i(TAG, lastAction);
            }
        }, UI_POST_MS);

        if (!posted || postedHolder[0] == null) {
            synchronized (ObsDisplayHost.class) {
                sizeLatch = null;
                lastAction = "UI posted=" + posted + "English text";
                Log.e(TAG, lastAction);
            }
            return false;
        }

        boolean gotSurface;
        try {
            gotSurface = latch.await(SURFACE_WAIT_MS, TimeUnit.MILLISECONDS);
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
            gotSurface = false;
        }

        synchronized (ObsDisplayHost.class) {
            sizeLatch = null;
            lastAction = (gotSurface ? "English text" : "surfaceChanged") + surfaceWidth + "x" + surfaceHeight
                         + "（created=" + createdCount + " changed=" + changedCount + "）";
            if (gotSurface)
                Log.i(TAG, lastAction);
            else
                Log.e(TAG, lastAction);
            return gotSurface;
        }
    }

    /**
     *  SurfaceView  surfaceDestroyed   native
     *  display gs_swapchain_destroy "English text"
     *
     */
    public static boolean detach() {
        final SurfaceView v;
        final Activity act;
        final int before;
        synchronized (ObsDisplayHost.class) {
            v = view;
            act = activity;
            before = destroyedCount;
            if (v == null) {
                holder = null;
                activity = null;
                return true;
            }
            view = null;
            holder = null;
            activity = null;
            surfaceWidth = -1;
            surfaceHeight = -1;
        }

        postToUi(act, new Runnable() {
            @Override
            public void run() {
                ViewGroup parent = (ViewGroup) v.getParent();
                if (parent != null)
                    parent.removeView(v);
                v.getHolder().removeCallback(callbacks);
                lastAction = "removeView（parent=" + (parent != null) + "）";
                Log.i(TAG, lastAction);
            }
        }, UI_POST_MS);

        final long deadline = SystemClock.uptimeMillis() + DESTROY_WAIT_MS;
        while (SystemClock.uptimeMillis() < deadline) {
            synchronized (ObsDisplayHost.class) {
                if (destroyedCount > before) {
                    lastAction = "surfaceDestroyed" + destroyedCount + "English text";
                    return true;
                }
            }
            try {
                Thread.sleep(50);
            } catch (InterruptedException e) {
                Thread.currentThread().interrupt();
                break;
            }
        }

        synchronized (ObsDisplayHost.class) {
            lastAction = "English text" + DESTROY_WAIT_MS + "ms  surfaceDestroyed" + before + "）";
            Log.w(TAG, lastAction);
            return false;
        }
    }

    /** native  ANativeWindow  Surface attach  detach  null */
    public static synchronized Surface getSurface() {
        return holder != null ? holder.getSurface() : null;
    }

    public static synchronized int surfaceWidth() {
        return surfaceWidth;
    }

    public static synchronized int surfaceHeight() {
        return surfaceHeight;
    }

    public static synchronized int surfaceFormat() {
        return surfaceFormat;
    }

    /** "left,top,width,height"  */
    public static String rectOnScreen() {
        final SurfaceView v;
        synchronized (ObsDisplayHost.class) {
            v = view;
        }
        if (v == null)
            return "";
        final int[] out = new int[]{-1, -1, -1, -1};
        if (!postToUi(activity, new Runnable() {
            @Override
            public void run() {
                int[] loc = new int[2];
                v.getLocationOnScreen(loc);
                out[0] = loc[0];
                out[1] = loc[1];
                out[2] = v.getWidth();
                out[3] = v.getHeight();
            }
        }, UI_POST_MS))
            return "";
        return out[0] + "," + out[1] + "," + out[2] + "," + out[3];
    }

    public static synchronized int createdCount() {
        return createdCount;
    }

    public static synchronized int changedCount() {
        return changedCount;
    }

    public static synchronized int destroyedCount() {
        return destroyedCount;
    }

    public static synchronized int attachCount() {
        return attachCount;
    }

    public static synchronized String lastAction() {
        return lastAction;
    }

    /**  native  */
    public static String describe() {
        String base;
        synchronized (ObsDisplayHost.class) {
            base = "attach=" + attachCount + " created=" + createdCount + " changed=" + changedCount
                   + " destroyed=" + destroyedCount + " size=" + surfaceWidth + "x" + surfaceHeight
                   + " fmt=" + surfaceFormat + " last=" + lastAction;
        }
        // rect  UI   attach  Runnable
        return base + " rect=[" + rectOnScreen() + "]";
    }
}
