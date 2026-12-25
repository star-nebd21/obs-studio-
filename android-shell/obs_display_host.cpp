#include "obs_display_host.h"

#include <QJniEnvironment>
#include <QJniObject>

#include <android/native_window.h>
#include <android/native_window_jni.h>

/* Java android-shell/android/java/.../ObsDisplayHost.java public static
 *  QJniObject::callStaticObjectMethod / callStaticMethod */
static const char kDisplayHostClass[] = "org/qtproject/example/obs_shell/ObsDisplayHost";

/*  Activity ContextaddContentView/findViewById  Activity
 * application Context .qoder/s1-display-api.log  1  USB/
 *  Context getter  */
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

bool obsDisplayHostAttach(int widthDp, int heightDp, QString *detail)
{
	const QJniObject act = hostActivity();
	if (!act.isValid()) {
		if (detail)
			*detail = QStringLiteral("QtNative.activity()");
		return false;
	}

	const jboolean ok = QJniObject::callStaticMethod<jboolean>(kDisplayHostClass, "attach",
								   "(Landroid/app/Activity;II)Z",
								   act.object<jobject>(), widthDp, heightDp);
	if (detail) {
		const QString status = obsDisplayHostStatus();
		*detail = ok ? QStringLiteral("attach(%1x%2dp) %3").arg(widthDp).arg(heightDp).arg(status)
			     : QStringLiteral("attach(%1x%2dp) %3").arg(widthDp).arg(heightDp).arg(status);
	}
	return ok != 0;
}

bool obsDisplayHostAcquire(ObsDisplaySurface *out, QString *detail)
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
	 *  obsDisplayHostRelease  */
	QJniEnvironment env;
	if (!env.isValid()) {
		if (detail)
			*detail = QStringLiteral("JNIEnvQJniEnvironment::isValid=false  AttachCurrentThread");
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

void obsDisplayHostRelease(void *window)
{
	if (window)
		ANativeWindow_release((ANativeWindow *)window);
}

bool obsDisplayHostDetach(QString *detail)
{
	const jboolean ok = QJniObject::callStaticMethod<jboolean>(kDisplayHostClass, "detach", "()Z");
	if (detail)
		*detail = ok ? QStringLiteral("surfaceDestroyed")
			     : QStringLiteral("surfaceDestroyed   OBS-display");
	return ok != 0;
}

QString obsDisplayHostStatus()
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
