/******************************************************************************
    Copyright (C) 2023 by Lain Bailey <lain@obsproject.com>

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 2 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <http://www.gnu.org/licenses/>.
******************************************************************************/

#include "AndroidRuntimeBootstrap.hpp"

#include <QByteArray>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QString>
#include <QStandardPaths>

#include <android/log.h>

#include <fstream>
#include <string>

/*  OBSApp  libobs  blog  Qt
 *  logcat   adb logcat  */
#define PKG_TAG "32-PKG"
#define PKG(...) __android_log_print(ANDROID_LOG_INFO, PKG_TAG, __VA_ARGS__)

using namespace std;

namespace {

/*  files
 *  QStandardPaths   obs_smoke.cpp
 * /data/user/0/org.qtproject.example.obs_shell/files QApplication
 *  OBSApp "QCoreApplication"
 *  Qt Android  /proc/self/cmdline
 * NUL  /data/user/0/<>/files
 *  */
QString privateFilesDir()
{
	const QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
	if (!appData.isEmpty()) {
		PKG("QStandardPaths::AppDataLocation");
		return appData;
	}

	PKG("QStandardPaths::AppDataLocation  QCoreApplication   /proc/self/cmdline");

	ifstream cmdline("/proc/self/cmdline", ios::binary);
	string pkg;
	getline(cmdline, pkg, '\0');
	if (pkg.empty()) {
		PKG("/proc/self/cmdline");
		return QString();
	}
	return QStringLiteral("/data/user/0/%1/files").arg(QString::fromStdString(pkg));
}

/*  resRoot  dstRoot
 *  .effect
 * M1  */
bool extractTree(const QString &resRoot, const QString &dstRoot, int *count)
{
	QDir(dstRoot).removeRecursively();
	if (!QDir().mkpath(dstRoot)) {
		PKG("%s", dstRoot.toUtf8().constData());
		return false;
	}

	int n = 0;
	QDirIterator it(resRoot, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
	while (it.hasNext()) {
		const QString src = it.next();
		const QString dst = dstRoot + src.mid(resRoot.length());
		QDir().mkpath(QFileInfo(dst).absolutePath());
		QFile::remove(dst);
		if (!QFile::copy(src, dst)) {
			PKG("%s -> %s", src.toUtf8().constData(), dst.toUtf8().constData());
			return false;
		}
		++n;
	}
	*count = n;
	return true;
}

void unpack(const char *label, const QString &resRoot, const QString &dstRoot)
{
	int files = 0;
	const bool ok = extractTree(resRoot, dstRoot, &files);
	PKG("%s%s%d  -> %s", label, ok ? "English text" : "English text", files, dstRoot.toUtf8().constData());
}

} // namespace

void PrepareAndroidRuntimePaths()
{
	const QString files = privateFilesDir();
	if (files.isEmpty()) {
		PKG("FAIL OBS_ROOT_PATH");
		return;
	}

	/* libobs/obs-android.c
	 *   $ROOT/share/libobs/                 libobs  .effect / region.ini
	 *   $ROOT/share/obs/obs-studio/         locale / themes / images
	 *   $ROOT/share/obs/obs-plugins/<>/  os-android.cmake
	 *   $ROOT/lib/                           .so */
	const QString root = files + "/obsroot";
	PKG("OBS_ROOT_PATH = %s", root.toUtf8().constData());

	if (!QDir().mkpath(root + "/lib"))
		PKG("FAIL  %s/lib", root.toUtf8().constData());

	unpack("libobs  :/obsdata", QStringLiteral(":/obsdata"), root + "/share/libobs");
	unpack(":/obsfrontenddata", QStringLiteral(":/obsfrontenddata"), root + "/share/obs/obs-studio");
	unpack(":/obsplugindata", QStringLiteral(":/obsplugindata"), root + "/share/obs/obs-plugins");

	setenv("OBS_ROOT_PATH", root.toUtf8().constData(), 1);

	/* "true" */
	struct Probe {
		const char *what;
		const char *rel;
	};
	static const Probe probes[] = {
		{"libobs  effect", "share/libobs/default.effect"},
		{"locale", "share/obs/obs-studio/locale.ini"},
		{"English text", "share/obs/obs-studio/locale/en-US.ini"},
	};
	for (const Probe &p : probes) {
		const QString path = root + '/' + p.rel;
		PKG("%s%s  %s", p.what, path.toUtf8().constData(), QFile::exists(path) ? "English text" : "English text");
	}

	/*  plugins/CMakeLists.txt
	 * obs-module.c  make_data_directory()
	 * <root>/share/obs/obs-plugins/%module%  %module%  data_path
	 * obs_find_module_file()  stat    effect
	 *  */
	QDir plugRoot(root + "/share/obs/obs-plugins");
	for (const QString &mod : plugRoot.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
		const QDir m(plugRoot.filePath(mod));
		const QStringList files = m.entryList(QDir::Files, QDir::Name);
		PKG("%s  %d %s", m.absolutePath().toUtf8().constData(), int(files.size()),
		    files.join(' ').toUtf8().constData());
	}
}
