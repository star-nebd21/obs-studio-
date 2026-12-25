#include "OBSAndroidUsb.hpp"

#ifdef __ANDROID__

#include <obs.h> // obs_android_set_usb_host / struct obs_android_usb_device

#include <QByteArray>
#include <QStringList>
#include <QJniObject>

#include <cstring>

/*  android-shell/obs_usb_host.cpp
 *   * Java  org/qtproject/example/obs_shell/ObsUsbHost  com/obsproject/studio/ObsUsbHost
 *   * /query/refresh/sendTestHotplug
 *     / obsAndroidUsbRegisterBus()
 *
 * Java frontend/cmake/android/java/com/obsproject/studio/ObsUsbHost.java
 *  public static  QJniObject::callStaticObjectMethod / callStaticMethod */
static const char kUsbHostClass[] = "com/obsproject/studio/ObsUsbHost";

static QString jstringToQString(const QJniObject &s)
{
	if (!s.isValid())
		return QString();
	return s.toString();
}

/* A1/A2  Qt 6.9.3 org/qtproject/qt/android/QtNative
 * static Context getContext() / static Activity activity() Kotlin
 *  ContextregisterReceiver/openDevice  Context  */
static QJniObject appContext()
{
	QJniObject ctx;
	const char *const getters[] = {"getContext", "activity"};
	for (const char *g : getters) {
		ctx = QJniObject::callStaticObjectMethod("org/qtproject/qt/android/QtNative", g,
							 "()Landroid/content/Context;");
		if (ctx.isValid())
			break;
	}
	return ctx;
}

static void copyField(char *dst, size_t dstLen, const QString &src)
{
	if (!dst || dstLen == 0)
		return;
	const QByteArray utf8 = src.toUtf8();
	const size_t cap = dstLen - 1;
	const size_t n = (size_t)utf8.size() < cap ? (size_t)utf8.size() : cap;
	memcpy(dst, utf8.constData(), n);
	dst[n] = '\0';
}

/* --- obs_android_usb_host  Java  ---------------- */

static int jbGetDevices(void *param, struct obs_android_usb_device *out, int max)
{
	(void)param;
	const QJniObject snap = QJniObject::callStaticObjectMethod(kUsbHostClass, "snapshot", "()Ljava/lang/String;");
	if (!snap.isValid())
		return -1;

	const QString joined = jstringToQString(snap);
	if (joined.isEmpty())
		return 0; // ，

	const QStringList entries = joined.split(QLatin1Char(';'), Qt::SkipEmptyParts);
	int n = 0;
	for (const QString &e : entries) {
		if (n >= max)
			break;
		const QStringList f = e.split(QLatin1Char('|'));
		if (f.size() < 3)
			continue; //  Java ，
		copyField(out[n].name, sizeof(out[n].name), f.at(0));
		copyField(out[n].label, sizeof(out[n].label), f.at(1));
		out[n].has_permission = f.at(2) == QLatin1String("1");
		n++;
	}
	return n;
}

static int jbRequestPermission(void *param, const char *name)
{
	(void)param;
	return QJniObject::callStaticMethod<jint>(kUsbHostClass, "requestPermission", "(Ljava/lang/String;)I",
						  QJniObject::fromString(QString::fromUtf8(name)).object<jstring>());
}

static int jbOpenFd(void *param, const char *name)
{
	(void)param;
	return QJniObject::callStaticMethod<jint>(kUsbHostClass, "openFd", "(Ljava/lang/String;)I",
						  QJniObject::fromString(QString::fromUtf8(name)).object<jstring>());
}

static void jbCloseFd(void *param, int fd)
{
	(void)param;
	QJniObject::callStaticMethod<void>(kUsbHostClass, "closeFd", "(I)V", fd);
}

/* kCameraHost const
 * Java /-1 /  JNI
 *  */
static const struct obs_android_usb_host kUsbHost = {
	nullptr,
	jbGetDevices,
	jbRequestPermission,
	jbOpenFd,
	jbCloseFd,
};

bool obsAndroidUsbRegisterBus(QString *detail)
{
	/* /"English text"
	 *  bool  */
	static bool s_bus_registered = false;
	if (s_bus_registered) {
		if (detail)
			*detail = QStringLiteral("USB");
		return true;
	}
	s_bus_registered = true;

	const QJniObject ctx = appContext();
	if (!ctx.isValid()) {
		const QString line = QStringLiteral("USB QtNative.getContext()/activity()  Context");
		if (detail)
			*detail = line;
		blog(LOG_WARNING, "OBSAndroidUsb[Android]: %s", line.toUtf8().constData());
		return false;
	}

	const jboolean ok = QJniObject::callStaticMethod<jboolean>(kUsbHostClass, "install",
								   "(Landroid/content/Context;)Z", ctx.object<jobject>());
	if (!ok) {
		const QString line = QStringLiteral("ObsUsbHost.install()  false   USB Host");
		if (detail)
			*detail = line;
		blog(LOG_WARNING, "OBSAndroidUsb[Android]: %s", line.toUtf8().constData());
		return false;
	}

	obs_android_set_usb_host(&kUsbHost);

	/*
	 * "native  libobs   JNI  Java snapshot"
	 *  ready=1  >=0 JNI  APK  */
	struct obs_android_usb_device devs[8];
	const int n = obs_android_usb_enum_devices(devs, 8);
	QStringList lines;
	for (int i = 0; i < n; i++)
		lines << QStringLiteral("%1(%2 =%3)")
				 .arg(QString::fromUtf8(devs[i].label))
				 .arg(QString::fromUtf8(devs[i].name))
				 .arg(devs[i].has_permission ? QStringLiteral("English text") : QStringLiteral("English text"));
	const QString line = QStringLiteral("USB ready=%1 =%2%3")
				     .arg(obs_android_usb_ready() ? 1 : 0)
				     .arg(n)
				     .arg(lines.isEmpty() ? QStringLiteral("") : QStringLiteral("：") + lines.join(QStringLiteral("，")));
	if (detail)
		*detail = line;
	blog(n < 0 ? LOG_WARNING : LOG_INFO, "OBSAndroidUsb[Android]: %s", line.toUtf8().constData());
	return true;
}

#endif // __ANDROID__
