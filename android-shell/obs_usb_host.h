#pragma once

#include <QString>

/* Android  root  USB plan.md  2  3  / A3
 *
 * Java  ObsUsbHost  Framework  /  / openDevice /
 *  libobs  obs_android_usb_host  libobs
 * android-capture /  android-usb-audio libobs
 *
 *  JNI C  .so libobs Qt  JavaVM
 *  .so  NEEDED  libc/libdl/libm/liblibobsllvm-readobj
 *  plan.md 8.14"dlsym(RTLD_DEFAULT)  .so" Android
 * libobs
 */

/** / */
struct ObsUsbHostStatus {
	bool javaInstalled = false;
	int devices = 0;
	int connections = 0;
	int hotplugEvents = 0;
	QString lastAction;
	QString lastPermissionResult;
};

/**  Context  Java install()   libobs
 *   false  *detail  USB Host  false */
bool obsUsbHostInstall(QString *detail);

/** obs_shutdown  Java */
void obsUsbHostUninstall();

/**  Java  false = JNI *detail  */
bool obsUsbHostQuery(ObsUsbHostStatus *out, QString *detail);

/**  App  receiver  */
bool obsUsbHostSendTestHotplug(QString *detail);

/** *detail  */
bool obsUsbHostRefresh(QString *detail);
