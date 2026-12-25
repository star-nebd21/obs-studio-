#include "obs_usb_host.h"

#include <obs.h> // obs_android_set_usb_host / struct obs_android_usb_device

#include <QByteArray>
#include <QStringList>
#include <QJniObject>

#include <cstring>

/* Java android-shell/android/java/org/qtproject/example/obs_shell/ObsUsbHost.java
 *  public static  QJniObject::callStaticObjectMethod / callStaticMethod */
static const char kUsbHostClass[] = "org/qtproject/example/obs_shell/ObsUsbHost";

static QString jstringToQString(const QJniObject &s)
{
	if (!s.isValid())
		return QString();
	return s.toString();
}

/* A1/A2  Qt 6.9.3 org/qtproject/qt/android/QtNative
 * static Context getContext() / static Activity activity() Kotlin
 *  Context */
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

/*  libobs    deactivate
 *  close_fd obsUsbHostInstall()obs_startup
 * obs_shutdown main.cpp  */
static struct obs_android_usb_host g_usbHost = {
	nullptr,
	jbGetDevices,
	jbRequestPermission,
	jbOpenFd,
	jbCloseFd,
};

bool obsUsbHostInstall(QString *detail)
{
	const QJniObject ctx = appContext();
	if (!ctx.isValid()) {
		if (detail)
			*detail = QStringLiteral("USB QtNative.getContext()/activity()  Context");
		return false;
	}

	const jboolean ok = QJniObject::callStaticMethod<jboolean>(kUsbHostClass, "install",
							   "(Landroid/content/Context;)Z", ctx.object<jobject>());
	if (!ok) {
		if (detail)
			*detail = QStringLiteral("ObsUsbHost.install()  false   USB Host");
		return false;
	}

	obs_android_set_usb_host(&g_usbHost);
	if (detail)
		*detail = QStringLiteral("USB Java receiver + libobs");
	return true;
}

void obsUsbHostUninstall()
{
	obs_android_set_usb_host(nullptr);
}

bool obsUsbHostQuery(ObsUsbHostStatus *out, QString *detail)
{
	if (!out)
		return false;

	const jboolean inst = QJniObject::callStaticMethod<jboolean>(kUsbHostClass, "isInstalled", "()Z");
	const jint conns = QJniObject::callStaticMethod<jint>(kUsbHostClass, "connectionCount", "()I");
	const jint events = QJniObject::callStaticMethod<jint>(kUsbHostClass, "hotplugEvents", "()I");
	const QJniObject action = QJniObject::callStaticObjectMethod(kUsbHostClass, "lastAction", "()Ljava/lang/String;");
	const QJniObject perm =
		QJniObject::callStaticObjectMethod(kUsbHostClass, "lastPermissionResult", "()Ljava/lang/String;");

	/*  0 "English text""
	 * "/ APK""English text""
	 *  libobs install  */
	if (!inst && !conns && !events && !obs_android_usb_ready()) {
		if (detail)
			*detail = QStringLiteral("Java  libobs   ObsUsbHost");
		return false;
	}

	out->javaInstalled = inst != 0;
	out->connections = (int)conns;
	out->hotplugEvents = (int)events;
	out->lastAction = jstringToQString(action);
	out->lastPermissionResult = jstringToQString(perm);

	struct obs_android_usb_device devs[8];
	const int n = obs_android_usb_enum_devices(devs, 8);
	if (n < 0) {
		if (detail)
			*detail = QStringLiteral("obs_android_usb_enum_devices()  %1 Java snapshot").arg(n);
		return false;
	}
	out->devices = n;
	return true;
}

bool obsUsbHostSendTestHotplug(QString *detail)
{
	const jboolean ok = QJniObject::callStaticMethod<jboolean>(kUsbHostClass, "sendTestHotplug", "()Z");
	if (detail)
		*detail = ok ? QStringLiteral("English text") : QStringLiteral("sendTestHotplug()  false");
	return ok != 0;
}

bool obsUsbHostRefresh(QString *detail)
{
	struct obs_android_usb_device devs[8];
	const int n = obs_android_usb_enum_devices(devs, 8);
	if (n < 0) {
		if (detail)
			*detail = QStringLiteral("%1").arg(n);
		return false;
	}
	if (detail) {
		QStringList lines;
		for (int i = 0; i < n; i++)
			lines << QStringLiteral("[%1] %2 / %3 / =%4")
					 .arg(i)
					 .arg(QString::fromUtf8(devs[i].label))
					 .arg(QString::fromUtf8(devs[i].name))
					 .arg(devs[i].has_permission ? QStringLiteral("English text") : QStringLiteral("English text"));
		*detail = lines.isEmpty() ? QStringLiteral("0  USB")
					  : QStringLiteral("%1 \n%2").arg(n).arg(lines.join(QLatin1Char('\n')));
	}
	return true;
}
