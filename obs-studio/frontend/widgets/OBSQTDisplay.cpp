#include "OBSQTDisplay.hpp"

#include <utility/display-helpers.hpp>
#include <utility/SurfaceEventFilter.hpp>

#if !defined(_WIN32) && !defined(__APPLE__)
#include <obs-nix-platform.h>
#endif

#include <QWindow>
#ifdef ENABLE_WAYLAND
#include <QApplication>
#if QT_VERSION < QT_VERSION_CHECK(6, 9, 0)
#include <qpa/qplatformnativeinterface.h>
#endif
#endif

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#endif

#ifdef __ANDROID__
#include "OBSAndroidDisplay.hpp"
#endif

#include "moc_OBSQTDisplay.cpp"

static inline long long color_to_int(const QColor &color)
{
	auto shift = [&](unsigned val, int shift) {
		return ((val & 0xff) << shift);
	};

	return shift(color.red(), 0) | shift(color.green(), 8) | shift(color.blue(), 16) | shift(color.alpha(), 24);
}

static inline QColor rgba_to_color(uint32_t rgba)
{
	return QColor::fromRgb(rgba & 0xFF, (rgba >> 8) & 0xFF, (rgba >> 16) & 0xFF, (rgba >> 24) & 0xFF);
}

/*  B  Android  Qt-winId  Java SurfaceView
 * ANativeWindow OBSAndroidDisplay.hpp Android
 *  static  -Wunused-function + -Werror */
#ifndef __ANDROID__
static bool QTToGSWindow(QWindow *window, gs_window &gswindow)
{
	bool success = true;

#ifdef _WIN32
	gswindow.hwnd = (HWND)window->winId();
#elif __APPLE__
	gswindow.view = (id)window->winId();
#else
	switch (obs_get_nix_platform()) {
	case OBS_NIX_PLATFORM_X11_EGL:
		gswindow.id = window->winId();
		gswindow.display = obs_get_nix_platform_display();
		break;
#ifdef ENABLE_WAYLAND
	case OBS_NIX_PLATFORM_WAYLAND: {
#if QT_VERSION < QT_VERSION_CHECK(6, 9, 0)
		QPlatformNativeInterface *native = QGuiApplication::platformNativeInterface();
		gswindow.display = native->nativeResourceForWindow("surface", window);
#else
		gswindow.display = (void *)window->winId();
#endif
		success = gswindow.display != nullptr;
		break;
	}
#endif
	default:
		success = false;
		break;
	}
#endif
	return success;
}
#endif // !__ANDROID__ (QTToGSWindow)

OBSQTDisplay::OBSQTDisplay(QWidget *parent, Qt::WindowFlags flags) : QWidget(parent, flags)
{
	setAttribute(Qt::WA_PaintOnScreen);
	setAttribute(Qt::WA_StaticContents);
	setAttribute(Qt::WA_NoSystemBackground);
	setAttribute(Qt::WA_OpaquePaintEvent);
	setAttribute(Qt::WA_DontCreateNativeAncestors);
	setAttribute(Qt::WA_NativeWindow);

	auto windowVisible = [this](bool visible) {
		if (!visible) {
			/* Android **** releaseDisplay removeView
			 *  B-4 Android  Java surfaceDestroyed
			 *  onAndroidSurfaceEvent obs_display view  */
#if !defined(_WIN32) && !defined(__APPLE__) && !defined(__ANDROID__)
			releaseDisplay();
#endif
			return;
		}

		if (!display) {
			CreateDisplay();
		} else {
			QSize size = GetPixelSize(this);
			obs_display_resize(display, size.width(), size.height());
		}
	};

	auto screenChanged = [this](QScreen *) {
		CreateDisplay();

		QSize size = GetPixelSize(this);
		obs_display_resize(display, size.width(), size.height());
	};

	connect(windowHandle(), &QWindow::visibleChanged, this, windowVisible);
	connect(windowHandle(), &QWindow::screenChanged, this, screenChanged);

	windowHandle()->installEventFilter(new SurfaceEventFilter(this));

	/* B-4/B-8Android / Qt  visibleChanged/ Java
	 * surface **** OBSQTDisplay +
	 * // preview CreateDisplay
	 *  attach    attach */
}

OBSQTDisplay::~OBSQTDisplay()
{
#ifdef __ANDROID__
	/*  OBSQTDisplay  0x0
	   surface （ B-4 ） */
	obsAndroidDisplayReleaseLifecycle(this);
#endif
	releaseDisplay();
}

void OBSQTDisplay::DestroyDisplay()
{
	releaseDisplay();
	destroying = true;
}

void OBSQTDisplay::releaseDisplay()
{
	/*  obs_displayOBSDisplay   obs_display_destroy  obs_enter_graphics
	 * gs_swapchain_destroyeglDestroySurface + ANativeWindow_release Java
	 *  */
	display = nullptr;
#ifdef __ANDROID__
	androidSerial = -1;

	/*  SurfaceView  surfaceDestroyed  S1 /
	 * ****Java  SurfaceView//
	 *  preview  removeView
	 * 2026-09-06 00:50   surfaceCreated#2 + surfaceChanged#5 1076x599  1ms
	 * releaseDisplay  obs_display  display=nullptr
	 *  */
	if (!obsAndroidDisplayIsLifecycleOwner(this)) {
		obsAndroidDisplayLog("releaseDisplayctx=%p  obs_display SurfaceView",
				     (void *)this);
		return;
	}

	QString detachDetail;
	obsAndroidDisplayDetach(&detachDetail);
	obsAndroidDisplayLog("releaseDisplay %s | %s", qUtf8Printable(detachDetail),
			     qUtf8Printable(obsAndroidDisplayStatus()));
#endif
}

QColor OBSQTDisplay::GetDisplayBackgroundColor() const
{
	return rgba_to_color(backgroundColor);
}

void OBSQTDisplay::SetDisplayBackgroundColor(const QColor &color)
{
	uint32_t newBackgroundColor = (uint32_t)color_to_int(color);

	if (newBackgroundColor != backgroundColor) {
		backgroundColor = newBackgroundColor;
		UpdateDisplayBackgroundColor();
	}
}

void OBSQTDisplay::UpdateDisplayBackgroundColor()
{
	obs_display_set_background_color(display, backgroundColor);
}

#ifdef __ANDROID__
/*  = mapToGlobal()  DPR = GetPixelSize( DPR)
 * CreateDisplay resizeEvent/OnMove  */
static QRect AndroidScreenRectPx(QWidget *w)
{
	const qreal dpr = w->devicePixelRatioF();
	const QPoint g = w->mapToGlobal(QPoint(0, 0));
	const QSize px = GetPixelSize(w);
	return QRect(qRound(g.x() * dpr), qRound(g.y() * dpr), px.width(), px.height());
}
#endif

void OBSQTDisplay::CreateDisplay()
{
	if (display) {
		return;
	}

	if (destroying) {
		return;
	}

	if (!windowHandle()->isExposed()) {
		return;
	}

#ifdef __ANDROID__
	/*  B3-2 B-2/B-4attach  Java / SurfaceView  surface
	 *  createDisplayFromExistingSurface  ANativeWindow*  obs_display gl-android
	 *  M2  1x1 pbufferB-4
	 * createDisplayFromExistingSurface()view    attach */
	const QRect r = AndroidScreenRectPx(this);

	/*  attachJava  SurfaceView/
	 * preview attach
	 * B-7 ****/Multiview  OBSQTDisplay parent=nullptr
	 *    Android
	 *  preview  00:50  */
	if (androidSuspended)
		return;

	const bool preemptive = isWindow();
	auto onSurface = [this](int what) { onAndroidSurfaceEvent(what); };
	const bool claimed =
		preemptive ? obsAndroidDisplayClaimLifecyclePreemptive(this, onSurface)
			   : obsAndroidDisplayClaimLifecycle(this, onSurface);
	if (!claimed)
		return;

	QString attachDetail;
	if (!obsAndroidDisplayAttach(r.x(), r.y(), r.width(), r.height(), &attachDetail)) {
		obsAndroidDisplayLog("CreateDisplay: attach  obs_display  %s", qUtf8Printable(attachDetail));
		return;
	}

	if (!createDisplayFromExistingSurface()) {
		obsAndroidDisplayLog("CreateDisplay: obs_display_create   %s",
				     qUtf8Printable(obsAndroidDisplayStatus()));
		QString detachDetail;
		obsAndroidDisplayDetach(&detachDetail);
		return;
	}

	obsAndroidDisplayLog("CreateDisplay:   %s", qUtf8Printable(obsAndroidDisplayStatus()));
#else
	QSize size = GetPixelSize(this);

	gs_init_data info = {};
	info.cx = size.width();
	info.cy = size.height();
	info.format = GS_BGRA;
	info.zsformat = GS_ZS_NONE;

	if (!QTToGSWindow(windowHandle(), info.window)) {
		return;
	}

	display = obs_display_create(&info, backgroundColor);
#endif

	emit DisplayCreated(this);
}

#ifdef __ANDROID__
/*  Java  surface  ANativeWindow  obs_displayattach
 * surfaceEvent  serial true */
bool OBSQTDisplay::createDisplayFromExistingSurface()
{
	if (display) {
		return true;
	}

	ObsDisplaySurface surf;
	QString acquireDetail;
	if (!obsAndroidDisplayAcquire(&surf, &acquireDetail)) {
		obsAndroidDisplayLog("createDisplay: acquire   %s", qUtf8Printable(acquireDetail));
		return false;
	}

	QSize size = GetPixelSize(this);

	/*  Java  */
	if (surf.javaW != (uint32_t)size.width() || surf.javaH != (uint32_t)size.height()) {
		obsAndroidDisplayLog("createDisplay:    %dx%dJava=%ux%u=%ux%u%s",
				     size.width(), size.height(), surf.javaW, surf.javaH, surf.windowW, surf.windowH,
				     qUtf8Printable(obsAndroidDisplayStatus()));
	}

	gs_init_data info = {};
	info.cx = size.width();
	info.cy = size.height();
	info.format = GS_BGRA;
	info.zsformat = GS_ZS_NONE;
	info.window.surface = surf.window;

	display = obs_display_create(&info, backgroundColor);
	androidSerial = display ? obsAndroidDisplaySerial() : -1;

	/* swapchain  gl_windowinfo_create  ANativeWindow
	 * fromSurface  */
	obsAndroidDisplayRelease(surf.window);

	obsAndroidDisplayLog("createDisplay: obs_display=%s  serial=%d =%p %ux%u",
			     display ? "English text" : "NULL", androidSerial, surf.window, surf.windowW, surf.windowH);
	return display != nullptr;
}

/* B-8Java "English text"created/changed/destroyed
 *
 *  attach
 *   serial < 0     surface obs_display
 *                   present  B-8  6890  BufferQueue abandoned
 *   serial     ANativeWindow  obs_display
 *   serial     changed
 *  DisplayCreatedOBSBasic::addDisplay  RenderMain  obs_display  */
void OBSQTDisplay::onAndroidSurfaceEvent(int what)
{
	/* B-7  native Java  0~2/
	 * Revoked **** releaseDisplay "
	 * obs_display SurfaceView"   attach
	 *  view  Java  destroyed  */
	if (what == ObsAndroidSurfaceRevoked) {
		androidSuspended = true;
		releaseDisplay();
		obsAndroidDisplayLog("B-7 ctx=%p  obs_displayJava", (void *)this);
		return;
	}
	if (what == ObsAndroidSurfaceGranted) {
		androidSuspended = false;
		obsAndroidDisplayLog("B-7 ctx=%p  CreateDisplay", (void *)this);
		CreateDisplay();
		return;
	}

	const int serial = obsAndroidDisplaySerial();

	if (serial < 0) {
		if (display) {
			display = nullptr;
			androidSerial = -1;
			obsAndroidDisplayLog("surfaceEvent#%dJava    obs_display", what);
		}
		return;
	}

	if (display && serial == androidSerial)
		return; // ，

	if (display) {
		display = nullptr;
		obsAndroidDisplayLog("surfaceEvent#%dserial %d  %d  obs_display", what,
				     androidSerial, serial);
		androidSerial = -1;
	}

	if (destroying)
		return;
	if (!windowHandle() || !windowHandle()->isExposed()) {
		obsAndroidDisplayLog("surfaceEvent#%dserial=%d  exposed/paint", what,
				     serial);
		return;
	}

	if (createDisplayFromExistingSurface()) {
		emit DisplayCreated(this);
		obsAndroidDisplayLog("surfaceEvent#%d  %s", what,
				     qUtf8Printable(obsAndroidDisplayStatus()));
	} else {
		obsAndroidDisplayLog("surfaceEvent#%d  %s", what,
				     qUtf8Printable(obsAndroidDisplayStatus()));
	}
}
#endif


void OBSQTDisplay::paintEvent(QPaintEvent *event)
{
	CreateDisplay();

	QWidget::paintEvent(event);
}

void OBSQTDisplay::moveEvent(QMoveEvent *event)
{
	QWidget::moveEvent(event);

	OnMove();
}

bool OBSQTDisplay::nativeEvent(const QByteArray &, void *message, qintptr *)
{
#ifdef _WIN32
	const MSG &msg = *static_cast<MSG *>(message);
	switch (msg.message) {
	case WM_DISPLAYCHANGE:
		OnDisplayChange();
	}
#else
	UNUSED_PARAMETER(message);
#endif

	return false;
}

void OBSQTDisplay::resizeEvent(QResizeEvent *event)
{
	QWidget::resizeEvent(event);

	CreateDisplay();

	if (isVisible() && display) {
		QSize size = GetPixelSize(this);
		obs_display_resize(display, size.width(), size.height());
#ifdef __ANDROID__
		/* B-3 Java SurfaceView  buffer  obs_display_resize
		 *  */
		const QRect r = AndroidScreenRectPx(this);
		QString d;
		obsAndroidDisplayUpdateRect(r.x(), r.y(), r.width(), r.height(), &d);
#endif
	}

	emit DisplayResized();
}

QPaintEngine *OBSQTDisplay::paintEngine() const
{
	return nullptr;
}

void OBSQTDisplay::OnMove()
{
	if (display) {
		obs_display_update_color_space(display);
#ifdef __ANDROID__
		/*  JavaSurfaceView  */
		const QRect r = AndroidScreenRectPx(this);
		QString d;
		obsAndroidDisplayUpdateRect(r.x(), r.y(), r.width(), r.height(), &d);
#endif
	}
}

void OBSQTDisplay::OnDisplayChange()
{
	if (display) {
		obs_display_update_color_space(display);
	}
}
