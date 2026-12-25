// 3-2  AOBS   Qt  EGL/Qt
//
// plan.md 8.17 "English text"
// W)  EGL share group  +  share  EGLImage
// Q) QOpenGLWidget FBOnative surfaceQt  widget
// S) Qt for Android "SurfaceView" widget  EGL_DRAW surface
//
// OBSQTDisplay::QTToGSWindow()  success=false
#pragma once

#include <QString>

class QWidget;

/*  EGL/GLES ** GUI ** eglMakeCurrent Qt  */
QString runGlShareProbe();

/* Qt  **GUI **host  widget widget
 *  s1-cycle.sh  */
QString runQtGlProbe(QWidget *host);
