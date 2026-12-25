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

#include "platform.hpp"

#include <OBSApp.hpp>

#include <obs-config.h>

#include <util/base.h>
#include <util/platform.h>

#include <QFileInfo>
#include <QLocale>
#include <QWidget>
#include <QStandardPaths>

#include <algorithm>
#include <cstdlib>
#include <sstream>
#include <vector>

using namespace std;

/*  libobs  libobs/obs-android.c
 * Java  APK  OBS_ROOT_PATH
 *  frontend  $OBS_ROOT_PATH/share/obs/obs-studio/
 *  Linux  <prefix>/share/obs/obs-studio/  */
#define ROOT_PATH_ENV "OBS_ROOT_PATH"
#define INSTALL_DATA_PATH OBS_INSTALL_DATA_PATH "/obs-studio/"

static inline bool check_path(const char *data, const char *path, string &output)
{
	ostringstream str;
	str << path << data;
	output = str.str();

	blog(LOG_DEBUG, "Attempted path: %s", output.c_str());

	return os_file_exists(output.c_str());
}

bool GetDataFilePath(const char *data, string &output)
{
	const char *root = getenv(ROOT_PATH_ENV);
	if (root && root[0]) {
		const string root_data = string(root) + "/" + OBS_DATA_PATH + "/obs-studio/";
		if (check_path(data, root_data.c_str(), output)) {
			return true;
		}
	}

	if (const char *env = getenv("OBS_DATA_PATH")) {
		if (env[0] && check_path(data, (string(env) + "/obs-studio/").c_str(), output)) {
			return true;
		}
	}

	if (check_path(data, OBS_DATA_PATH "/obs-studio/", output)) {
		return true;
	}

	if (check_path(data, INSTALL_DATA_PATH, output)) {
		return true;
	}

	return false;
}

string GetDefaultVideoSavePath()
{
	/*  SimpleOutput/FilePath OBSBasic.cpp:750
	 * "English text" */
	QString path = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
	if (!QFileInfo(path).isDir()) {
		path = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
	}

	blog(LOG_INFO, "Default video save path: %s", path.toStdString().c_str());

	return path.toStdString();
}

vector<string> GetPreferredLocales()
{
	const QStringList ui_languages = QLocale::system().uiLanguages();
	const auto obs_locales = GetLocaleNames();

	auto ui_to_obs = [&obs_locales](const QString &ui) {
		const string language = ui.toStdString();
		string lang_match;

		for (const auto &locale_pair : obs_locales) {
			const string &locale = locale_pair.first;

			if (locale == language.substr(0, locale.size())) {
				return locale;
			}

			if (lang_match.size()) {
				continue;
			}

			if (locale.substr(0, 2) == language.substr(0, 2)) {
				lang_match = locale;
			}
		}

		return lang_match;
	};

	vector<string> result;
	result.reserve(ui_languages.size());

	for (const QString &ui_language : ui_languages) {
		string match = ui_to_obs(ui_language);
		if (!match.size()) {
			continue;
		}

		if (find(begin(result), end(result), match) != end(result)) {
			continue;
		}

		result.emplace_back(match);
	}

	return result;
}

/* Android "English text"
 * TYPE_APPLICATION_OVERLAY  + SYSTEM_ALERT_WINDOW Qt
 * "English text"
 *
 *  platform-x11.cpp  setWindowFlags() + show()
 * Qt ANativeWindow  gs_swapchain S1
 * surfaceDestroyed  */
static const char kAlwaysOnTopKey[] = "_obsAndroidAlwaysOnTop";

bool IsAlwaysOnTop(QWidget *window)
{
	return window->property(kAlwaysOnTopKey).toBool();
}

void SetAlwaysOnTop(QWidget *window, bool enable)
{
	window->setProperty(kAlwaysOnTopKey, enable);
}

bool SetDisplayAffinitySupported(void)
{
	return false;
}

/* Qt 6.9.3  QStyleHints  colorScheme()
 *  x11  XDG portalAndroid  Settings.Secure
 *  Java  3-5 false
 * com.obsproject.System  */
bool HighContrastEnabled()
{
	return false;
}

void TaskbarOverlayInit() {}
void TaskbarOverlaySetStatus(TaskbarOverlayStatus) {}

/*  QtActivity  launchMode="singleTop"
 *  Android /tmp  */
void CheckIfAlreadyRunning(bool &already_running)
{
	already_running = false;
}
