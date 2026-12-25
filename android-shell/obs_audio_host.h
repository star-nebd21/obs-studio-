#pragma once

#include <QString>
#include <QStringList>

/* A4Android plan.md  2  A4
 *
 * Java  ObsAudioHost  Framework AudioManager.getDevices(GET_DEVICES_INPUTS)
 * + AudioDeviceCallback + / libobs
 * obs_android_audio_host  libobsandroid-audio  libobs
 *
 *  obs_usb_host.h  fdAAudio  open
 * RECORD_AUDIO "+"
 */

/** / */
struct ObsAudioHostStatus {
	bool javaInstalled = false;
	bool hasPermission = false;
	/** Java  */
	int devices = 0;
	/**  libobs    */
	int busDevices = 0;
	/** AudioDeviceCallback  Framework  0 */
	int deviceCallbacks = 0;
	/**  +  */
	int hotplugEvents = 0;
	/** -1  / 0  / 1  */
	int lastCallbackOnMain = -1;
	QString lastAction;
};

/**  Context  Java install()   libobs */
bool obsAudioHostInstall(QString *detail);

/** obs_shutdown  Java */
void obsAudioHostUninstall();

/**  Java  +  false = JNI *detail  */
bool obsAudioHostQuery(ObsAudioHostStatus *out, QString *detail);

/**  App  receiver  */
bool obsAudioHostSendTestUpdate(QString *detail);

/**  */
bool obsAudioHostList(QStringList *lines, int *count, QString *detail);
