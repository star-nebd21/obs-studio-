// 3-5plan.md "OBS" Android
// OBSAndroidDisplay  Surface  obs_display
// Qt  Streaming/Recording  Java  Service
#pragma once

#include <QString>

// running=true  state  "streaming"/"recording"/"streaming+recording"
// running=false   true  false  Java
// Java detail  Java describe()  blog
bool obsAndroidKeepAliveSetRunning(bool running, const char *state, QString *detail = nullptr);

// / running / wakelock /
QString obsAndroidKeepAliveStatus();
