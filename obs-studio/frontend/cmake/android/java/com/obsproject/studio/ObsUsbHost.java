/*
 *  root  USB  android-shell/android/java/org/qtproject/example/obs_shell/ObsUsbHost.java
 *  action
 *
 *  Android Framework
 * openDevice  fd OBS JNI native
 * frontend/widgets/OBSAndroidUsb.cpp QJniObject  public static
 *  libobs  obs_android_usb_* android-capture/uvc-input.c
 *
 *  import android.*  java.*  import QtContext  native
 * org.qtproject.qt.android.QtNative.getContext()
 * Qt  Java
 */
package com.obsproject.studio;

import android.app.PendingIntent;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.hardware.usb.UsbDevice;
import android.hardware.usb.UsbDeviceConnection;
import android.hardware.usb.UsbManager;
import android.os.Build;
import android.util.Log;

import java.util.HashMap;
import java.util.LinkedHashMap;
import java.util.Map;

public final class ObsUsbHost {
    private static final String TAG = "OBS-usb";

    /** UsbManager.requestPermission  Intent */
    public static final String PERMISSION_ACTION = "com.obsproject.studio.USB_PERMISSION";
    /**
     *  ACTION_USB_DEVICE_ATTACHED
     * receiver
     * onReceive
     */
    public static final String TEST_HOTPLUG_ACTION = "com.obsproject.studio.USB_TEST_HOTPLUG";

    /** / open  fd  */
    private static final int MAX_CONNECTIONS = 8;

    private static Context context;
    private static UsbManager manager;
    private static UsbReceiver receiver;
    private static boolean receiverRegistered = false;

    /** close  fd  */
    private static final LinkedHashMap<String, UsbDeviceConnection> connections = new LinkedHashMap<>();

    /** /dev/bus/usb/NNN/MMM
     *   scrub()  */
    private static final char ENTRY_SEP = ';';
    private static final char FIELD_SEP = '|';

    private static int hotplugEvents = 0;
    private static String lastAction = "<none>";
    private static String lastPermissionResult = "<none>";

    private ObsUsbHost() {}

    /** native  obs_startup  */
    public static synchronized boolean install(Context ctx) {
        if (ctx == null) {
            Log.e(TAG, "install(null)   ContextUSB");
            return false;
        }
        context = ctx.getApplicationContext();
        manager = (UsbManager) context.getSystemService(Context.USB_SERVICE);
        if (manager == null) {
            Log.e(TAG, "getSystemService(USB_SERVICE)  null   USB Host?");
            return false;
        }
        if (!receiverRegistered) {
            receiver = new UsbReceiver();
            IntentFilter f = new IntentFilter();
            f.addAction(UsbManager.ACTION_USB_DEVICE_ATTACHED);
            f.addAction(UsbManager.ACTION_USB_DEVICE_DETACHED);
            f.addAction(PERMISSION_ACTION);
            f.addAction(TEST_HOTPLUG_ACTION);
            /* Android 14(targetSdk 34+)  receiver
             *  App NOT_EXPORTED  */
            int flags = 0;
            if (Build.VERSION.SDK_INT >= 33)
                flags = Context.RECEIVER_NOT_EXPORTED;
            context.registerReceiver(receiver, f, flags);
            receiverRegistered = true;
        }
        Log.i(TAG, "USB receiver=" + receiverRegistered + "=" + manager.getDeviceList().size());
        return true;
    }

    public static synchronized boolean isInstalled() {
        return manager != null && receiverRegistered;
    }

    public static synchronized int hotplugEvents() {
        return hotplugEvents;
    }

    public static synchronized String lastAction() {
        return lastAction;
    }

    public static synchronized String lastPermissionResult() {
        return lastPermissionResult;
    }

    public static synchronized int connectionCount() {
        return connections.size();
    }

    /**
     *  App  TEST_HOTPLUG_ACTION
     *  ACTION_USB_DEVICE_ATTACHED
     *  onReceive  +  +
     */
    public static synchronized boolean sendTestHotplug() {
        if (context == null) {
            Log.e(TAG, "sendTestHotplug() install()");
            return false;
        }
        context.sendBroadcast(new Intent(TEST_HOTPLUG_ACTION).setPackage(context.getPackageName()));
        return true;
    }

    /** "name|label|hasPermission" native  obs_android_usb_device */
    public static synchronized String snapshot() {
        if (manager == null)
            return "";
        StringBuilder sb = new StringBuilder();
        HashMap<String, UsbDevice> devices = manager.getDeviceList();
        for (UsbDevice d : devices.values()) {
            if (sb.length() > 0)
                sb.append(ENTRY_SEP);
            sb.append(d.getDeviceName()).append(FIELD_SEP).append(labelOf(d)).append(FIELD_SEP)
              .append(manager.hasPermission(d) ? "1" : "0");
        }
        return sb.toString();
    }

    /** vid:pid +  + getProductName()  API 31  */
    private static String labelOf(UsbDevice d) {
        String product = null;
        if (Build.VERSION.SDK_INT >= 31) {
            try {
                product = d.getProductName();
            } catch (SecurityException e) {
                product = null; /* ， */
            } catch (IllegalArgumentException e) {
                product = null;
            }
        }
        StringBuilder sb = new StringBuilder();
        sb.append(String.format("%04x:%04x", d.getVendorId(), d.getProductId()));
        if (product != null && !product.isEmpty())
            sb.append(' ').append(scrub(product));
        return sb.toString();
    }

    /**  */
    private static String scrub(String s) {
        StringBuilder out = new StringBuilder(s.length());
        for (int i = 0; i < s.length(); i++) {
            char c = s.charAt(i);
            out.append(c == ENTRY_SEP || c == FIELD_SEP || Character.isISOControl(c) ? ' ' : c);
        }
        return out.toString();
    }

    private static UsbDevice find(String name) {
        if (manager == null || name == null)
            return null;
        return manager.getDeviceList().get(name);
    }

    /** 0= 1= -1= */
    public static synchronized int requestPermission(String name) {
        UsbDevice d = find(name);
        if (d == null) {
            Log.w(TAG, "requestPermission(" + name + ")");
            return -1;
        }
        if (manager.hasPermission(d))
            return 0;
        int piFlags = PendingIntent.FLAG_IMMUTABLE;
        PendingIntent pi = PendingIntent.getBroadcast(context, 0, new Intent(PERMISSION_ACTION).setPackage(context.getPackageName()), piFlags);
        manager.requestPermission(d, pi);
        Log.i(TAG, "USB" + d.getDeviceName());
        return 1;
    }

    /**  getFileDescriptor()>=0 /  /   -1 */
    public static synchronized int openFd(String name) {
        UsbDevice d = find(name);
        if (d == null) {
            Log.w(TAG, "openFd(" + name + ")");
            return -1;
        }
        if (!manager.hasPermission(d)) {
            Log.w(TAG, "openFd(" + name + ") USB  requestPermission");
            return -1;
        }
        UsbDeviceConnection existing = connections.get(name);
        if (existing != null) {
            /* fd
             * GET probe  -1
             *  fd  native  */
            Log.w(TAG, "openFd(" + name + ")fd=" + existing.getFileDescriptor() + "fd");
            connections.remove(name);
            existing.close();
        }
        if (connections.size() >= MAX_CONNECTIONS) {
            Log.e(TAG, "openFd(" + name + ")" + MAX_CONNECTIONS + "English text");
            return -1;
        }
        UsbDeviceConnection conn = manager.openDevice(d);
        if (conn == null) {
            Log.e(TAG, "openDevice(" + name + ")  null");
            return -1;
        }
        int fd = conn.getFileDescriptor();
        if (fd < 0) {
            Log.e(TAG, "openDevice(" + name + ")  getFileDescriptor()=" + fd);
            conn.close();
            return -1;
        }
        connections.put(name, conn);
        Log.i(TAG, "openFd(" + name + ") = " + fd);
        return fd;
    }

    /**  fd  native  fd */
    public static synchronized void closeFd(int fd) {
        if (fd < 0)
            return;
        String key = null;
        UsbDeviceConnection conn = null;
        for (Map.Entry<String, UsbDeviceConnection> e : connections.entrySet()) {
            if (e.getValue().getFileDescriptor() == fd) {
                key = e.getKey();
                conn = e.getValue();
                break;
            }
        }
        if (conn == null) {
            Log.i(TAG, "closeFd(" + fd + ")");
            return;
        }
        connections.remove(key);
        conn.close();
        Log.i(TAG, "closeFd(" + fd + ")" + key);
    }

    /**  fd native  closeFd  */
    private static synchronized void dropDisconnected() {
        if (manager == null)
            return;
        HashMap<String, UsbDevice> present = manager.getDeviceList();
        connections.entrySet().removeIf(e -> {
            if (present.containsKey(e.getKey()))
                return false;
            e.getValue().close();
            Log.i(TAG, "dropDisconnected" + e.getKey());
            return true;
        });
    }

    private static final class UsbReceiver extends BroadcastReceiver {
        @Override
        public void onReceive(Context ctx, Intent intent) {
            String action = intent == null ? "<null>" : intent.getAction();
            if (action == null)
                action = "<null>";
            boolean plug = UsbManager.ACTION_USB_DEVICE_ATTACHED.equals(action)
                           || UsbManager.ACTION_USB_DEVICE_DETACHED.equals(action)
                           || TEST_HOTPLUG_ACTION.equals(action);
            if (plug)
                hotplugEvents++;
            lastAction = action;

            if (PERMISSION_ACTION.equals(action)) {
                boolean granted = intent.getBooleanExtra(UsbManager.EXTRA_PERMISSION_GRANTED, false);
                lastPermissionResult = granted ? "granted" : "denied";
                Log.i(TAG, "USB" + lastPermissionResult);
            }
            if (UsbManager.ACTION_USB_DEVICE_DETACHED.equals(action)) {
                /* getParcelableExtra(String, Class)  API 33minSdk  29
                 *  Android 9~12  NoSuchMethodError
                 *  SDK_INT  */
                UsbDevice d = Build.VERSION.SDK_INT >= 33 ? intent.getParcelableExtra(UsbManager.EXTRA_DEVICE, UsbDevice.class)
                                                          : intent.getParcelableExtra(UsbManager.EXTRA_DEVICE);
                if (d != null) {
                    UsbDeviceConnection conn = connections.remove(d.getDeviceName());
                    if (conn != null)
                        conn.close(); /*  remove  close  fd */
                }
            }
            dropDisconnected();
            Log.i(TAG, "English text" + action + "English text" + hotplugEvents + "English text"
                       + (manager == null ? -1 : manager.getDeviceList().size()) + "）");
        }
    }
}
