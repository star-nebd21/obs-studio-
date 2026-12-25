// Bplan.md  3-2 B-1  Java SurfaceView  ANativeWindow  gs_init_data
// android-shell/obs_display_host.{h,cpp}
// *  com/obsproject/studio/ObsDisplayHost
// * attach ****x,y,w,h dp+
// "OBS  Qt"
#pragma once

#include <QObject>
#include <QString>
#include <cstdint>
#include <functional>

// "English text"
struct ObsDisplaySurface {
    void *window;      // ANativeWindow*， ANativeWindow_fromSurface
    uint32_t javaW;    // Java surfaceChanged
    uint32_t javaH;
    uint32_t windowW;  // ANativeWindow_getWidth
    uint32_t windowH;
    int javaFormat;    // surfaceChanged  fmt（PixelFormat ）
    QString rect;      // Java  view  "left,top,width,height"
};

// surface  +  (x,y,w,h) detail "English text"
// "surface"
bool obsAndroidDisplayAttach(int x, int y, int w, int h, QString *detail);

// B-3  move/resize  SurfaceView
// surfaceChanged false attach
bool obsAndroidDisplayUpdateRect(int x, int y, int w, int h, QString *detail);

// surface  ANativeWindow*
// attach obs_display_create  obsAndroidDisplayRelease
bool obsAndroidDisplayAcquire(ObsDisplaySurface *out, QString *detail);

// acquire swapchain  gl_windowinfo
void obsAndroidDisplayRelease(void *window);

// surfaceDestroyed native  display
bool obsAndroidDisplayDetach(QString *detail);

// attach/created/changed/destroyed  +  + rect/
QString obsAndroidDisplayStatus();

// B-8Java  surface   surfaceCreated +1
// -1native "/  /"
// "lost  gained"B-8
// " obs_display
// "
int obsAndroidDisplaySerial();

// 3-3 **** SurfaceViewsetZOrderOnTop(true) + addContentView
// Qt / z   "English text"
// visible=false  INVISIBLESurfaceView  VISIBLE Surface
// 7ms  surfaceDestroyedGONE  INVISIBLE INVISIBLE  relayout
// B-8  obs_displayvisible=true  VISIBLE created+changed

// **** obs_display B-8 Java
// false
bool obsAndroidDisplaySetVisible(bool visible);

// logcattag "OBS-display" Java  tag grep
// blog logcatAPK  debuggablerun-as
// blog logcat
void obsAndroidDisplayLog(const char *fmt, ...);

// Java surface  ObsDisplayHost.java
// EVENT_DESTROYED/EVENT_CREATED/EVENT_CHANGED
enum ObsAndroidSurfaceEvent {
    ObsAndroidSurfaceDestroyed = 0,
    ObsAndroidSurfaceCreated = 1,
    ObsAndroidSurfaceChanged = 2,
    /* B-7 **** Java  native "English text"/
     * 0~2  ObsDisplayHost.java  EVENT_*  */
    ObsAndroidSurfaceRevoked = 3,  // ： obs_display， Java
    ObsAndroidSurfaceGranted = 4, // ： CreateDisplay
};

// B-4/B-8 ****"English text"Java  SurfaceView
// CreateDisplay
// // preview  attach
// "English text"2026-09-06 00:25 plan.md  3-3
// false =  Java true
// Java  surface  RegisterNatives  nativeSurfaceEvent ctx
// OBSQTDisplay::onAndroidSurfaceEvent
bool obsAndroidDisplayClaimLifecycle(QObject *ctx, std::function<void(int)> onSurfaceEvent);
// 0x0
void obsAndroidDisplayReleaseLifecycle(QObject *ctx);

// ctx  Java SurfaceView
// releaseDisplay  detach
// obs_display Java
bool obsAndroidDisplayIsLifecycleOwner(QObject *ctx);

// B-7  / Multiview****"English text"
// **** ObsAndroidSurfaceRevoked
// obs_display release/ ObsAndroidSurfaceGranted CreateDisplay
// 18:26 plan.md  B-7Android ****
// Qt  DecorView  QtWindow  ViewSurfaceView  1
// preview
// 2026-09-06 00:50 "Java"
bool obsAndroidDisplayClaimLifecyclePreemptive(QObject *ctx, std::function<void(int)> onSurfaceEvent);

// nullptr3-3 "English text"****
// obsAndroidDisplayIsLifecycleOwner
// ctx  true
QObject *obsAndroidDisplayLifecycleOwner();
