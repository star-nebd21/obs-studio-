// 3 Java SurfaceView  ANativeWindow  gs_init_data
#pragma once

#include <QString>
#include <cstdint>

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

// surface  detail "English text""surface"
bool obsDisplayHostAttach(int widthDp, int heightDp, QString *detail);

// surface  ANativeWindow*
// obsDisplayHostAttach obs_display_create  obsDisplayHostRelease
bool obsDisplayHostAcquire(ObsDisplaySurface *out, QString *detail);

// obsDisplayHostAcquire swapchain  gl_windowinfo
void obsDisplayHostRelease(void *window);

// surfaceDestroyed native  display
bool obsDisplayHostDetach(QString *detail);

// attach/created/changed/destroyed  +  + rect
QString obsDisplayHostStatus();
