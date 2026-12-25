#pragma once

#include "obs-defs.h"
#include "util/c99defs.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Android  root  USB / plan.md   2
 *
 *  C  .so libobs Qt  JavaVM USB
 *  Java  UsbManager openDevice  getFileDescriptor fd
 *  Java  AudioManager  Android 10  RECORD_AUDIO
 * App  libobs libobs
 *
 *  libobs  .so  NEEDED
 * libc/libdl/libm/liblibobsA3  llvm-readobj  libobs
 * "dlsym(RTLD_DEFAULT)  .so" Android
 *    libobs
 * .qoder/check-m3-syms.sh
 *
 * get_devices  libobs  update/activate
 * UI obs_get_source_properties
 * ****   obs_android_usb_request_permission()
 */

#define OBS_ANDROID_USB_NAME_LEN 64
#define OBS_ANDROID_USB_LABEL_LEN 160

/**  USB
 *   */
struct obs_android_usb_device {
	/** UsbDevice.getDeviceName() /dev/bus/usb/001/002 open  */
	char name[OBS_ANDROID_USB_NAME_LEN];
	/**  "1d6b:0103 USB Camera" */
	char label[OBS_ANDROID_USB_LABEL_LEN];
	/** UsbManager.hasPermission() */
	bool has_permission;
};

/** App NULLlibobs "English text" */
struct obs_android_usb_host {
	void *param;

	/**  out[0..max-1]>=0 -1 */
	int (*get_devices)(void *param, struct obs_android_usb_device *out, int max);

	/** 0=1= get_devices -1= */
	int (*request_permission)(void *param, const char *name);

	/** UsbDeviceConnection.getFileDescriptor()  -1 */
	int (*open_fd)(void *param, const char *name);

	/**  open_fd libusb  fd  Android  */
	void (*close_fd)(void *param, int fd);
};

/** App  NULL  obs_shutdown  */
EXPORT void obs_android_set_usb_host(const struct obs_android_usb_host *host);

/**   "English text""English text" */
EXPORT bool obs_android_usb_ready(void);

/**  */
EXPORT int obs_android_usb_enum_devices(struct obs_android_usb_device *out, int max);
EXPORT int obs_android_usb_request_permission(const char *name);
EXPORT int obs_android_usb_open(const char *name);
EXPORT void obs_android_usb_close(int fd);

/* ------------------------------------------------------------------------- */
/* A4Android  USB                   */
/* ------------------------------------------------------------------------- */

/* AAudio  C  API"English text" int deviceId
 * ** id  Java  AudioDeviceInfo.getId() **AAudio
 * "// USB" Framework
 *
 *  USB
 *   1)  fd  AAudio  openDevice"id"
 *   2)   RECORD_AUDIO
 *      "English text"Android 10
 *       USB "requestPermission" */

#define OBS_ANDROID_AUDIO_PRODUCT_LEN 64
#define OBS_ANDROID_AUDIO_LABEL_LEN 160

/** id  AAudioStreamBuilder_setDeviceId()  int */
struct obs_android_audio_device {
	/** AudioDeviceInfo.getId() AAudioStreamBuilder_setDeviceId()
	 *   0 "English text"AAudio  AAUDIO_UNSPECIFIED  0
	 *   Framework  0   id<=0
	 *   plugins/android-audio/aaudio-input.c  aaudio_properties */
	int32_t id;
	/** AudioDeviceInfo.getType()AAudio.h  AAudio_DeviceType "values are
	 *  copied from JAVA SDK device types" */
	int32_t type;
	/** AudioDeviceInfo.isSource()getDevices  INPUTS
	 *   */
	bool is_source;
	/** AudioDeviceInfo.getProductName() */
	char product[OBS_ANDROID_AUDIO_PRODUCT_LEN];
	/**  +  + id */
	char label[OBS_ANDROID_AUDIO_LABEL_LEN];
};

/** App NULL"English text" */
struct obs_android_audio_host {
	void *param;

	/**  out[0..max-1]>=00  -1 */
	int (*get_devices)(void *param, struct obs_android_audio_device *out, int max);

	/** RECORD_AUDIO  get_devices
	 *  "English text""English text" */
	bool (*has_capture_permission)(void *param);
};

/** App  NULL  */
EXPORT void obs_android_set_audio_host(const struct obs_android_audio_host *host);

/**   "English text""English text" */
EXPORT bool obs_android_audio_ready(void);

EXPORT int obs_android_audio_enum_devices(struct obs_android_audio_device *out, int max);
/**  false"English text""English text" obs_android_audio_ready() */
EXPORT bool obs_android_audio_has_permission(void);

/* ------------------------------------------------------------------------- */
/* P-17Camera2 NDK                                    */
/* ------------------------------------------------------------------------- */

/* ****CAMERA ****
 *   Camera2 NDK
 * ACameraManager_getCameraIdListLENS_FACING
 * AImageReader + ACameraCaptureSession Java
 *  Java checkSelfPermission  ContextActivity
 *  Qt  applicationStateChanged  C libobs JavaVM
 *
 *  getCameraIdList
 * "English text"
 *
 *  activate UI
 *  request_permission **** */
struct obs_android_camera_host {
	void *param;

	/** CAMERA  */
	bool (*has_capture_permission)(void *param);

	/** 0=1= has_capture_permission
	 *  -1="English text" */
	int (*request_permission)(void *param);

	/** ****  "English text""English text"
	 *  Android  Activity `onStopped` Camera2
	 *  `CAMERA_IN_USE`
	 * "English text"
	 *
	 * **/ true**fail-open has_capture_permission
	 * fail-closed "English text"
	 * "English text"   */
	bool (*capture_allowed)(void *param);
};

/** App  NULL  */
EXPORT void obs_android_set_camera_host(const struct obs_android_camera_host *host);

/**   "English text""English text" */
EXPORT bool obs_android_camera_ready(void);

/**  false"English text""English text" obs_android_camera_ready() */
EXPORT bool obs_android_camera_has_permission(void);
EXPORT int obs_android_camera_request_permission(void);

/**  capture_allowed  true  "English text" */
EXPORT bool obs_android_camera_capture_allowed(void);

/* ------------------------------------------------------------------------- */
/* P-18-a/b/dMediaProjection          */
/* ------------------------------------------------------------------------- */

/*    fd****
 *
 *  USB//
 *   1) **** checkSelfPermission
 *      MediaProjection  token Activity  onActivityResult
 *       API "English text"
 *      "English text" Java  ObsProjectionHost.java
 *       ObsPermissionHost "English text"
 *   2) ** fd**USB  open_fd  libusb  fd
 *      "English text""English text"  b  native  AImageReader ANativeWindow
 *       void* **** ANativeWindow_toSurface()NDK  __INTRODUCED_IN(26)
 *       Surface jobject  JavaJava  createVirtualDisplay
 *       link  `android`os-android.cmake:49
 *       link `mediandk`  link `android` android-camera/CMakeLists.txt
 *        ANativeWindow_*
 *       void*"ANativeWindow*"
 *       Java
 *   3) ****
 *
 *  activate UI
 * request_consent ****
 * start_display/stop_display  activate/deactivate
 *  UI  */
struct obs_android_screen_host {
	void *param;

	/**   "English text""English text"
	 *  / falsefail-closed has_capture_permission
	 *  "English text""English text" */
	bool (*has_consent)(void *param);

	/** 0=1= has_consent
	 *  -1= Activity  */
	int (*request_consent)(void *param);

	/** = "English text"****
	 *   stop_display
	 *  /
	 *  ****
	 *  "English text" +
	 *  mediaProjection    P-18-a "English text"
	 *   */
	void (*release_consent)(void *param);

	/** **** Qt  wm density=240
	 *  dpr=1.5 1067x667 vs  1280x720
	 *  dpi  0Java  160
	 *   false  0"English text" 0x0  */
	bool (*display_size)(void *param, uint32_t *width, uint32_t *height, uint32_t *dpi);

	/**  ANativeWindow AImageReader  acquireLatestSurface/getSuperWindow
	 *   void*
	 *   false =  Java  lastError
	 *   display_size  reader */
	bool (*start_display)(void *param, void *native_window);

	/** **** deactivate
	 *  "English text" */
	void (*stop_display)(void *param);

	/* ---- P-18-eAudioPlaybackCapture ----
	 *
	 * "native Java" Java
	 *  PCM Javanative  JNI
	 *   Android  Javanative
	 *    "RegisterNatives" Qt  .so
	 *    dlopen  classloader  native lib
	 *    UnsatisfiedLinkError PCM
	 *    "10 ms" Java
	 *  Java "AudioRecord"
	 *
	 * start/stop read_audio
	 * **** */

	/**  AudioRecord ****AudioRecord
	 *
	 *  obs_source_audio/ false
	 *   true  */
	bool (*start_audio)(void *param, uint32_t *sample_rate, uint32_t *channels);

	/**  AudioRecord****
	 *   free  */
	void (*stop_audio)(void *param);

	/**  max_frames  int16
	 *  0 =    */
	uint32_t (*read_audio)(void *param, int16_t *out, uint32_t max_frames);
};

/** App  NULL  */
EXPORT void obs_android_set_screen_host(const struct obs_android_screen_host *host);

/**   "English text""English text" */
EXPORT bool obs_android_screen_ready(void);

/**  false  "English text""English text" */
EXPORT bool obs_android_screen_has_consent(void);
EXPORT int obs_android_screen_request_consent(void);

/**    */
EXPORT void obs_android_screen_release_consent(void);

/*  fail-closedstop /
 * display_size/start_display  false"English text"
 *  reader */
EXPORT bool obs_android_screen_display_size(uint32_t *width, uint32_t *height, uint32_t *dpi);
EXPORT bool obs_android_screen_start_display(void *native_window);
EXPORT void obs_android_screen_stop_display(void);

/*  fail-closed start  falsestop
 * read  0 "English text""English text" */
EXPORT bool obs_android_screen_start_audio(uint32_t *sample_rate, uint32_t *channels);
EXPORT void obs_android_screen_stop_audio(void);
EXPORT uint32_t obs_android_screen_read_audio(int16_t *out, uint32_t max_frames);

#ifdef __cplusplus
}
#endif
