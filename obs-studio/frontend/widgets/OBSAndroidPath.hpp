// 3-4plan.md  6  "QDesktopServices::openUrl()"  Android
// 34l / emulator-5554 / 21:21:53Qt
// content://com.obsproject.studio.qtprovider/...  ACTION_VIEW
// com.android.packageinstaller/.InstallStart  "English text"
// Android "English text" +
#pragma once

#include <QString>

class QWidget;

// path title path
// 3-3
void obsAndroidShowLocalPath(QWidget *parent, const QString &title, const QString &path);
