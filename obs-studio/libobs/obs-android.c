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

#include "obs-internal.h"
#include "obsconfig.h"

#include "obs-android.h"

#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/utsname.h>
#include <sys/system_properties.h>
#include <sys/sysinfo.h>
#include <inttypes.h>

/* Android  FHS APK  assets  Java
 *  obs_startup()  OBS_ROOT_PATH  libobs
 * JNI  setenv()
 *
 *   $OBS_ROOT_PATH/lib/<abi>/             .so linker
 *   $OBS_ROOT_PATH/share/obs/obs-plugins/%module%/
 *   $OBS_ROOT_PATH/share/libobs/         libobs effectregion.ini
 */

#define ROOT_PATH_ENV "OBS_ROOT_PATH"

const char *get_module_extension(void)
{
	return ".so";
}

static struct dstr root_path = {0};

static const char *get_root_path(void)
{
	if (root_path.len == 0) {
		const char *env = getenv(ROOT_PATH_ENV);
		if (env && env[0])
			dstr_copy(&root_path, env);
	}
	return root_path.len ? root_path.array : NULL;
}

void add_default_module_paths(void)
{
	const char *root = get_root_path();

	if (!root) {
		blog(LOG_ERROR,
		     "%s is not set: OBS cannot locate its plugins. The Java layer must extract the APK assets "
		     "into a private directory and export that path before calling obs_startup().",
		     ROOT_PATH_ENV);
		return;
	}

	struct dstr bin = {0};
	struct dstr data = {0};

	dstr_printf(&bin, "%s/lib", root);
	dstr_printf(&data, "%s/share/obs/obs-plugins/%%module%%", root);
	obs_add_module_path(bin.array, data.array);

	dstr_free(&data);
	dstr_free(&bin);
}

char *find_libobs_data_file(const char *file)
{
	struct dstr output;
	dstr_init(&output);

	const char *root = get_root_path();
	if (root) {
		struct dstr path = {0};
		dstr_printf(&path, "%s/share/libobs/", root);

		bool found = check_path(file, path.array, &output);
		dstr_free(&path);

		if (found)
			return output.array;
	}

	if (check_path(file, OBS_DATA_PATH "/libobs/", &output))
		return output.array;

	dstr_free(&output);
	return NULL;
}

static void log_processor_cores(void)
{
	blog(LOG_INFO, "Physical Cores: %d, Logical Cores: %d", os_get_physical_cores(), os_get_logical_cores());
}

static void log_memory_info(void)
{
	struct sysinfo info;
	if (sysinfo(&info) < 0)
		return;

	blog(LOG_INFO, "Physical Memory: %" PRIu64 "MB Total, %" PRIu64 "MB Free",
	     (uint64_t)info.totalram * info.mem_unit / 1024 / 1024,
	     ((uint64_t)info.freeram + (uint64_t)info.bufferram) * info.mem_unit / 1024 / 1024);
}

static inline void log_property(const char *key, const char *label)
{
	char value[PROP_VALUE_MAX] = {0};
	if (__system_property_get(key, value) > 0 && value[0])
		blog(LOG_INFO, "%s: %s", label, value);
}

static void log_android_version(void)
{
	log_property("ro.build.version.release", "Android Version");
	log_property("ro.build.version.sdk", "Android SDK");
	log_property("ro.product.manufacturer", "Device Manufacturer");
	log_property("ro.product.model", "Device Model");
}

static void log_abi_info(void)
{
	/*  ro.product.cpu.abi MuMu  arm64  arm
	 *  ABI  */
#if defined(__aarch64__)
	const char *abi = "arm64-v8a";
#elif defined(__arm__)
	const char *abi = "armeabi-v7a";
#elif defined(__x86_64__)
	const char *abi = "x86_64";
#elif defined(__i386__)
	const char *abi = "x86";
#else
	const char *abi = "unknown";
#endif
	blog(LOG_INFO, "Native ABI: %s", abi);
}

static void log_kernel_version(void)
{
	struct utsname info;
	if (uname(&info) < 0)
		return;

	blog(LOG_INFO, "Kernel Version: %s %s", info.sysname, info.release);
}

void log_system_info(void)
{
	log_android_version();
	log_abi_info();
	log_processor_cores();
	log_memory_info();
	log_kernel_version();
}

/* Android  Java
 *  obs_hotkey // */
bool obs_hotkeys_platform_init(struct obs_core_hotkeys *hotkeys)
{
	UNUSED_PARAMETER(hotkeys);
	return true;
}

void obs_hotkeys_platform_free(struct obs_core_hotkeys *hotkeys)
{
	UNUSED_PARAMETER(hotkeys);
}

bool obs_hotkeys_platform_is_pressed(obs_hotkeys_platform_t *context, obs_key_t key)
{
	UNUSED_PARAMETER(context);
	UNUSED_PARAMETER(key);
	return false;
}

void obs_key_to_str(obs_key_t key, struct dstr *dstr)
{
	if (key == OBS_KEY_NONE)
		return;

	dstr_copy(dstr, obs_key_to_name(key));
}

obs_key_t obs_key_from_virtual_key(int sym)
{
	UNUSED_PARAMETER(sym);
	return OBS_KEY_NONE;
}

int obs_key_to_virtual_key(obs_key_t key)
{
	UNUSED_PARAMETER(key);
	return 0;
}

static inline void add_combo_key(obs_key_t key, struct dstr *str)
{
	struct dstr key_str = {0};

	obs_key_to_str(key, &key_str);

	if (!dstr_is_empty(&key_str)) {
		if (!dstr_is_empty(str)) {
			dstr_cat(str, " + ");
		}
		dstr_cat_dstr(str, &key_str);
	}

	dstr_free(&key_str);
}

void obs_key_combination_to_str(obs_key_combination_t combination, struct dstr *str)
{
	if ((combination.modifiers & INTERACT_CONTROL_KEY) != 0) {
		add_combo_key(OBS_KEY_CONTROL, str);
	}
	if ((combination.modifiers & INTERACT_COMMAND_KEY) != 0) {
		add_combo_key(OBS_KEY_META, str);
	}
	if ((combination.modifiers & INTERACT_ALT_KEY) != 0) {
		add_combo_key(OBS_KEY_ALT, str);
	}
	if ((combination.modifiers & INTERACT_SHIFT_KEY) != 0) {
		add_combo_key(OBS_KEY_SHIFT, str);
	}
	if (combination.key != OBS_KEY_NONE) {
		add_combo_key(combination.key, str);
	}
}

/* ------------------------------------------------------------------------- */
/* Android  root  USB  obs-android.h                       */
/* ------------------------------------------------------------------------- */

/*  App obs_startup / UI
 * /C  relaxed store/load
 *  Java  os_mutex
 *  */
static const struct obs_android_usb_host *usb_host;

void obs_android_set_usb_host(const struct obs_android_usb_host *host)
{
	usb_host = host;
	blog(LOG_INFO, "obs-android: USB %s %s", host ? "English text" : "English text",
	     host ? "English text" : "English text");
}

bool obs_android_usb_ready(void)
{
	return usb_host != NULL;
}

int obs_android_usb_enum_devices(struct obs_android_usb_device *out, int max)
{
	const struct obs_android_usb_host *h = usb_host;

	if (!h || !h->get_devices)
		return -1;
	if (!out || max <= 0)
		return -1;

	int n = h->get_devices(h->param, out, max);
	if (n < 0)
		return -1;
	if (n > max)
		n = max;

	/* / Java  NUL
	 *  strlen */
	for (int i = 0; i < n; i++) {
		out[i].name[OBS_ANDROID_USB_NAME_LEN - 1] = 0;
		out[i].label[OBS_ANDROID_USB_LABEL_LEN - 1] = 0;
	}
	return n;
}

int obs_android_usb_request_permission(const char *name)
{
	const struct obs_android_usb_host *h = usb_host;

	if (!h || !h->request_permission || !name)
		return -1;
	return h->request_permission(h->param, name);
}

int obs_android_usb_open(const char *name)
{
	const struct obs_android_usb_host *h = usb_host;

	if (!h || !h->open_fd || !name)
		return -1;
	return h->open_fd(h->param, name);
}

void obs_android_usb_close(int fd)
{
	const struct obs_android_usb_host *h = usb_host;

	if (!h || !h->close_fd || fd < 0)
		return;
	h->close_fd(h->param, fd);
}

/* ------------------------------------------------------------------------- */
/* A4Android  obs-android.h                      */
/* ------------------------------------------------------------------------- */

/*  USB  App /
 * UI  relaxed store/load"English text" Java  */
static const struct obs_android_audio_host *audio_host;

void obs_android_set_audio_host(const struct obs_android_audio_host *host)
{
	audio_host = host;
	blog(LOG_INFO, "obs-android: %s", host ? "English text" : "English text");
}

bool obs_android_audio_ready(void)
{
	return audio_host != NULL;
}

int obs_android_audio_enum_devices(struct obs_android_audio_device *out, int max)
{
	const struct obs_android_audio_host *h = audio_host;

	if (!h || !h->get_devices)
		return -1;
	if (!out || max <= 0)
		return -1;

	int n = h->get_devices(h->param, out, max);
	if (n < 0)
		return -1;
	if (n > max)
		n = max;

	/*  NUL Java libobs  */
	for (int i = 0; i < n; i++) {
		out[i].product[OBS_ANDROID_AUDIO_PRODUCT_LEN - 1] = 0;
		out[i].label[OBS_ANDROID_AUDIO_LABEL_LEN - 1] = 0;
	}
	return n;
}

bool obs_android_audio_has_permission(void)
{
	const struct obs_android_audio_host *h = audio_host;

	if (!h || !h->has_capture_permission)
		return false;
	return h->has_capture_permission(h->param);
}

/* ------------------------------------------------------------------------- */
/* P-17 obs-android.h                           */
/* ------------------------------------------------------------------------- */

/*  App / UI
 *  relaxed store/load */
static const struct obs_android_camera_host *camera_host;

void obs_android_set_camera_host(const struct obs_android_camera_host *host)
{
	camera_host = host;
	blog(LOG_INFO, "obs-android: %s", host ? "English text" : "English text");
}

bool obs_android_camera_ready(void)
{
	return camera_host != NULL;
}

bool obs_android_camera_has_permission(void)
{
	const struct obs_android_camera_host *h = camera_host;

	if (!h || !h->has_capture_permission)
		return false;
	return h->has_capture_permission(h->param);
}

int obs_android_camera_request_permission(void)
{
	const struct obs_android_camera_host *h = camera_host;

	if (!h || !h->request_permission)
		return -1;
	return h->request_permission(h->param);
}

/*  fail-closed "English text" true"English text"
 * "English text"   Android
 *  */
bool obs_android_camera_capture_allowed(void)
{
	const struct obs_android_camera_host *h = camera_host;

	if (!h || !h->capture_allowed)
		return true;
	return h->capture_allowed(h->param);
}

/* ------------------------------------------------------------------------- */
/* P-18-a obs-android.h                         */
/* ------------------------------------------------------------------------- */

/*  App / UI
 *  relaxed store/load Java  */
static const struct obs_android_screen_host *screen_host;

void obs_android_set_screen_host(const struct obs_android_screen_host *host)
{
	screen_host = host;
	blog(LOG_INFO, "obs-android: %s", host ? "English text" : "English text");
}

bool obs_android_screen_ready(void)
{
	return screen_host != NULL;
}

/* fail-closed"English text" has_capture_permission
 * "English text"
 *  capture_allowed  fail-open  obs-android.h  */
bool obs_android_screen_has_consent(void)
{
	const struct obs_android_screen_host *h = screen_host;

	if (!h || !h->has_consent)
		return false;
	return h->has_consent(h->param);
}

int obs_android_screen_request_consent(void)
{
	const struct obs_android_screen_host *h = screen_host;

	if (!h || !h->request_consent)
		return -1;
	return h->request_consent(h->param);
}

/* /"English text"
 *  */
void obs_android_screen_release_consent(void)
{
	const struct obs_android_screen_host *h = screen_host;

	if (!h || !h->release_consent)
		return;
	h->release_consent(h->param);
}

/* / false  0  "
 * AImageReader" 0
 * "English text" */
bool obs_android_screen_display_size(uint32_t *width, uint32_t *height, uint32_t *dpi)
{
	const struct obs_android_screen_host *h = screen_host;

	if (width)
		*width = 0;
	if (height)
		*height = 0;
	if (dpi)
		*dpi = 0;

	if (!h || !h->display_size)
		return false;
	return h->display_size(h->param, width, height, dpi);
}

bool obs_android_screen_start_display(void *native_window)
{
	const struct obs_android_screen_host *h = screen_host;

	if (!h || !h->start_display)
		return false;
	return h->start_display(h->param, native_window);
}

/* "English text""English text"
 *    deactivate
 * "English text" plan.md   3  */
void obs_android_screen_stop_display(void)
{
	const struct obs_android_screen_host *h = screen_host;

	if (!h || !h->stop_display)
		return;
	h->stop_display(h->param);
}

/* ---- P-18-e fail-closed obs-android.h  ---- */

bool obs_android_screen_start_audio(uint32_t *sample_rate, uint32_t *channels)
{
	const struct obs_android_screen_host *h = screen_host;

	/*  display_size  0  obs_source_audio
	 * "/" 0 "English text" */
	if (sample_rate)
		*sample_rate = 0;
	if (channels)
		*channels = 0;

	if (!h || !h->start_audio)
		return false;
	return h->start_audio(h->param, sample_rate, channels);
}

void obs_android_screen_stop_audio(void)
{
	const struct obs_android_screen_host *h = screen_host;

	if (!h || !h->stop_audio)
		return;
	h->stop_audio(h->param);
}

uint32_t obs_android_screen_read_audio(int16_t *out, uint32_t max_frames)
{
	const struct obs_android_screen_host *h = screen_host;

	if (!h || !h->read_audio || !out || max_frames == 0)
		return 0;
	return h->read_audio(h->param, out, max_frames);
}
