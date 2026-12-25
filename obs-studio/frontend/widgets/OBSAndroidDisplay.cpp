#include "OBSAndroidDisplay.hpp"

#ifdef __ANDROID__

#include <QJniEnvironment>
#include <QJniObject>
#include <QPointer>
#include <QApplication>
#include <QMouseEvent>
#include <QWidget>

#include <android/native_window.h>
#include <android/native_window_jni.h>
#include <android/log.h>

#include <cstdarg>
#include <cstdio>
#include <jni.h>
#include <mutex>

#include <obs.hpp>

/* Java frontend/cmake/android/java/com/obsproject/studio/ObsDisplayHost.java
 *  public static  QJniObject::callStaticObjectMethod / callStaticMethod */
static const char kDisplayHostClass[] = "com/obsproject/studio/ObsDisplayHost";

/*  Activity ContextaddContentView  Activity S1
 * .qoder/s1-display-api.log USB/   Context */
static QJniObject hostActivity()
{
	return QJniObject::callStaticObjectMethod("org/qtproject/qt/android/QtNative", "activity",
						  "()Landroid/app/Activity;");
}

static QString jstringToQString(const QJniObject &s)
{
	if (!s.isValid())
		return QString();
	return s.toString();
}

static int callInt(const char *method)
{
	return QJniObject::callStaticMethod<jint>(kDisplayHostClass, method, "()I");
}

static QString callString(const char *method)
{
	return jstringToQString(QJniObject::callStaticObjectMethod(kDisplayHostClass, method, "()Ljava/lang/String;"));
}

/*  ObsDisplayHost.java  TAG  `logcat -s OBS-display`
 * Java  surface  native  */
static const char kDisplayTag[] = "OBS-display";

void obsAndroidDisplayLog(const char *fmt, ...)
{
	char buf[2048];
	va_list args;
	va_start(args, fmt);
	vsnprintf(buf, sizeof(buf), fmt, args);
	va_end(args);

	__android_log_print(ANDROID_LOG_INFO, kDisplayTag, "%s", buf);
	blog(LOG_INFO, "%s: %s", kDisplayTag, buf);
}

int obsAndroidDisplaySerial()
{
	return (int)QJniObject::callStaticMethod<jint>(kDisplayHostClass, "surfaceSerial", "()I");
}

bool obsAndroidDisplaySetVisible(bool visible)
{
	const jboolean ok = QJniObject::callStaticMethod<jboolean>(kDisplayHostClass, "setVisible", "(Z)Z",
								   visible ? JNI_TRUE : JNI_FALSE);
	/* Java  view/
	 * false "English text" attach  detach
	 *  */
	obsAndroidDisplayLog("3-3 setVisible(%s) → Java %s", visible ? "true" : "false",
			     ok ? "English text" : "English text");
	return ok != 0;
}

/* ===================== B-4/B-8 Java surface   native  =====================
 *
 * Android /+ SurfaceView  Surface attach Qt
 * QWindow::visibleChanged releaseDisplay  obs_display
 *  ANativeWindow   plan.md  B-4
 *
 * B-8 "English text""+" surface
 *  lost/gained
 *  Java OBSQTDisplay  obsAndroidDisplaySerial()
 *   "English text"
 *
 *  native  **Android UI ** Qt attach()  Qt
 * surfaceChanged   Qt::QueuedConnection
 * obs_display_destroy /  OBSQTDisplay  Qt  */

static std::mutex g_lifecycleMutex;
static QPointer<QObject> g_lifecycleCtx; //  Qt （OBSQTDisplay）
static std::function<void(int)> g_onSurfaceEvent;
/* B-7   "English text"
 *  */
static QPointer<QObject> g_parkedCtx;
static std::function<void(int)> g_onParkedEvent;

static void postSurfaceEventTo(QObject *ctx, const std::function<void(int)> &fn, int what)
{
	if (!ctx || !fn)
		return;
	/*  ctx Qt ctx Qt  */
	QMetaObject::invokeMethod(ctx, [fn, what] { fn(what); }, Qt::QueuedConnection);
}

static void postSurfaceEvent(int what)
{
	QObject *ctx = nullptr;
	std::function<void(int)> fn;
	{
		std::lock_guard<std::mutex> lk(g_lifecycleMutex);
		if (!g_lifecycleCtx)
			return;
		ctx = g_lifecycleCtx.data();
		fn = g_onSurfaceEvent;
	}
	postSurfaceEventTo(ctx, fn, what);
}

static void jniSurfaceEvent(JNIEnv *, jclass, jint what)
{
	postSurfaceEvent((int) what);
}

/* B-5 Java SurfaceView  Qt OBSBasicPreview
 * g_lifecycleCtx  widgetnative  Android UI    Qt  sendEvent
 *  widget  devicePixelRatioF()  Qt
 * SurfaceView zOrderOnTop  Qt  */
static void jniTouch(JNIEnv *, jclass, jint action, jfloat xPx, jfloat yPx)
{
	QPointer<QObject> ctx;
	{
		std::lock_guard<std::mutex> lk(g_lifecycleMutex);
		ctx = g_lifecycleCtx;
	}
	if (!ctx)
		return;

	QMetaObject::invokeMethod(
		ctx.data(),
		[ctx, action, xPx, yPx] {
			QWidget *w = qobject_cast<QWidget *>(ctx.data());
			if (!w)
				return;
			const qreal dpr = w->devicePixelRatioF();
			const QPointF local(xPx / dpr, yPx / dpr);

			QEvent::Type type;
			Qt::MouseButton button = Qt::NoButton;
			Qt::MouseButtons buttons = Qt::NoButton;
			switch (action) {
			case 0: // ACTION_DOWN
				type = QEvent::MouseButtonPress;
				button = Qt::LeftButton;
				buttons = Qt::LeftButton;
				break;
			case 2: // ACTION_MOVE（，buttons ）
				type = QEvent::MouseMove;
				button = Qt::LeftButton;
				buttons = Qt::LeftButton;
				break;
			case 1: // ACTION_UP
			case 3: // ACTION_CANCEL
				type = QEvent::MouseButtonRelease;
				button = Qt::LeftButton;
				buttons = Qt::NoButton;
				break;
			default: // /hover ，pinch
				return;
			}

			const QPointF global = QPointF(w->mapToGlobal(local.toPoint()));
			/* B-5 "English text"build 80 "English text"
			 *   Java   ctx
			 *   OBS  handler **ACTION_MOVE **
			 *  logcat  */
			if (type != QEvent::MouseMove)
				obsAndroidDisplayLog("B-5 %s px=(%d,%d)  (%.0f,%.0f) %s%s",
						     action == 0 ? "DOWN" : (action == 1 ? "UP" : "CANCEL"), (int)xPx,
						     (int)yPx, local.x(), local.y(), qUtf8Printable(w->objectName()),
						     w->metaObject()->className());
			QMouseEvent ev(type, local, global, button, buttons, Qt::NoModifier);
			QApplication::sendEvent(w, &ev);
		},
		Qt::QueuedConnection);
}

static const JNINativeMethod kSurfaceNatives[] = {
	{(char *) "nativeSurfaceEvent", (char *) "(I)V", (void *) jniSurfaceEvent},
	{(char *) "nativeTouch", (char *) "(IFF)V", (void *) jniTouch},
};

static void ensureSurfaceNativesRegistered()
{
	static std::once_flag once;
	std::call_once(once, [] {
		QJniEnvironment env;
		if (!env.isValid()) {
			blog(LOG_WARNING, "OBSAndroidDisplay[Android]: B-4  native JNIEnv");
			return;
		}
		jclass clazz = env.jniEnv()->FindClass(kDisplayHostClass);
		if (!clazz) {
			env.jniEnv()->ExceptionClear();
			blog(LOG_WARNING, "OBSAndroidDisplay[Android]: B-4 FindClass(%s) surface",
			     kDisplayHostClass);
			return;
		}
		const jint rc = env.jniEnv()->RegisterNatives(clazz, kSurfaceNatives,
							      sizeof(kSurfaceNatives) / sizeof(kSurfaceNatives[0]));
		env.jniEnv()->DeleteLocalRef(clazz);
		if (rc != JNI_OK) {
			env.jniEnv()->ExceptionClear();
			blog(LOG_WARNING, "OBSAndroidDisplay[Android]: B-4 RegisterNatives  rc=%d", (int) rc);
		} else {
			blog(LOG_INFO, "OBSAndroidDisplay[Android]: B-4 surface  native");
		}
	});
}

/* preempt=false  B-8 preempt=true
 * B-7 **** Revoked
 * OBSQTDisplay::releaseDisplay   */
static bool claimCommon(QObject *ctx, std::function<void(int)> onSurfaceEvent, bool preempt)
{
	QPointer<QObject> revokedCtx;
	std::function<void(int)> revokedFn;

	{
		std::lock_guard<std::mutex> lk(g_lifecycleMutex);

		if (g_lifecycleCtx && g_lifecycleCtx.data() != ctx) {
			if (!preempt) {
				obsAndroidDisplayLog("B-8  ctx=%p %p    attach",
						     (void *)g_lifecycleCtx.data(), (void *)ctx);
				return false;
			}
			if (g_parkedCtx) {
				obsAndroidDisplayLog("B-7  %p %p",
						     (void *)g_lifecycleCtx.data(), (void *)g_parkedCtx.data());
				return false;
			}
			revokedCtx = g_lifecycleCtx;
			revokedFn = g_onSurfaceEvent;
			g_parkedCtx = revokedCtx;
			g_onParkedEvent = revokedFn;
			obsAndroidDisplayLog("B-7  %p  %p",
					     (void *)revokedCtx.data(), (void *)ctx);
		}

		g_lifecycleCtx = ctx;
		g_onSurfaceEvent = std::move(onSurfaceEvent);
	}

	if (revokedCtx)
		postSurfaceEventTo(revokedCtx.data(), revokedFn, ObsAndroidSurfaceRevoked);

	obsAndroidDisplayLog("B-8 claimLifecycle ctx=%p（%s）", (void *)ctx, preempt ? "English text" : "English text");
	return true;
}

bool obsAndroidDisplayClaimLifecycle(QObject *ctx, std::function<void(int)> onSurfaceEvent)
{
	return claimCommon(ctx, std::move(onSurfaceEvent), false);
}

bool obsAndroidDisplayClaimLifecyclePreemptive(QObject *ctx, std::function<void(int)> onSurfaceEvent)
{
	return claimCommon(ctx, std::move(onSurfaceEvent), true);
}

void obsAndroidDisplayReleaseLifecycle(QObject *ctx)
{
	QPointer<QObject> promoteCtx;
	std::function<void(int)> promoteFn;

	{
		std::lock_guard<std::mutex> lk(g_lifecycleMutex);

		if (g_lifecycleCtx && g_lifecycleCtx.data() != ctx) {
			obsAndroidDisplayLog("B-8 releaseLifecycle %p %p", (void *)ctx,
					     (void *)g_lifecycleCtx.data());
			return;
		}

		g_lifecycleCtx = nullptr;
		g_onSurfaceEvent = nullptr;

		if (g_parkedCtx) {
			promoteCtx = g_parkedCtx;
			promoteFn = g_onParkedEvent;
			g_parkedCtx = nullptr;
			g_onParkedEvent = nullptr;
			/*  Granted  CreateDisplay claim
			 *  */
			g_lifecycleCtx = promoteCtx;
			g_onSurfaceEvent = promoteFn;
		}
	}

	if (promoteCtx) {
		obsAndroidDisplayLog("B-7  %p CreateDisplay", (void *)promoteCtx.data());
		postSurfaceEventTo(promoteCtx.data(), promoteFn, ObsAndroidSurfaceGranted);
		return;
	}

	obsAndroidDisplayLog("B-8 releaseLifecycle ctx=0x0 surface");
}

bool obsAndroidDisplayIsLifecycleOwner(QObject *ctx)
{
	std::lock_guard<std::mutex> lk(g_lifecycleMutex);

	/*  */
	return !g_lifecycleCtx || g_lifecycleCtx.data() == ctx;
}

QObject *obsAndroidDisplayLifecycleOwner()
{
	std::lock_guard<std::mutex> lk(g_lifecycleMutex);

	return g_lifecycleCtx.data();
}

bool obsAndroidDisplayAttach(int x, int y, int w, int h, QString *detail)
{
	// attach  surfaceCreated  native  Java
	// UnsatisfiedLinkErrorcall_once
	ensureSurfaceNativesRegistered();

	const QJniObject act = hostActivity();
	if (!act.isValid()) {
		if (detail)
			*detail = QStringLiteral("QtNative.activity()");
		return false;
	}

	const jboolean ok = QJniObject::callStaticMethod<jboolean>(kDisplayHostClass, "attach",
								   "(Landroid/app/Activity;IIII)Z",
								   act.object<jobject>(), x, y, w, h);
	if (detail) {
		const QString status = obsAndroidDisplayStatus();
		*detail = ok ? QStringLiteral("attach(%1,%2 %3x%4px) %5").arg(x).arg(y).arg(w).arg(h).arg(status)
			     : QStringLiteral("attach(%1,%2 %3x%4px) %5").arg(x).arg(y).arg(w).arg(h).arg(status);
	}
	return ok != 0;
}

bool obsAndroidDisplayUpdateRect(int x, int y, int w, int h, QString *detail)
{
	const QJniObject act = hostActivity();
	if (!act.isValid()) {
		if (detail)
			*detail = QStringLiteral("updateRect:  QtNative.activity()");
		return false;
	}

	const jboolean ok = QJniObject::callStaticMethod<jboolean>(kDisplayHostClass, "updateRect",
								   "(Landroid/app/Activity;IIII)Z",
								   act.object<jobject>(), x, y, w, h);
	if (detail) {
		*detail = ok ? QStringLiteral("updateRect(%1,%2 %3x%4px)").arg(x).arg(y).arg(w).arg(h)
			     : QStringLiteral("updateRect(%1,%2 %3x%4px)").arg(x).arg(y).arg(w).arg(h);
	}
	return ok != 0;
}

bool obsAndroidDisplayAcquire(ObsDisplaySurface *out, QString *detail)
{
	if (!out)
		return false;

	*out = ObsDisplaySurface{};

	const QJniObject surface =
		QJniObject::callStaticObjectMethod(kDisplayHostClass, "getSurface", "()Landroid/view/Surface;");
	if (!surface.isValid()) {
		if (detail)
			*detail = QStringLiteral("ObsDisplayHost.getSurface()  null   attach  detach");
		return false;
	}

	/* fromSurface  ANativeWindow "This acquires a reference
	 * on the ANativeWindow that is returned; be sure to use ANativeWindow_release()"
	 * swapchain  gl_windowinfo_create
	 *  obsAndroidDisplayRelease  */
	QJniEnvironment env;
	if (!env.isValid()) {
		if (detail)
			*detail = QStringLiteral("JNIEnvQJniEnvironment::isValid=false");
		return false;
	}

	ANativeWindow *window = ANativeWindow_fromSurface(env.jniEnv(), surface.object<jobject>());
	if (!window) {
		if (detail)
			*detail = QStringLiteral("ANativeWindow_fromSurface  nullSurface");
		return false;
	}

	out->window = window;
	out->windowW = (uint32_t)ANativeWindow_getWidth(window);
	out->windowH = (uint32_t)ANativeWindow_getHeight(window);
	out->javaW = (uint32_t)callInt("surfaceWidth");
	out->javaH = (uint32_t)callInt("surfaceHeight");
	out->javaFormat = callInt("surfaceFormat");
	out->rect = callString("rectOnScreen");

	if (detail)
		*detail = QStringLiteral("ANativeWindow=%1x%2  Java surfaceChanged=%3x%4  rect=%5  fmt=%6")
				  .arg(out->windowW)
				  .arg(out->windowH)
				  .arg(out->javaW)
				  .arg(out->javaH)
				  .arg(out->rect.isEmpty() ? QStringLiteral("<>") : out->rect)
				  .arg(out->javaFormat);
	return true;
}

void obsAndroidDisplayRelease(void *window)
{
	if (window)
		ANativeWindow_release((ANativeWindow *)window);
}

bool obsAndroidDisplayDetach(QString *detail)
{
	const jboolean ok = QJniObject::callStaticMethod<jboolean>(kDisplayHostClass, "detach", "()Z");
	if (detail)
		*detail = ok ? QStringLiteral("surfaceDestroyed")
			     : QStringLiteral("surfaceDestroyed   OBS-display");
	return ok != 0;
}

QString obsAndroidDisplayStatus()
{
	const QString desc = callString("describe");
	if (!desc.isEmpty())
		return desc;

	/* describe()  /  APK   0
	 * "English text""surface" */
	return QStringLiteral("describe  attach=%1 created=%2 changed=%3 destroyed=%4")
		.arg(callInt("attachCount"))
		.arg(callInt("createdCount"))
		.arg(callInt("changedCount"))
		.arg(callInt("destroyedCount"));
}

#endif // __ANDROID__
