#include "obs_audio_host.h"

#include <obs.h> // obs_android_set_audio_host / struct obs_android_audio_device

#include <QByteArray>
#include <QStringList>
#include <QJniObject>

#include <cstring>

/* Java android-shell/android/java/org/qtproject/example/obs_shell/ObsAudioHost.java
 *  public static  callStaticObjectMethod / callStaticMethod */
static const char kAudioHostClass[] = "org/qtproject/example/obs_shell/ObsAudioHost";

/*  obs_usb_host.cpp
 *  Qt  Context  */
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
	const size_t n = (size_t) utf8.size() < cap ? (size_t) utf8.size() : cap;
	memcpy(dst, utf8.constData(), n);
	dst[n] = '\0';
}

/* --- obs_android_audio_host  Java  ---------------- */

/* id|type|isSource|product|label ';'
 *    id  */
static int jbGetAudioDevices(void *param, struct obs_android_audio_device *out, int max)
{
	(void) param;
	const QJniObject snap =
		QJniObject::callStaticObjectMethod(kAudioHostClass, "snapshot", "()Ljava/lang/String;");
	if (!snap.isValid())
		return -1; // Java ，"English text"

	const QString joined = snap.toString();
	if (joined.isEmpty())
		return 0; //

	const QStringList entries = joined.split(QLatin1Char(';'), Qt::SkipEmptyParts);
	int n = 0;
	int dropped = 0;
	for (const QString &e : entries) {
		if (n >= max)
			break;
		const QStringList f = e.split(QLatin1Char('|'));
		if (f.size() < 5) {
			dropped++;
			continue; // ：
		}
		bool okId = false, okType = false;
		const int id = f.at(0).toInt(&okId);
		const int type = f.at(1).toInt(&okType);
		if (!okId || !okType) {
			dropped++;
			continue;
		}
		out[n].id = id;
		out[n].type = type;
		out[n].is_source = (f.at(2) == QLatin1String("1"));
		copyField(out[n].product, sizeof(out[n].product), f.at(3));
		copyField(out[n].label, sizeof(out[n].label), f.at(4));
		n++;
	}

	/* "English text" -1
	 * "English text""English text" */
	if (n == 0 && dropped > 0)
		return -1;
	return n;
}

static bool jbHasCapturePermission(void *param)
{
	(void) param;
	return QJniObject::callStaticMethod<jboolean>(kAudioHostClass, "hasRecordPermission", "()Z") != 0;
}

/*  USB  obs_startup
 *  obs_shutdown  main.cpp  */
static struct obs_android_audio_host g_audioHost = {
	nullptr,
	jbGetAudioDevices,
	jbHasCapturePermission,
};

bool obsAudioHostInstall(QString *detail)
{
	const QJniObject ctx = appContext();
	if (!ctx.isValid()) {
		if (detail)
			*detail = QStringLiteral("QtNative.getContext()/activity()  Context");
		return false;
	}

	const jboolean ok = QJniObject::callStaticMethod<jboolean>(kAudioHostClass, "install",
							   "(Landroid/content/Context;)Z", ctx.object<jobject>());
	if (!ok) {
		if (detail)
			*detail = QStringLiteral("ObsAudioHost.install()  false   AudioManager");
		return false;
	}

	obs_android_set_audio_host(&g_audioHost);
	if (detail)
		*detail = QStringLiteral("Java callback + receiver + libobs");
	return true;
}

void obsAudioHostUninstall()
{
	obs_android_set_audio_host(nullptr);
}

bool obsAudioHostQuery(ObsAudioHostStatus *out, QString *detail)
{
	if (!out)
		return false;

	out->javaInstalled = QJniObject::callStaticMethod<jboolean>(kAudioHostClass, "isInstalled", "()Z") != 0;
	out->hasPermission = QJniObject::callStaticMethod<jboolean>(kAudioHostClass, "hasRecordPermission", "()Z") != 0;
	out->deviceCallbacks = (int) QJniObject::callStaticMethod<jint>(kAudioHostClass, "deviceCallbacks", "()I");
	out->hotplugEvents = (int) QJniObject::callStaticMethod<jint>(kAudioHostClass, "hotplugEvents", "()I");
	out->lastCallbackOnMain = (int) QJniObject::callStaticMethod<jint>(kAudioHostClass, "lastCallbackOnMain", "()I");
	out->devices = (int) QJniObject::callStaticMethod<jint>(kAudioHostClass, "deviceCount", "()I");
	out->lastAction = QJniObject::callStaticObjectMethod(kAudioHostClass, "lastAction", "()Ljava/lang/String;")
				 .toString();

	struct obs_android_audio_device devs[16];
	const int n = obs_android_audio_enum_devices(devs, 16);
	if (n < 0) {
		if (detail)
			*detail = QStringLiteral("%1 Java snapshot").arg(n);
		return false;
	}
	out->busDevices = n;

	/*  0  /
	 * APK libobs   install  */
	if (!out->javaInstalled && !obs_android_audio_ready()) {
		if (detail)
			*detail = QStringLiteral("Java  libobs   ObsAudioHost");
		return false;
	}

	if (detail)
		*detail = QStringLiteral("Java =%1=%2").arg(out->devices).arg(n);
	return true;
}

bool obsAudioHostSendTestUpdate(QString *detail)
{
	const jboolean ok = QJniObject::callStaticMethod<jboolean>(kAudioHostClass, "sendTestUpdate", "()Z");
	if (detail)
		*detail = ok ? QStringLiteral("English text") : QStringLiteral("sendTestUpdate()  false install?");
	return ok != 0;
}

bool obsAudioHostList(QStringList *lines, int *count, QString *detail)
{
	if (!lines || !count)
		return false;

	struct obs_android_audio_device devs[16];
	const int n = obs_android_audio_enum_devices(devs, 16);
	if (n < 0) {
		if (detail)
			*detail = QStringLiteral("%1").arg(n);
		return false;
	}

	*count = n;
	for (int i = 0; i < n; i++) {
		*lines << QStringLiteral("  [%1] id=%2 type=%3 =%4 / '%5' / '%6'")
                              .arg(i)
                              .arg(devs[i].id)
                              .arg(devs[i].type)
                              .arg(devs[i].is_source ? QStringLiteral("English text") : QStringLiteral("English text"))
                              .arg(QString::fromUtf8(devs[i].label))
                              .arg(QString::fromUtf8(devs[i].product));
	}
	if (detail)
		*detail = n ? QStringLiteral("%1").arg(n) : QStringLiteral("0");
	return true;
}
