#include "OBSAndroidPermissions.hpp"

#ifdef __ANDROID__

#include <QJniEnvironment>
#include <QJniObject>

/* P-18-b "English text" ANativeWindow_toSurface libandroid** link **
 * build.ninja  frontend/libobs_*.so  -landroid -lmediandk android-camera
 *  link android  ANativeWindow*  void*
 * minSdk 29  26 */
#include <android/native_window.h>
#include <android/native_window_jni.h>

/* P-17-f <QGuiApplication>  applicationState / applicationStateChanged
 * Qt 6  QCoreApplication  QGuiApplication<QObject>  QObject::connect
 *  connect <atomic>  */
#include <QGuiApplication>
#include <QObject>

#include <atomic>
#include <string.h>

#include <obs.hpp>

/* Java frontend/cmake/android/java/com/obsproject/studio/ObsPermissionHost.java */
static const char kPermissionClass[] = "com/obsproject/studio/ObsPermissionHost";

/* requestPermissions  Activity Context  Activity
 *  Context   ObsForegroundService  Context  */
static QJniObject hostActivity()
{
	return QJniObject::callStaticObjectMethod("org/qtproject/qt/android/QtNative", "activity",
						  "()Landroid/app/Activity;");
}

static QString callDescribe(const QJniObject &ctx)
{
	const QJniObject s = QJniObject::callStaticObjectMethod(kPermissionClass, "describe",
								"(Landroid/content/Context;)Ljava/lang/String;",
								ctx.object<jobject>());
	return s.isValid() ? s.toString() : QStringLiteral("describe  APK");
}

bool obsAndroidPermissionsRequestStartup(QString *detail)
{
	const QJniObject act = hostActivity();
	if (!act.isValid()) {
		const QString line = QStringLiteral("QtNative.activity()");
		if (detail)
			*detail = line;
		blog(LOG_WARNING, "OBSAndroidPermissions[Android]: %s", line.toUtf8().constData());
		return false;
	}

	const jboolean posted = QJniObject::callStaticMethod<jboolean>(kPermissionClass, "requestStartup",
								       "(Landroid/app/Activity;)Z",
								       act.object<jobject>()) != 0;
	/* describe "/"posted  Activity */
	const QString line = QStringLiteral("requestStartup=%1 %2")
				     .arg(posted ? QStringLiteral("true") : QStringLiteral("false"))
				     .arg(callDescribe(act));
	if (detail)
		*detail = line;
	blog(posted ? LOG_INFO : LOG_WARNING, "OBSAndroidPermissions[Android]: %s", line.toUtf8().constData());
	return posted;
}

QString obsAndroidPermissionsStatus()
{
	return callDescribe(hostActivity());
}

/* ---------------- P-17libobs  ObsPermissionHost ---------------- */

/*  .so  libobs JavaVM CAMERA  Java
 * Context Camera2 NDK  checkSelfPermission libobs/obs-android.h
 *
 *
 *  Activity  Context checkSelfPermission  Context  Activity
 *  requestCamera  requestPermissions/runOnUiThread  Activity
 * appContext() Activity Java  ctx/act   false / -1
 *  JNI    const */
static bool cameraHasPermission(void *param)
{
	(void)param;
	const QJniObject act = hostActivity();
	return QJniObject::callStaticMethod<jboolean>(kPermissionClass, "hasCameraPermission",
						      "(Landroid/content/Context;)Z",
						      act.object<jobject>()) != 0;
}

static int cameraRequestPermission(void *param)
{
	(void)param;
	const QJniObject act = hostActivity();
	return (int)QJniObject::callStaticMethod<jint>(kPermissionClass, "requestCamera",
						       "(Landroid/app/Activity;)I",
						       act.object<jobject>());
}

/* ---------------- P-17-f  "English text" ---------------- */

/* Camera2  Activity
 * Java/Qt    C Activity  Android "
 * " ACAMERA_ERROR_CAMERA_IN_USE
 *
 * **** applicationState()**** camera2_video_tick
 *  QGuiApplication::applicationState()Qt 6.9.3android_x86_64/include/QtGui/
 * qguiapplication.h:126 :153 Qt  GUI
 *  UI  applicationStateChanged  */
static std::atomic<bool> g_captureAllowed{true};

static bool cameraCaptureAllowed(void *param)
{
	(void)param;
	return g_captureAllowed.load();
}

/* "English text"= Hidden/SuspendedAndroid  onStop** Inactive**onPause
 *
 * b107 "Active""
 * "**""**
 * 19:38:06  monkey  LAUNCH_SINGLE_TOP  Qt
 * state=4  state=2**** 2 dumpsys  topResumedActivity=QtActivity
 * state=RESUMEDmCurrentFocus  16293  109
 * "English text""English text" g_capture_allowed  true
 *  f  4 allowed
 *
 * MuMu HOME  2  0
 * "CAMERA_IN_USE"//
 *    2  4 11 ms
 *
 *  */
static bool stateAllowsCapture(Qt::ApplicationState state)
{
	return (state == Qt::ApplicationActive || state == Qt::ApplicationInactive);
}

static void onAndroidApplicationChanged(Qt::ApplicationState state)
{
	const bool allowed = stateAllowsCapture(state);
	const bool was = g_captureAllowed.exchange(allowed);
	blog(LOG_INFO, "OBSAndroidPermissions[Android]:  state=%dQt6 qnamespace.h:271-276"
		       "0=Suspended 1=Hidden 2=Inactive 4=Active %d%d%s",
	     (int) state, (int) was, (int) allowed, was == allowed ? "English text" : "");
}

static const struct obs_android_camera_host kCameraHost = {
	nullptr,
	cameraHasPermission,
	cameraRequestPermission,
	/*  struct  capture_allowed
	 *  NULL obs_android_camera_capture_allowed()  NULL  fail-open
	 *  true "English text"
	 *  */
	cameraCaptureAllowed,
};

void obsAndroidPermissionsRegisterCameraBus()
{
	/* "English text" bool
	 *  connect ****   senderApp
	 *  context  */
	static bool s_bus_registered = false;
	if (s_bus_registered)
		return;
	s_bus_registered = true;

	/* "English text"OBSBasic
	 *  Active  b107  Active
	 * "=0" activate  139 ms 19:36:34.352
	 * .492  .525  state=4  Inactive
	 *  */
	g_captureAllowed.store(stateAllowsCapture(QGuiApplication::applicationState()));
	/*  b107
	 *   Qt 6  connect() QObject
	 *       QObject::connect dialogs/OBSAbout.cpp:71
	 *   "context" TU  DEFINES
	 *     QT_ENABLE_STRICT_MODE_UP_TO=0xFF0000（build-fe-x86_64-plugins/build.ninja），
	 *      strict mode  6.7.0  QT_NO_CONTEXTLESS_CONNECT
	 *     QtCore/qtconfigmacros.h:211-215 qobject.h:275-283  #ifndef
	 *       "no matching function for call to 'connect'"  context
	 * context  qGuiApp App
	 *  bool "English text" frontend/OBSApp.cpp:1681-1682
	 *  qGuiApp  qAppqApp QtCore/QtGui/QtWidgets
	 * qGuiApp  qguiapplication.h:34  QGuiApplication* */
	QObject::connect(qGuiApp, &QGuiApplication::applicationStateChanged, qGuiApp,
			 &onAndroidApplicationChanged);

	obs_android_set_camera_host(&kCameraHost);
	blog(LOG_INFO, "OBSAndroidPermissions[Android]: =%d",
	     (int) g_captureAllowed.load());
}

/* ---------------- P-18-alibobs  ObsProjectionHost ---------------- */

/* Java frontend/cmake/android/java/com/obsproject/studio/ObsProjectionHost.java
 * MediaProjection
 * onActivityResult ObsPermissionHost "English text" */
static const char kProjectionClass[] = "com/obsproject/studio/ObsProjectionHost";

/*  Context  Activity Activity  startActivityContext
 *  requestPermissions Activity  jobject
 * Java  ctx   -1
 *
 * `javap -s`  Qt6Android.jar  org.qtproject.qt.android.QtNative
 *   `activity()` ()Landroid/app/Activity;  `getContext()`
 * ()Landroid/content/Context;** application()**
 *  NoSuchMethodError  jobject    request_consent  -1
 * "English text"
 * JNI  hostActivity()  activity()  P-17
 *  */
static QJniObject hostContext()
{
	return QJniObject::callStaticObjectMethod("org/qtproject/qt/android/QtNative", "getContext",
						  "()Landroid/content/Context;");
}

/* Java ///native
 *    Java  logcat  */
static QString screenDescribe()
{
	const QJniObject s = QJniObject::callStaticObjectMethod(kProjectionClass, "describe",
								 "()Ljava/lang/String;");
	return s.isValid() ? s.toString() : QStringLiteral("describe  APK");
}

static bool screenHasConsent(void *param)
{
	(void)param;
	return QJniObject::callStaticMethod<jboolean>(kProjectionClass, "hasProjection", "()Z") != 0;
}

static int screenRequestConsent(void *param)
{
	(void)param;
	const QJniObject ctx = hostContext();
	return (int)QJniObject::callStaticMethod<jint>(kProjectionClass, "requestConsent",
						       "(Landroid/content/Context;)I",
						       ctx.object<jobject>());
}

/* ---------------- P-18-b ---------------- */

/*  Java  Display.getMode()  native  uint32_t
 *  QScreenQScreen **** wm density  240
 *  dpr=1.5  1067x667 VirtualDisplay 1280x720
 *    Java
 * hostContext()  false request_consent
 *
 * d /
 * captureWidth/Height/Dpi  */
static bool screenDisplaySize(void *param, uint32_t *width, uint32_t *height, uint32_t *dpi)
{
	(void)param;
	const QJniObject ctx = hostContext();
	if (!ctx.isValid()) {
		blog(LOG_WARNING, "OBSAndroidPermissions[Android]:  QtNative.getContext()");
		return false;
	}

	const QJniObject arr = QJniObject::callStaticObjectMethod(kProjectionClass, "captureSize",
							   "(Landroid/content/Context;)[I", ctx.object<jobject>());
	if (!arr.isValid()) {
		blog(LOG_WARNING, "OBSAndroidPermissions[Android]: captureSize Java =%s",
		     screenDescribe().toUtf8().constData());
		return false;
	}

	QJniEnvironment env;
	const jintArray ja = arr.object<jintArray>();
	const jsize n = env->GetArrayLength(ja);
	jint *els = (n >= 4) ? (jint *)env->GetIntArrayElements(ja, nullptr) : nullptr;
	if (!els) {
		blog(LOG_WARNING, "OBSAndroidPermissions[Android]: =%dJava =%s", (int)n,
		     screenDescribe().toUtf8().constData());
		return false;
	}
	const jint w = els[0];
	const jint h = els[1];
	const jint d = els[2];
	env->ReleaseIntArrayElements(ja, els, JNI_ABORT); // ，JNI_ABORT =

	if (w <= 0 || h <= 0) {
		blog(LOG_WARNING, "OBSAndroidPermissions[Android]:  %dx%dJava =%s", (int)w, (int)h,
		     screenDescribe().toUtf8().constData());
		return false;
	}

	*width = (uint32_t)w;
	*height = (uint32_t)h;
	if (dpi)
		*dpi = (d > 0) ? (uint32_t)d : 0;
	return true;
}

static bool screenStartDisplay(void *param, void *native_window)
{
	(void)param;
	if (!native_window) {
		blog(LOG_WARNING, "OBSAndroidPermissions[Android]: native");
		return false;
	}
	const QJniObject ctx = hostContext();
	if (!ctx.isValid()) {
		blog(LOG_WARNING, "OBSAndroidPermissions[Android]:  QtNative.getContext()");
		return false;
	}

	/* QJniEnvironment  Qt 6.9 **** object() JNIEnv
	 * jniEnv()  operator->qjnienvironment.h:17-25 QtAndroidExtras
	 *  `QJniEnvironment<>`  `.object()`  "API"
	 *  29  */
	QJniEnvironment env;
	ANativeWindow *window = static_cast<ANativeWindow *>(native_window);
	jobject surface = ANativeWindow_toSurface(env.jniEnv(), window);
	if (!surface) {
		blog(LOG_WARNING, "OBSAndroidPermissions[Android]: ANativeWindow_toSurface =%p",
		     native_window);
		return false;
	}

	/* **** display_sizeAImageReader  display_size
	 *
	 *  */
	const jint w = ANativeWindow_getWidth(window);
	const jint h = ANativeWindow_getHeight(window);
	uint32_t dw = 0, dh = 0, ddpi = 0;
	const jint dpi = screenDisplaySize(nullptr, &dw, &dh, &ddpi) ? (jint)ddpi : 0;

	const jboolean ok = QJniObject::callStaticMethod<jboolean>(
		kProjectionClass, "startCapture", "(Landroid/content/Context;Landroid/view/Surface;III)Z",
		ctx.object<jobject>(), surface, w, h, dpi);

	/* NDK "Surface  ANativeWindow"** jobject
	 * local  global** native_window_jni.h:47-56
	 *  global  local  ART  abort activate
	 *    GetObjectRefType 1=local 2=global
	 * 3=weak global */
	const jint ref_type = env->GetObjectRefType(surface);
	blog(LOG_INFO, "OBSAndroidPermissions[Android]:  %dx%d@%ddpi =%d Surface =%d Java =%s",
	     (int)w, (int)h, (int)dpi, (int)ok, (int)ref_type, screenDescribe().toUtf8().constData());

	if (ref_type == JNILocalRefType)
		env->DeleteLocalRef(surface);
	return ok != 0;
}

static void screenStopDisplay(void *param)
{
	(void)param;
	const QJniObject why = QJniObject::fromString(QStringLiteral("native  deactivate"));
	QJniObject::callStaticMethod<void>(kProjectionClass, "stopCapture", "(Ljava/lang/String;)V",
					   why.object<jstring>());
}

/* ---------------- P-18-d ---------------- */

/*  obs-android.h Java  stopProjection
 * "stop"
 *  stop_display   false "English text"
 *  blog  */
static void screenReleaseConsent(void *param)
{
	(void)param;
	const QJniObject why = QJniObject::fromString(QStringLiteral("native"));
	const jboolean did = QJniObject::callStaticMethod<jboolean>(kProjectionClass, "stopProjection",
							    "(Ljava/lang/String;)Z", why.object<jstring>());
	if (did)
		blog(LOG_INFO, "OBSAndroidPermissions[Android]: Java =%s",
		     screenDescribe().toUtf8().constData());
}

/* ---------------- P-18-e ---------------- */

/* drainAudio(short[] out, int maxFrames)  10 ms  short[]
 * Java
 *  **global ref**  local ref  JNI
 * global ref  start/stop
 *
 * read start/stop
 * "join  stop_audio" screen-capture.c
 *  */
static jshortArray g_audioScratch = nullptr;
static jsize g_audioScratchShorts = 0;
static uint32_t g_audioScratchChannels = 0;

static void audioReleaseScratch()
{
	if (!g_audioScratch)
		return;
	QJniEnvironment env;
	env->DeleteGlobalRef(g_audioScratch);
	g_audioScratch = nullptr;
	g_audioScratchShorts = 0;
	g_audioScratchChannels = 0;
}

/* Java  startAudio()  `{, }`
 * captureSize ** JNI **
 *  Java AudioRecord  */
static bool screenStartAudio(void *param, uint32_t *sample_rate, uint32_t *channels)
{
	(void)param;
	const QJniObject arr = QJniObject::callStaticObjectMethod(kProjectionClass, "startAudio", "()[I");
	if (!arr.isValid()) {
		blog(LOG_WARNING, "OBSAndroidPermissions[Android]: startAudio  nullJava =%s",
		     screenDescribe().toUtf8().constData());
		return false;
	}

	QJniEnvironment env;
	const jintArray ja = arr.object<jintArray>();
	const jsize n = env->GetArrayLength(ja);
	jint *els = (n >= 2) ? env->GetIntArrayElements(ja, nullptr) : nullptr;
	if (!els) {
		blog(LOG_WARNING, "OBSAndroidPermissions[Android]: =%dJava =%s", (int)n,
		     screenDescribe().toUtf8().constData());
		return false;
	}
	const jint rate = els[0];
	const jint ch = els[1];
	env->ReleaseIntArrayElements(ja, els, JNI_ABORT); // ，

	if (rate <= 0 || ch <= 0) {
		blog(LOG_WARNING, "OBSAndroidPermissions[Android]:  %dHz%dJava =%s", (int)rate,
		     (int)ch, screenDescribe().toUtf8().constData());
		return false;
	}

	/* "English text"48k  = 96000  short = 192 KB
	 *  Java
	 *  global ref */
	const jsize need = (jsize)(rate * ch);
	if (g_audioScratch && (g_audioScratchChannels != (uint32_t)ch || g_audioScratchShorts < need))
		audioReleaseScratch();
	if (!g_audioScratch) {
		jshortArray fresh = env->NewShortArray(need);
		if (!fresh) {
			/*  AudioRecord
			 *  */
			QJniObject::callStaticMethod<void>(kProjectionClass, "stopAudio", "()V");
			blog(LOG_WARNING, "OBSAndroidPermissions[Android]: %d  short", (int)need);
			return false;
		}
		g_audioScratch = (jshortArray)env->NewGlobalRef(fresh);
		env->DeleteLocalRef(fresh);
		g_audioScratchShorts = need;
		g_audioScratchChannels = (uint32_t)ch;
	}

	if (sample_rate)
		*sample_rate = (uint32_t)rate;
	if (channels)
		*channels = (uint32_t)ch;
	blog(LOG_INFO, "OBSAndroidPermissions[Android]:  %dHz%d %d  short  1",
	     (int)rate, (int)ch, (int)g_audioScratchShorts);
	return true;
}

/*  release_consent "+"Java  stopAudio
 *  */
static void screenStopAudio(void *param)
{
	(void)param;
	const bool had = (g_audioScratch != nullptr);
	QJniObject::callStaticMethod<void>(kProjectionClass, "stopAudio", "()V");
	audioReleaseScratch();
	if (had)
		blog(LOG_INFO, "OBSAndroidPermissions[Android]: Java =%s",
		     screenDescribe().toUtf8().constData());
}

/*  PCM0  =  10 ms
 *
 * **** drain  GetShortArrayElements****ART
 * "English text"
 *  Release(JNI_ABORT) */
static uint32_t screenReadAudio(void *param, int16_t *out, uint32_t max_frames)
{
	(void)param;
	if (!out || max_frames == 0 || !g_audioScratch || g_audioScratchChannels == 0)
		return 0;

	/* max_frames ******short**Java  drainAudio
	 * out.length/ jint "English text" */
	const uint32_t cap_frames = (uint32_t)(g_audioScratchShorts / (jsize)g_audioScratchChannels);
	const jint want = (jint)((max_frames < cap_frames) ? max_frames : cap_frames);
	const jint got = QJniObject::callStaticMethod<jint>(kProjectionClass, "drainAudio", "([SI)I",
							    (jobject)g_audioScratch, want);
	if (got <= 0)
		return 0;

	/*  pthread_create  JVM
	 *  env QJniEnvironment  JNIEnv  jniEnv()
	 *  operator->   "English text"
	 * "Qt  attach" libobs
	 * P-18-b/d  */
	QJniEnvironment env;
	if (!env.isValid()) {
		static bool warned = false;
		if (!warned) {
			warned = true;
			blog(LOG_WARNING, "OBSAndroidPermissions[Android]:  JNIEnv");
		}
		return 0;
	}

	const jsize shorts = (jsize)got * (jsize)g_audioScratchChannels;
	jshort *els = env->GetShortArrayElements(g_audioScratch, nullptr); //  const：Release  jshort*
	if (!els) {
		blog(LOG_WARNING, "OBSAndroidPermissions[Android]:  short %d", (int)got);
		return 0;
	}
	memcpy(out, els, (size_t)shorts * sizeof(int16_t));
	env->ReleaseShortArrayElements(g_audioScratch, els, JNI_ABORT);
	return (uint32_t)got;
}

static const struct obs_android_screen_host kScreenHost = {
	nullptr,
	screenHasConsent,
	screenRequestConsent,
	screenReleaseConsent,
	screenDisplaySize,
	screenStartDisplay,
	screenStopDisplay,
	screenStartAudio,
	screenStopAudio,
	screenReadAudio,
};

void obsAndroidPermissionsRegisterScreenBus()
{
	static bool s_bus_registered = false;
	if (s_bus_registered)
		return;
	s_bus_registered = true;

	obs_android_set_screen_host(&kScreenHost);

	/*  P-18-a/b/d/e ****ready / has_consent / display_size /
	 * start_audio / stop_audio"native  JNI  Java"
	 *  ready=1 JNI  APK
	 * has_consent  =0
	 * true
	 * display_size  Context
	 *  1280x720 dumpsys display  mode
	 * start_audio  has_consent **** false
	 *  Java  lastError "startAudio"  describe
	 * "Java" true
	 *  stop_audio
	 * read_audio  JNI
	 * request_consent start_display
	 * AImageReader release_consent  */
	uint32_t dw = 0, dh = 0, ddpi = 0;
	const bool sized = obs_android_screen_display_size(&dw, &dh, &ddpi);
	uint32_t arate = 0, ach = 0;
	const bool audio_up = obs_android_screen_start_audio(&arate, &ach); //  false（）
	obs_android_screen_stop_audio();                                    // ；
	const QJniObject s = QJniObject::callStaticObjectMethod(kProjectionClass, "describe",
								"()Ljava/lang/String;");
	const QString line = QStringLiteral(
				     "ready=%1 =%2 =%3 %4x%5@%6"
				     "=%7 %8Hz%9Java =%10")
				     .arg(obs_android_screen_ready() ? 1 : 0)
				     .arg(obs_android_screen_has_consent() ? 1 : 0)
				     .arg(sized ? QStringLiteral("English text") : QStringLiteral("English text"))
				     .arg(dw)
				     .arg(dh)
				     .arg(ddpi)
				     .arg(audio_up ? QStringLiteral("English text") : QStringLiteral("English text"))
				     .arg(arate)
				     .arg(ach)
				     .arg(s.isValid() ? s.toString()
						      : QStringLiteral("describe  APK"));
	blog(LOG_INFO, "OBSAndroidPermissions[Android]: %s", line.toUtf8().constData());
}

#endif // __ANDROID__
