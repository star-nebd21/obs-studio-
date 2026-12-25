// 3-5plan.md Java  = ObsPermissionHost.java
// "+" onRequestPermissionsResult Qt
// QtActivityDelegate
#pragma once

#include <QString>

// detail  Java describe()  blog/
// false "Activity"
bool obsAndroidPermissionsRequestStartup(QString *detail = nullptr);

// +  + /
QString obsAndroidPermissionsStatus();

// P-17 libobs  obs_android_*   /  / "English text"
// Qt  applicationStateChanged  .cpp  kCameraHost
// obs_android_camera_ready()  false
// "English text""English text"App
void obsAndroidPermissionsRegisterCameraBus();

// P-18-a libobs  obs_android_screen_*   /
// Java  ObsProjectionHost onActivityResult  Activity
// ObsPermissionHostMediaProjection  token
// obs_android_screen_ready()  false  "English text"
// "English text""English text"App
void obsAndroidPermissionsRegisterScreenBus();
