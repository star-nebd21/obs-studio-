/*
 *  B  plan.md  3-2 B-1
 *
 *  S1  android-shell/.../ObsDisplayHost.java
 * com.obsproject.studio  SurfaceView  ANativeWindow
 * obs_display  swapchain"English text"
 *   * S1 "OBS" Gravity.CENTER
 *      dp
 *   *  OBSQTDisplay "English text"**
 *     ** OBS  Qt  dock/
 *     "English text"
 *
 *  S1 native  Qt
 * mapToGlobalDPR  SurfaceView  addContentView  activity
 * content margin   // padding
 * " (x,y)      margin
 * " UI  runOnUiThread
 *  traversal
 *
 *  S1  .qoder/s1-display-api.log
 *   1) attach  android.app.ActivityaddContentView  Activity
 *   2) SurfaceView  Qt  setZOrderOnTop(true)
 *      addView
 *   3) android.view.Surface  SDK 35  surfaceChanged
 *         surfaceWidth/Height  native
 *
 * ****Multiview/plan  B-7
 *  id  ui->preview  OBSQTDisplay  attach
 * S1
 *
 * B-83-5  plan.md  B-8
 *   * **surfaceSerial** surfaceCreated +1native " obs_display
 *     " -1 native
 *       lost/gained  resync
 *   * **updateRect ** LayoutParams  HEAL_MS "
 *     surfaceChanged"removeView + addContentView
 *      surface surfaceDestroyed#1  4  created
 *
 *
 * attach/detach  nativeQt GUI / post
 * Android UI  surface
 */
package com.obsproject.studio;

import android.app.Activity;
import android.graphics.PixelFormat;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.util.Log;
import android.view.Gravity;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.ViewGroup;
import android.widget.FrameLayout;

import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;

public final class ObsDisplayHost {
    private static final String TAG = "OBS-display";

    /**  UI  addView/removeView/read  */
    private static final long UI_POST_MS = 5000;
    /**  surfaceChanged */
    private static final long SURFACE_WAIT_MS = 8000;
    /** detach  surfaceDestroyed  */
    private static final long DESTROY_WAIT_MS = 3000;
    /**  traversal  */
    private static final int ALIGN_PASSES = 8;
    private static final long ALIGN_STEP_MS = 40;
    /**  */
    private static final int ALIGN_TOL_PX = 1;

    /* B-8 native  surface  OBSAndroidDisplay.hpp
     * ObsAndroidSurfaceEvent native  surfaceSerial()  */
    static final int EVENT_DESTROYED = 0;
    static final int EVENT_CREATED = 1;
    static final int EVENT_CHANGED = 2;

    /** B-8 updateRect  LayoutParams "surfaceChanged" */
    private static final long HEAL_MS = 600;
    /** B-8  surface  */
    private static final int HEAL_MAX = 3;

    private static Activity activity;
    private static SurfaceView view;
    private static SurfaceHolder holder;
    private static final Callbacks callbacks = new Callbacks();

    private static volatile CountDownLatch sizeLatch;

    /** native  */
    private static int reqX = -1;
    private static int reqY = -1;
    private static int reqW = -1;
    private static int reqH = -1;

    /** surfaceChanged  */
    private static int surfaceWidth = -1;
    private static int surfaceHeight = -1;
    private static int surfaceFormat = 0;

    /** SurfaceView  */
    private static int onScreenX = -1;
    private static int onScreenY = -1;
    private static int onScreenW = -1;
    private static int onScreenH = -1;

    private static int createdCount = 0;
    private static int changedCount = 0;
    private static int destroyedCount = 0;
    private static int attachCount = 0;
    /**  SurfaceView +1 attach  B-8  */
    private static int mountCount = 0;
    /** B-8 surfaceCreated +1native "obs_display" */
    private static int surfaceSerial = 0;
    /** B-8  armHeal  */
    private static int healSeq = 0;
    /** B-8  surface HEAL_MAX  */
    private static int healStreak = 0;
    /**
     * 3-3 true = ****
     *  attach
     *  attachview  VISIBLE  created+changed
     *  B-8 "+  serial" obs_display
     */
    private static boolean hiddenForModal = false;
    /**  Android UI  view Looper */
    private static final Handler uiHandler = new Handler(Looper.getMainLooper());
    private static String lastAction = "<none>";

    private ObsDisplayHost() {}

    private static final class Callbacks implements SurfaceHolder.Callback {
        @Override
        public void surfaceCreated(SurfaceHolder h) {
            synchronized (ObsDisplayHost.class) {
                createdCount++;
                surfaceSerial++;
                lastAction = "surfaceCreated#" + createdCount + " serial=" + surfaceSerial;
                Log.i(TAG, lastAction);
                // created  attach  -1x-1
                // native "Java  == ANativeWindow"
            }
            // B-4Android /+ view  Surface attach
            // nativeB-8 "English text"native
            // surfaceSerial()/surfaceWidth() created native
            // -1  changed
            safeNativeEvent(EVENT_CREATED);
        }

        @Override
        public void surfaceChanged(SurfaceHolder h, int fmt, int w, int ht) {
            synchronized (ObsDisplayHost.class) {
                changedCount++;
                surfaceWidth = w;
                surfaceHeight = ht;
                surfaceFormat = fmt;
                // native   B-8
                // HEAL_MAX
                if (w == reqW && ht == reqH)
                    healStreak = 0;
                lastAction = "surfaceChanged#" + changedCount + " " + w + "x" + ht + " fmt=" + fmt;
                Log.i(TAG, lastAction);
                // surfaceChanged SDK 35  Surface
                // getWidth/getHeight
                if (sizeLatch != null)
                    sizeLatch.countDown();
            }
            safeNativeEvent(EVENT_CHANGED);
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
            // native  surfaceSerial()  -1   obs_display ANativeWindow
            // B-8  6890  BufferQueue abandoned
            safeNativeEvent(EVENT_DESTROYED);
        }
    }

    /* B-4/B-8  native  OBSAndroidDisplay.cpp  RegisterNatives
     * nativeSurfaceEvent Android UI "English text"
     *  Qt   attach()  Qt  surfaceChanged
     * what  native "English text" */
    private static native void nativeSurfaceEvent(int what);

    /* B-5SurfaceView  MotionEvent  + view
     * native QMouseEvent  OBSBasicPreview/ */
    private static native void nativeTouch(int action, float xPx, float yPx);

    private static void safeNativeTouch(int action, float xPx, float yPx)
    {
        try {
            nativeTouch(action, xPx, yPx);
        } catch (UnsatisfiedLinkError e) {
            Log.w(TAG, "nativeTouch :" + e.getMessage());
        }
    }

    /**  onTouchEvent  native  SurfaceView SurfaceView */
    private static final class TouchView extends SurfaceView {
        TouchView(Activity act)
        {
            super(act);
        }

        @Override
        public boolean onTouchEvent(android.view.MotionEvent event)
        {
            // getActionMaskedgetX/getY  0 /pinch
            safeNativeTouch(event.getActionMasked(), event.getX(), event.getY());
            return true; // ， MOVE/UP  view
        }
    }

    private static void safeNativeEvent(int what)
    {
        try {
            nativeSurfaceEvent(what);
        } catch (UnsatisfiedLinkError e) {
            // native  attach
            Log.w(TAG, "nativeSurfaceEvent :" + e.getMessage());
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
     *  SurfaceViewaddContentView  (x,y,w,h)
     * ** Android UI ** viewattach  B-8
     *  zOrder/format/margin   setZOrderOnTop  Qt
     * S1  2
     * ** surfaceDestroyed** UI
     *  native detach() Qt
     */
    private static boolean mountView(Activity act, int x, int y, int w, int h)
    {
        if (act == null) {
            Log.e(TAG, "mountViewactivity  null");
            return false;
        }

        SurfaceView old;
        SurfaceHolder oldHolder;
        synchronized (ObsDisplayHost.class) {
            old = view;
            oldHolder = holder;
            view = null;
            holder = null;
            surfaceWidth = -1;
            surfaceHeight = -1;
        }

        if (old != null) {
            ViewGroup parent = (ViewGroup) old.getParent();
            if (parent != null)
                parent.removeView(old);
            (oldHolder != null ? oldHolder : old.getHolder()).removeCallback(callbacks);
        }

        SurfaceView v = new TouchView(act);
        v.setZOrderOnTop(true);
        SurfaceHolder sh = v.getHolder();
        sh.setFormat(PixelFormat.OPAQUE);
        sh.addCallback(callbacks);
        FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams(w, h);
        lp.gravity = Gravity.TOP | Gravity.LEFT;
        lp.leftMargin = x;
        lp.topMargin = y;
        synchronized (ObsDisplayHost.class) {
            view = v;
            holder = sh;
            activity = act;
            mountCount++;
            lastAction = "addContentView#" + mountCount + " @(" + x + "," + y + ") " + w + "x" + h + "px";
        }
        act.addContentView(v, lp);
        Log.i(TAG, lastAction);
        return true;
    }

    /**
     *  (x,y,w,h)  SurfaceView  Activity  surface
     *  false Activity
     * null / UI  surface
     */
    public static boolean attach(final Activity act, int x, int y, int w, int h) {
        synchronized (ObsDisplayHost.class) {
            if (hiddenForModal) {
                lastAction = "attach 3-3 /";
                Log.i(TAG, lastAction);
                return false;
            }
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

        synchronized (ObsDisplayHost.class) {
            sizeLatch = new CountDownLatch(1);
            activity = act;
            reqX = x;
            reqY = y;
            reqW = w;
            reqH = h;
            onScreenX = x;
            onScreenY = y;
            onScreenW = w;
            onScreenH = h;
            attachCount++;
        }

        final boolean[] postedOk = new boolean[] {false};

        final boolean posted = postToUi(act, new Runnable() {
            @Override
            public void run() {
                postedOk[0] = mountView(act, x, y, w, h);
            }
        }, UI_POST_MS);

        if (!posted || !postedOk[0] || act == null) {
            synchronized (ObsDisplayHost.class) {
                sizeLatch = null;
                lastAction = "UI posted=" + posted + " ok=" + postedOk[0] + "）";
                Log.e(TAG, lastAction);
            }
            return false;
        }

        boolean gotSurface;
        try {
            gotSurface = sizeLatch.await(SURFACE_WAIT_MS, TimeUnit.MILLISECONDS);
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
            gotSurface = false;
        }

        synchronized (ObsDisplayHost.class) {
            sizeLatch = null;
            if (gotSurface)
                Log.i(TAG, "English text" + surfaceWidth + "x" + surfaceHeight + "（created=" + createdCount
                                + " changed=" + changedCount + "）");
            else
                Log.e(TAG, "surfaceChanged" + surfaceWidth + "x" + surfaceHeight);
        }

        // surface
        if (gotSurface)
            alignToRequest(act);
        else
            armHeal("attach  surface");

        synchronized (ObsDisplayHost.class) {
            lastAction = (gotSurface ? "onScreen=(" : "surfaceonScreen(") + onScreenX + "," + onScreenY + ") "
                         + onScreenW + "x" + onScreenH + "=(" + reqX + "," + reqY + ") " + reqW + "x" + reqH;
            Log.i(TAG, lastAction);
            return gotSurface;
        }
    }

    /**
     * B-3  move/resize  SurfaceView
     *  LayoutParams + margin requestLayout surfaceChanged  buffer
     *
     * resize  UI  GUI  runOnUiThread
     *  native  obs_display_resize  surfaceChanged
     *  no-op  false   attach
     *
     * B-8S1 "resize  surfaceChanged" API 35
     *  updateRect  surface surfaceDestroyed#1 4  created
     * armHeal surfaceChanged
     */
    public static boolean updateRect(final Activity act, final int x, final int y, final int w, final int h) {
        if (act == null)
            return false;
        synchronized (ObsDisplayHost.class) {
            if (view == null) {
                lastAction = "updateRect  attach  detach(" + x + "," + y + ") " + w + "x" + h;
                return false;
            }
            reqX = x;
            reqY = y;
            reqW = w;
            reqH = h;
        }
        act.runOnUiThread(new Runnable() {
            @Override
            public void run() {
                SurfaceView vv;
                synchronized (ObsDisplayHost.class) {
                    vv = view;
                }
                if (vv == null)
                    return;
                ViewGroup.LayoutParams p = vv.getLayoutParams();
                if (!(p instanceof FrameLayout.LayoutParams))
                    return;
                FrameLayout.LayoutParams lp = (FrameLayout.LayoutParams) p;
                if (lp.width == w && lp.height == h && lp.leftMargin == x && lp.topMargin == y) {
                    // relayout
                    armHeal("updateRect()");
                    return;
                }
                lp.width = w;
                lp.height = h;
                lp.leftMargin = x;
                lp.topMargin = y;
                vv.setLayoutParams(lp);
                synchronized (ObsDisplayHost.class) {
                    onScreenX = x;
                    onScreenY = y;
                    onScreenW = w;
                    onScreenH = h;
                    lastAction = "updateRect → @(" + x + "," + y + ") " + w + "x" + h + "px";
                }
                Log.i(TAG, lastAction);
                armHeal("updateRect");
            }
        });
        return true;
    }

    /**
     * B-8 "/ attach  surface"
     * armHeal healSeq  updateRect
     *
     */
    private static void armHeal(final String reason)
    {
        final int seq;
        synchronized (ObsDisplayHost.class) {
            if (view == null)
                return; //  detach，
            if (hiddenForModal)
                return; // 3-3 ：，
            seq = ++healSeq;
        }
        uiHandler.postDelayed(new Runnable() {
            @Override
            public void run() {
                healIfStale(seq, reason);
            }
        }, HEAL_MS);
    }

    /** armHeal  UI surface  */
    private static void healIfStale(final int seq, final String reason)
    {
        final Activity act;
        final int x, y, w, h;
        final int curW, curH;
        final int streak;
        synchronized (ObsDisplayHost.class) {
            if (seq != healSeq)
                return; // ，
            if (view == null)
                return;
            if (hiddenForModal)
                return; // ：
            if (surfaceWidth == reqW && surfaceHeight == reqH)
                return; // ，
            if (healStreak >= HEAL_MAX) {
                lastAction = "B-8" + healStreak + "English text" + reqW + "x" + reqH + "surface";
                Log.e(TAG, lastAction);
                return;
            }
            act = activity;
            x = reqX;
            y = reqY;
            w = reqW;
            h = reqH;
            curW = surfaceWidth;
            curH = surfaceHeight;
            streak = ++healStreak;
        }

        if (act == null)
            return;
        if (!act.hasWindowFocus()) {
            // //
            // created+changed3-5
            Log.i(TAG, "B-8" + reason + "surface");
            return;
        }

        Log.w(TAG, "B-8" + reason + "English text" + streak + "English text" + HEAL_MS + "ms  surface" + curW + "x"
                   + curH + "English text" + w + "x" + h + "created/changed");
        if (mountView(act, x, y, w, h))
            armHeal("English text");
    }

    /**
     *  UI  (reqX,reqY)
     * margin requestLayout traversal //padding
     *  native
     */
    private static void alignToRequest(final Activity act) {
        final int[] cur = new int[2];
        for (int pass = 0; pass < ALIGN_PASSES; pass++) {
            final int passNo = pass;
            boolean read = postToUi(act, new Runnable() {
                @Override
                public void run() {
                    SurfaceView v;
                    synchronized (ObsDisplayHost.class) {
                        v = view;
                    }
                    if (v == null) {
                        cur[0] = Integer.MIN_VALUE;
                        return;
                    }
                    int[] loc = new int[2];
                    v.getLocationOnScreen(loc);
                    cur[0] = loc[0];
                    cur[1] = loc[1];
                }
            }, UI_POST_MS);
            if (!read || cur[0] == Integer.MIN_VALUE)
                return;

            final int errX, errY;
            synchronized (ObsDisplayHost.class) {
                errX = reqX - cur[0];
                errY = reqY - cur[1];
            }
            if (Math.abs(errX) <= ALIGN_TOL_PX && Math.abs(errY) <= ALIGN_TOL_PX) {
                synchronized (ObsDisplayHost.class) {
                    onScreenX = cur[0];
                    onScreenY = cur[1];
                    SurfaceView v = view;
                    if (v != null) {
                        onScreenW = v.getWidth();
                        onScreenH = v.getHeight();
                    }
                    lastAction = "English text" + (passNo + 1) + "=(" + onScreenX + "," + onScreenY + ")";
                }
                return;
            }

            postToUi(act, new Runnable() {
                @Override
                public void run() {
                    SurfaceView v;
                    synchronized (ObsDisplayHost.class) {
                        v = view;
                    }
                    if (v == null)
                        return;
                    ViewGroup.LayoutParams p = v.getLayoutParams();
                    if (!(p instanceof FrameLayout.LayoutParams))
                        return;
                    FrameLayout.LayoutParams lp = (FrameLayout.LayoutParams) p;
                    lp.leftMargin += errX;
                    lp.topMargin += errY;
                    v.setLayoutParams(lp);
                }
            }, UI_POST_MS);

            synchronized (ObsDisplayHost.class) {
                onScreenX = cur[0] + errX;
                onScreenY = cur[1] + errY;
                lastAction = "#" + (passNo + 1) + "(" + errX + "," + errY + ")px   margin";
            }
            try {
                Thread.sleep(ALIGN_STEP_MS);
            } catch (InterruptedException e) {
                Thread.currentThread().interrupt();
                return;
            }
        }
        Log.w(TAG, "English text" + ALIGN_PASSES + "describe()  onScreen");
    }

    /**
     *  SurfaceView  surfaceDestroyed   native
     *  displayS1
     */
    public static boolean detach() {
        final SurfaceView v;
        final Activity act;
        final int before;
        final boolean surfaceWasDead;
        synchronized (ObsDisplayHost.class) {
            v = view;
            act = activity;
            before = destroyedCount;
            surfaceWasDead = surfaceWidth <= 0;
            healSeq++; //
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

        // B-8 surfaceDestroyed
        // Qt  DESTROY_WAIT_MS  attach  detach 3
        if (surfaceWasDead) {
            synchronized (ObsDisplayHost.class) {
                lastAction = "surface  surfaceDestroyed";
            }
            Log.i(TAG, lastAction);
            return true;
        }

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

    /** "left,top,width,height" screencap  */
    public static String rectOnScreen() {
        final SurfaceView v;
        final Activity act;
        final int sx, sy, sw, sh;
        // ** UI **
        // UI  attach/align  Runnable
        synchronized (ObsDisplayHost.class) {
            v = view;
            act = activity;
            if (v == null)
                return "";
            sx = onScreenX;
            sy = onScreenY;
            sw = onScreenW;
            sh = onScreenH;
        }
        final int[] out = new int[] {sx, sy, sw, sh};
        if (!postToUi(act, new Runnable() {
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
        synchronized (ObsDisplayHost.class) {
            onScreenX = out[0];
            onScreenY = out[1];
            onScreenW = out[2];
            onScreenH = out[3];
        }
        return out[0] + "," + out[1] + "," + out[2] + "," + out[3];
    }

    /**
     * 3-3 /falsetrue
     *  INVISIBLE  GONE   relayout**"Surface"**
     * 2026-09-06 00:50 INVISIBLE7ms  surfaceDestroyed#1  SurfaceView
     *  VISIBLE Surface /" obs_display +
     * " B-8
     * surfaceEvent#0    surfaceCreated#2 + surfaceChanged#5  1076x599
     * "English text" preview
     * **** SurfaceView removeView   native
     * OBSQTDisplay::releaseDisplay  obsAndroidDisplayIsLifecycleOwner
     *  surface
     *  false  attach  detach
     */
    public static boolean setVisible(final boolean visible)
    {
        final Activity act;
        final SurfaceView v;
        synchronized (ObsDisplayHost.class) {
            if (hiddenForModal == !visible)
                return view != null; // ： relayout
            /* hiddenForModal "English text"
                attach ， view==null ，
                true， attach  */
            hiddenForModal = !visible;
            if (visible)
                healStreak = 0; // ，
            if (view == null) {
                lastAction = "setVisible(" + visible + ") attach  detach";
                Log.i(TAG, lastAction);
                return false;
            }
            act = activity;
            v = view;
            lastAction = visible ? "/" : "English text";
        }
        Log.i(TAG, lastAction);
        /*  Qt  QApplication::notify()  Show/Hide
           ，postToUi  CountDownLatch  Qt  UI （attach
            surface ， —— / destroyed  created+changed
            B-8 ， obs_display / ） */
        if (act == null) {
            Log.e(TAG, "setVisible(" + visible + ")activity  null");
            return false;
        }
        act.runOnUiThread(new Runnable() {
            @Override
            public void run() {
                v.setVisibility(visible ? View.VISIBLE : View.INVISIBLE);
            }
        });
        return true;
    }

    /**
     * B-8native "English text"
     *  surface  -1  native
     * lost/gained
     */
    public static synchronized int surfaceSerial() {
        return surfaceWidth > 0 ? surfaceSerial : -1;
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

    /**  native / */
    public static String describe() {
        String base;
        synchronized (ObsDisplayHost.class) {
            base = "attach=" + attachCount + " mount=" + mountCount + " created=" + createdCount + " changed="
                   + changedCount + " destroyed=" + destroyedCount + " serial="
                   + (surfaceWidth > 0 ? surfaceSerial : -1) + " healStreak=" + healStreak
                   + " hiddenForModal=" + hiddenForModal + " size=" + surfaceWidth
                   + "x" + surfaceHeight + " fmt=" + surfaceFormat + " req=(" + reqX + "," + reqY + "," + reqW + "x"
                   + reqH + ") onScreen=(" + onScreenX + "," + onScreenY + "," + onScreenW + "x" + onScreenH
                   + ") last=" + lastAction;
        }
        // rect  UI   attach  Runnable
        return base + " rect=[" + rectOnScreen() + "]";
    }
}
