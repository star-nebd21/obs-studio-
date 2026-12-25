#include "OBSAndroidKeepAlive.hpp"

#ifdef __ANDROID__

#include <QJniEnvironment>
#include <QJniObject>

#include <mutex>

#include <obs.hpp>

/* Java frontend/cmake/android/java/com/obsproject/studio/ObsForegroundService.java
 *  public static ObsDisplayHost  callStaticMethod */
static const char kServiceClass[] = "com/obsproject/studio/ObsForegroundService";

/*  ActivityQtNative.activity()  Context  OBSAndroidDisplay.cpp
 * Java  getApplicationContext() Activity  */
static QJniObject hostActivity()
{
	return QJniObject::callStaticObjectMethod("org/qtproject/qt/android/QtNative", "activity",
						  "()Landroid/app/Activity;");
}

static QString callDescribe()
{
	const QJniObject s = QJniObject::callStaticObjectMethod(kServiceClass, "describe", "()Ljava/lang/String;");
	return s.isValid() ? s.toString() : QString();
}

/*  Java "English text"
 *  Java  instance/describe  */
static std::mutex g_keepAliveMutex;
static bool g_running = false;
static QString g_state;

bool obsAndroidKeepAliveSetRunning(bool running, const char *state, QString *detail)
{
	const QString what = state ? QString::fromUtf8(state) : QStringLiteral("running");
	QString jstatus;
	bool repeat = false;

	{
		std::lock_guard<std::mutex> lk(g_keepAliveMutex);
		if (!running && !g_running) {
			if (detail)
				*detail = QStringLiteral("stop");
			return true;
		}
		/* 3-5  Java startForeground  */
		repeat = running && g_running && g_state == what;
		g_running = running;
		if (!repeat)
			g_state = what;
	}

	if (repeat) {
		if (detail)
			*detail = QStringLiteral("(%1)").arg(what);
		return true;
	}

	const QJniObject act = hostActivity();
	if (!act.isValid()) {
		if (detail)
			*detail = QStringLiteral("QtNative.activity()");
		jstatus = obsAndroidKeepAliveStatus();
		blog(LOG_WARNING, "OBSAndroidKeepAlive[Android]: %s", jstatus.toUtf8().constData());
		return false;
	}

	bool ok;
	if (running) {
		const QJniObject jwhat = QJniObject::fromString(what);
		ok = QJniObject::callStaticMethod<jboolean>(kServiceClass, "start",
							   "(Landroid/content/Context;Ljava/lang/String;)Z",
							   act.object<jobject>(), jwhat.object<jstring>()) != 0;
	} else {
		ok = QJniObject::callStaticMethod<jboolean>(kServiceClass, "stop", "(Landroid/content/Context;)Z",
							    act.object<jobject>()) != 0;
	}

	jstatus = obsAndroidKeepAliveStatus();
	const QString verb = running ? QStringLiteral("(%1)").arg(what) : QStringLiteral("English text");
	const QString line = QStringLiteral("%1 %2：%3")
				     .arg(verb)
				     .arg(ok ? QStringLiteral("English text") : QStringLiteral("English text"))
				     .arg(jstatus);
	if (detail)
		*detail = line;
	blog(ok ? LOG_INFO : LOG_WARNING, "OBSAndroidKeepAlive[Android]: %s", line.toUtf8().constData());
	return ok;
}

QString obsAndroidKeepAliveStatus()
{
	const QString desc = callDescribe();
	if (!desc.isEmpty())
		return desc;
	/* describe()  APK /  native
	 * "describe" */
	return QStringLiteral("describe native  running=%1").arg(g_running);
}

#endif // __ANDROID__
