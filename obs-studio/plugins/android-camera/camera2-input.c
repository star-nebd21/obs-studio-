// P-17 Camera2 NDKa b c
// AImageReader + capture session  obs_source_output_videod /FPS
// e f  +
// camera2_video_tickNV12
// "English text"
//
// NDK 30
// 1)  tag ACAMERA_LENS_FACING  **byte**
//      "byte (acamera_metadata_enum_android_lens_facing_t)"，NdkCameraMetadataTags.h:3244），
// ACAMERA_SENSOR_ORIENTATION  **int32** :5477
// u8  int32 "256"
// 2) ACameraManager_getCameraIdList ** Java
// CameraManager#getCameraIdList **"as the NDK API does not support some legacy
// camera hardware"  App ****
// "English text"
// 3) ACameraManager_openCamera  @return  ACAMERA_ERROR_PERMISSION_DENIED
// CAMERA  open
// 4)  close ****ACameraDevice_close  "Close the connection and free
//      this ACameraDevice synchronously … block until all capture requests … is complete"
// NdkCameraDevice.h:196-210 ACameraCaptureSession_close ****
//      "once all captures have completed and the session has been torn down, onClosed callback
//      will be called and the session will be removed from memory"（NdkCameraCaptureSession.h:440-443），
// onClosed "all access to this ACameraCaptureSession object will cause a crash":80
// session.close()  device.close()  session
// session ** source ** kSessionCallbacks
// 5) d  ACameraMetadata ACaptureRequest
// ACameraDevice_createCaptureSessionWithSessionParameters  3
// `const ACaptureRequest* sessionParameters`NdkCameraDevice.h:791-796
// ACameraDevice_createCaptureRequest + ACaptureRequest_setEntry_i32
// NdkCaptureRequest.h:218 metadata
//
// libobs  .so  libobs JavaVM
// checkSelfPermission  Java  Context  libobs/obs-android.h
// P-17  OBSAndroidPermissions.cpp android-shell   USB/
// plan.md  S2

#include <camera/NdkCameraManager.h>
#include <camera/NdkCameraDevice.h>
#include <camera/NdkCameraCaptureSession.h>
#include <camera/NdkCaptureRequest.h>
#include <camera/NdkCameraMetadata.h>
#include <camera/NdkCameraMetadataTags.h>

/* c AImageReader AImage//
   NdkImageReader.h  ANativeWindow ， include android/native_window.h */
#include <media/NdkImageReader.h>
#include <media/NdkImage.h>

/* set_error  va_list + vsnprintfstdarg.h  va_*stdio.h  vsnprintf
    obs-module.h  —— ，"English text" */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/*  pthread_mutex_t  includeutil/threading.h  _WIN32  pthread.h
 *  threading-windows.h POSIX  */
#include <pthread.h>

#include <obs-module.h>
#include <util/platform.h>
# include <util/threading.h> /* os_atomic_*+ pthread_mutex_init_value */

#include <obs-android.h>

#define CAMERA_ID_LEN 64
#define MAX_CAMERAS 16

/* AImageReader maxImages  2
 * acquireLatestImage "English text"NdkImageReader.h:264-268
 *  acquire  maxImages  AImage_delete AMEDIA_IMGREADER_MAX_IMAGES_ACQUIRED
 * 4 = 2latest + 2d  */
#define MAX_IMAGES 4

/*  CPU
 * + 4K d ****
 *  */
#define CAP_MAX_WIDTH  1920
#define CAP_MAX_HEIGHT 1080

/* f
 * FRAME_STALL"English text" 33 ms
 *   2  = 60 "English text"****
 *   onDisconnected/onError
 *   "English text"
 * RETRY_BACKOFF = ACAMERA_ERROR_CAMERA_IN_USE
 *   1 s  5 s tick  openCamera
 *   plan.md  P-8 "English text" */
#define FRAME_STALL_NS (2000ULL * 1000000ULL)
#define RETRY_BACKOFF_MIN_MS 1000ULL
#define RETRY_BACKOFF_MAX_MS 5000ULL

/* YUV_420_888 AE
 * ** WARNING**   200
 *  */
#define MAX_SIZES 32
#define MAX_FPS_RANGES 16

/*  ACameraManager_getCameraCharacteristics  free
 *  metadata// tag  get */
struct camera2_caps {
	int32_t w[MAX_SIZES];  //  YUV_420_888 ****，
	int32_t h[MAX_SIZES];
	int num_sizes;

	int32_t fps_lo[MAX_FPS_RANGES];  // ACAMERA_CONTROL_AE_AVAILABLE_TARGET_FPS_RANGES
	int32_t fps_hi[MAX_FPS_RANGES];
	int num_fps;

	bool fps_is_session_key;  // AE_TARGET_FPS_RANGE  REQUEST_AVAILABLE_SESSION_KEYS
};

struct camera2_info {
	char id[CAMERA_ID_LEN];   // ： settings， scrub_id()
	char raw[CAMERA_ID_LEN];  // ： ACameraManager_openCamera / getCameraCharacteristics
	int facing;               // ACAMERA_LENS_FACING_*， -1
	int orientation;          // ACAMERA_SENSOR_ORIENTATION， -1
};

/*  activate  deactivate open_capture close_capture
 *  owns "English text"
 *   window  reader AImageReader_getWindow  ANativeWindow_release
 *   output/container/target/request  free
 *   device  ACameraDevice_close session  ACameraCaptureSession_close */
struct camera2_stream {
	AImageReader *reader;
	ANativeWindow *window;
	ACameraDevice *device;
	ACameraCaptureSession *session;
	ACaptureSessionOutput *output;
	ACaptureSessionOutputContainer *container;
	ACameraOutputTarget *target;
	ACaptureRequest *request;
	/*  createCaptureSessionWithSessionParameters
	 *  const ACaptureRequest*
	 *  session/device  free close_capture_locked
	 *  NULL */
	ACaptureRequest *session_params;

	int32_t width, height; // （， AImage ）
	int32_t fps_lo, fps_hi; //  AE ，0/0 = （）
};

struct camera2_source {
	obs_source_t *source;
	ACameraManager *manager;

	char camera_id[CAMERA_ID_LEN];  // "" =  facing_pref
	int facing_pref;                // -1  / 0  / 1
	int color_space_pref;           // enum video_colorspace

	/* d 0 = ****
	 *  WARNING   JSON
	 * "English text" */
	int32_t cap_w_pref, cap_h_pref;
	int32_t fps_lo_pref, fps_hi_pref;

	/* /****
	 *  - updateUI  obs_source_update   defer_update_count++
	 *    obs-source.c:1112-1113 camera2_update
	 *    obs_source_deferred_update:1093-1101 obs_source_video_tick
	 *    :1410-1411 ****"update  UI"
	 *    "English text""English text"
	 *  - activate/deactivate obs_source_video_tick  activate_refs ****
	 *    obs-source.c:1440-1461 "call activate/deactivate if the reference changed"
	 *      MAIN_VIEW/AUX_VIEW  view
	 *  - video_tickf :1463
	 *  - destroy**** UI
	 *  "/ destroy"
	 *    update  activate
	 *   "session"
	 *  f "English text"
	 * close_capture ACameraDevice_close
	 * 2000 ms **f  133 ms**b106
	 * 14.789 "English text"  14.922 "update"  14.930
	 * deactivateupdate e f
	 * 133 ms =  30 fps  4
	 *  ** win-dshow ** + "+"
	 *    133 ms
	 *    ms  2000 ms
	 *   "owns" dshow
	 *  pthread_mutex "os_mutex"  util/  grep
	 *  C  pthread_mutex + threading.h:45  pthread_mutex_init_value */
	pthread_mutex_t mtx;

	struct camera2_stream s;

	/* c
	 * shutting_down  1  acquire in_callback "English text"
	 * close_capture  AImageReader_delete   delete
	 * "Do NOT access the reader object or any of those data pointers after this method returns"
	 * NdkImageReader.h:110-114**** join  */
	volatile long shutting_down;
	volatile long in_callback;

	/* "English text" true free data
	 * context  &cfree  on_image_available
	 *  in_callback==0  false */
	bool cb_thread_maybe_live;

	uint64_t frames_out;
	uint64_t frames_dropped;

	/* f  frame_seq ****tick / activate / deactivate /
	 * update  obs-video.c:82  struct  mtx
	 *
	 *   frame_seq       push_frame  +1 tick
	 *                     os_atomic_* frames_out  uint64_t
	 *                    "English text"
	 *   last_seq / last_alive_ns   seq
	 *   next_retry_ns / retry_ms   0 =
	 *   stall_count             */
	volatile long frame_seq;
	long last_seq;
	uint64_t last_alive_ns;
	uint64_t next_retry_ns;
	uint64_t retry_ms;
	uint32_t stall_count;

	/* "English text" */
	char last_error[192];
};

static const char *facing_name(int facing)
{
	switch (facing) {
	case ACAMERA_LENS_FACING_FRONT:
		return "English text";
	case ACAMERA_LENS_FACING_BACK:
		return "English text";
	case ACAMERA_LENS_FACING_EXTERNAL:
		return "English text";
	default:
		return "English text";
	}
}

/*  -1  "English text""English text"
 *  1  */
static int get_byte_tag(const ACameraMetadata *md, uint32_t tag)
{
	ACameraMetadata_const_entry entry;
	if (ACameraMetadata_getConstEntry(md, tag, &entry) != ACAMERA_OK)
		return -1;
	if (entry.count < 1 || !entry.data.u8)
		return -1;
	return (int) entry.data.u8[0];
}

static int get_int32_tag(const ACameraMetadata *md, uint32_t tag)
{
	ACameraMetadata_const_entry entry;
	if (ACameraMetadata_getConstEntry(md, tag, &entry) != ACAMERA_OK)
		return -1;
	if (entry.count < 1 || !entry.data.i32)
		return -1;
	return (int) entry.data.i32[0];
}

/*  id  Framework/
 *  */
static void scrub_id(char *dst, size_t dst_len, const char *src)
{
	size_t i = 0;
	for (; src && src[i] && i + 1 < dst_len; i++)
		dst[i] = (unsigned char) src[i] < 0x20 ? '?' : src[i];
	dst[i] = 0;
}

/*  + <0 =  */
static int enum_cameras(ACameraManager *manager, struct camera2_info *out, int max)
{
	if (!manager || !out || max <= 0)
		return -1;

	ACameraIdList *ids = NULL;
	const camera_status_t st = ACameraManager_getCameraIdList(manager, &ids);
	if (st != ACAMERA_OK || !ids) {
		blog(LOG_WARNING, "android-camera: camera_status=%d", (int) st);
		return -1;
	}

	int n = 0;
	for (int i = 0; i < ids->numCameras && n < max; i++) {
		const char *raw_id = ids->cameraIds[i];
		char safe_id[CAMERA_ID_LEN];
		scrub_id(safe_id, sizeof(safe_id), raw_id ? raw_id : "");

		ACameraMetadata *md = NULL;
		if (ACameraManager_getCameraCharacteristics(manager, raw_id, &md) != ACAMERA_OK || !md) {
			blog(LOG_WARNING, "android-camera:  '%s' ，（）", safe_id);
		}

		struct camera2_info *c = &out[n];
		memcpy(c->id, safe_id, sizeof(c->id));
		if (raw_id) {
			memcpy(c->raw, raw_id, sizeof(c->raw));
			c->raw[sizeof(c->raw) - 1] = 0;
			if (strlen(raw_id) >= sizeof(c->raw))
				blog(LOG_WARNING,
				     "android-camera:  id  %d   id"
				     "CAMERA_ID_LEN", CAMERA_ID_LEN);
		} else {
			c->raw[0] = 0;
		}
		c->facing = md ? get_byte_tag(md, ACAMERA_LENS_FACING) : -1;
		c->orientation = md ? get_int32_tag(md, ACAMERA_SENSOR_ORIENTATION) : -1;

		blog(LOG_INFO, "android-camera: [%d] id='%s' %s（LENS_FACING=%d）=%d°", n, c->id,
		     facing_name(c->facing), c->facing, c->orientation);

		if (md)
			ACameraMetadata_free(md);
		n++;
	}

	ACameraManager_deleteCameraIdList(ids);
	return n;
}

static void log_camera_bus_state(const char *when)
{
	if (!obs_android_camera_ready()) {
		blog(LOG_WARNING,
		     "android-camera: %s   App  obs_android_set_camera_host"
		     "CAMERA",
		     when);
		return;
	}
	blog(LOG_INFO, "android-camera: %s CAMERA =%s", when,
	     obs_android_camera_has_permission() ? "English text" : "English text");
}

/* ============================ c  ============================ */

static void set_error(struct camera2_source *c, const char *fmt, ...)
{
	va_list args;
	va_start(args, fmt);
	vsnprintf(c->last_error, sizeof(c->last_error), fmt, args);
	va_end(args);
}

/* /"English text""English text"
 * "NDK"
 *  NdkCameraError.h:50-142  15
 * ACAMERA_ERROR_INVALID_DATA  ACAMERA_ERROR_TIMEOUT
 *  NOT_ENOUGH_MEMORY  + maxImages
 *    */
static const char *camera_status_text(camera_status_t st)
{
	switch ((int) st) {
	case ACAMERA_OK:
		return "English text";
	case ACAMERA_ERROR_INVALID_PARAMETER:
		return "NDK  bug";
	case ACAMERA_ERROR_CAMERA_DISCONNECTED:
		return "English text";
	case ACAMERA_ERROR_METADATA_NOT_FOUND:
		return "English text";
	case ACAMERA_ERROR_SESSION_CLOSED:
		return "English text";
	case ACAMERA_ERROR_INVALID_OPERATION:
		return "English text";
	case ACAMERA_ERROR_STREAM_CONFIGURE_FAIL:
		return "/";
	case ACAMERA_ERROR_CAMERA_IN_USE:
		return "English text";
	case ACAMERA_ERROR_MAX_CAMERA_IN_USE:
		return "English text";
	case ACAMERA_ERROR_CAMERA_DISABLED:
		return "/";
	case ACAMERA_ERROR_PERMISSION_DENIED:
		return "CAMERA";
	case ACAMERA_ERROR_UNSUPPORTED_OPERATION:
		return "HAL";
	case ACAMERA_ERROR_NOT_ENOUGH_MEMORY:
		return "/";
	case ACAMERA_ERROR_CAMERA_DEVICE:
		return "HAL";
	case ACAMERA_ERROR_CAMERA_SERVICE:
		return "English text";
	case ACAMERA_ERROR_UNKNOWN:
	default:
		return "English text";
	}
}

/*  + AE  +
 *
 *     (format, width, height, isInput)
 *      NdkCameraMetadataTags.h:4380  int32[n*4] "The configurations are
 *      listed as (format, width, height, input?) tuples"
 *      ACAMERA_SCALER_AVAILABLE_RECOMMENDED_STREAM_CONFIGURATIONS  int32[n*5]
 *      **** width,height,format,isInput,usecase:4554-4558
 *
 *    AImageReader  1080p
 *      NdkCameraDevice.h:500-502"1280x720" 720p
 *      "English text" ****
 *      d
 *     int32[2*n]NdkCameraMetadataTags.h:1403 LIMITED  NIR
 *       (min,max)  (max,max)  min<=15max= YUV
 *       :1389-1401 ****
 *       30/60 */
static void caps_add_size(struct camera2_caps *caps, int32_t w, int32_t h)
{
	for (int i = 0; i < caps->num_sizes; i++)
		if (caps->w[i] == w && caps->h[i] == h)
			return; //  format ，
	if (caps->num_sizes >= MAX_SIZES)
		return;
	caps->w[caps->num_sizes] = w;
	caps->h[caps->num_sizes] = h;
	caps->num_sizes++;
}

static void caps_add_fps(struct camera2_caps *caps, int32_t lo, int32_t hi)
{
	if (lo <= 0 || hi <= 0 || lo > hi)
		return; // ：，"English text"
	for (int i = 0; i < caps->num_fps; i++)
		if (caps->fps_lo[i] == lo && caps->fps_hi[i] == hi)
			return;
	if (caps->num_fps >= MAX_FPS_RANGES)
		return;
	caps->fps_lo[caps->num_fps] = lo;
	caps->fps_hi[caps->num_fps] = hi;
	caps->num_fps++;
}

static bool read_camera_caps(ACameraManager *manager, const struct camera2_info *cam, struct camera2_caps *caps)
{
	memset(caps, 0, sizeof(*caps));
	if (!manager || !cam || !cam->raw[0])
		return false;

	ACameraMetadata *md = NULL;
	if (ACameraManager_getCameraCharacteristics(manager, cam->raw, &md) != ACAMERA_OK || !md) {
		blog(LOG_WARNING, "android-camera:  '%s' ，/", cam->id);
		return false;
	}

	ACameraMetadata_const_entry e;
	if (ACameraMetadata_getConstEntry(md, ACAMERA_SCALER_AVAILABLE_STREAM_CONFIGURATIONS, &e) == ACAMERA_OK) {
		if (e.type == ACAMERA_TYPE_INT32 && e.data.i32 && e.count >= 4 && (e.count % 4) == 0) {
			int overflowed = 0;
			for (uint32_t i = 0; i + 3 < e.count; i += 4) {
				if (e.data.i32[i + 0] != AIMAGE_FORMAT_YUV_420_888)
					continue;
				if (e.data.i32[i + 3] != ACAMERA_SCALER_AVAILABLE_STREAM_CONFIGURATIONS_OUTPUT)
					continue;
				const int32_t w = e.data.i32[i + 1];
				const int32_t h = e.data.i32[i + 2];
				if (w <= 0 || h <= 0)
					continue; //  (0,0) ："All non-(0,0) sizes will have non-zero..."
				if (caps->num_sizes >= MAX_SIZES)
					overflowed++;
				else
					caps_add_size(caps, w, h);
			}
			if (overflowed)
				blog(LOG_WARNING, "android-camera:  '%s'  %d  MAX_SIZES=%d， %d ",
				     cam->id, overflowed, MAX_SIZES, MAX_SIZES);
		} else {
			blog(LOG_WARNING, "android-camera:  '%s' （type=%d count=%u）", cam->id, (int) e.type,
			     (unsigned) e.count);
		}
	} else {
		blog(LOG_WARNING, "android-camera:  '%s'  SCALER_AVAILABLE_STREAM_CONFIGURATIONS", cam->id);
	}

	/* "English text"
	 *  32  qsort  */
	for (int i = 1; i < caps->num_sizes; i++) {
		const int32_t w = caps->w[i], h = caps->h[i];
		const int64_t area = (int64_t) w * (int64_t) h;
		int j = i - 1;
		while (j >= 0 && (int64_t) caps->w[j] * (int64_t) caps->h[j] < area) {
			caps->w[j + 1] = caps->w[j];
			caps->h[j + 1] = caps->h[j];
			j--;
		}
		caps->w[j + 1] = w;
		caps->h[j + 1] = h;
	}

	if (ACameraMetadata_getConstEntry(md, ACAMERA_CONTROL_AE_AVAILABLE_TARGET_FPS_RANGES, &e) == ACAMERA_OK) {
		if (e.type == ACAMERA_TYPE_INT32 && e.data.i32 && e.count >= 2 && (e.count % 2) == 0) {
			for (uint32_t i = 0; i + 1 < e.count; i += 2)
				caps_add_fps(caps, e.data.i32[i], e.data.i32[i + 1]);
		} else {
			blog(LOG_WARNING, "android-camera:  '%s'  AE （type=%d count=%u）", cam->id,
			     (int) e.type, (unsigned) e.count);
		}
	}

	/*  (hi, lo) "English text" */
	for (int i = 1; i < caps->num_fps; i++) {
		const int32_t lo = caps->fps_lo[i], hi = caps->fps_hi[i];
		int j = i - 1;
		while (j >= 0 && (caps->fps_hi[j] > hi || (caps->fps_hi[j] == hi && caps->fps_lo[j] > lo))) {
			caps->fps_hi[j + 1] = caps->fps_hi[j];
			caps->fps_lo[j + 1] = caps->fps_lo[j];
			j--;
		}
		caps->fps_hi[j + 1] = hi;
		caps->fps_lo[j + 1] = lo;
	}

	/* ****int32[n]:4079
	 * createCaptureSessionWithSessionParameters  */
	if (ACameraMetadata_getConstEntry(md, ACAMERA_REQUEST_AVAILABLE_SESSION_KEYS, &e) == ACAMERA_OK &&
	    e.type == ACAMERA_TYPE_INT32 && e.data.i32) {
		for (uint32_t i = 0; i < e.count; i++)
			if (e.data.i32[i] == (int32_t) ACAMERA_CONTROL_AE_TARGET_FPS_RANGE)
				caps->fps_is_session_key = true;
	}

	ACameraMetadata_free(md);

	blog(LOG_INFO, "android-camera:  '%s' ：%d  YUV_420_888 （ %dx%d）%d  AE ，"
		       "AE_TARGET_FPS_RANGE %s",
	     cam->id, caps->num_sizes, caps->num_sizes ? (int) caps->w[0] : 0, caps->num_sizes ? (int) caps->h[0] : 0,
	     caps->num_fps, caps->fps_is_session_key ? "English text" : "English text");
	return true;
}

/* <= CAP_MAX_*  WARNING
 *  */
static bool caps_pick_auto_size(const struct camera2_info *cam, const struct camera2_caps *caps, int32_t *out_w,
				int32_t *out_h)
{
	for (int i = 0; i < caps->num_sizes; i++) {
		if (caps->w[i] <= CAP_MAX_WIDTH && caps->h[i] <= CAP_MAX_HEIGHT) {
			*out_w = caps->w[i];
			*out_h = caps->h[i];
			return true;
		}
	}
	if (caps->num_sizes > 0) {
		blog(LOG_WARNING, "android-camera:  '%s'  %dx%d  YUV_420_888 ， %dx%d",
		     cam->id, CAP_MAX_WIDTH, CAP_MAX_HEIGHT, (int) caps->w[0], (int) caps->h[0]);
		*out_w = caps->w[0];
		*out_h = caps->h[0];
		return true;
	}
	blog(LOG_WARNING, "android-camera:  '%s'  YUV_420_888 ", cam->id);
	return false;
}

/* hi hi  lo lo   (30,30)  (10,30)  hi
 *  30 AE  10 "30" */
static bool caps_pick_auto_fps(const struct camera2_caps *caps, int32_t *out_lo, int32_t *out_hi)
{
	int best = -1;
	for (int i = 0; i < caps->num_fps; i++) {
		if (best < 0 || caps->fps_hi[i] > caps->fps_hi[best] ||
		    (caps->fps_hi[i] == caps->fps_hi[best] && caps->fps_lo[i] > caps->fps_lo[best]))
			best = i;
	}
	if (best < 0)
		return false;
	*out_lo = caps->fps_lo[best];
	*out_hi = caps->fps_hi[best];
	return true;
}

static bool caps_has_size(const struct camera2_caps *caps, int32_t w, int32_t h)
{
	for (int i = 0; i < caps->num_sizes; i++)
		if (caps->w[i] == w && caps->h[i] == h)
			return true;
	return false;
}

static bool caps_has_fps(const struct camera2_caps *caps, int32_t lo, int32_t hi)
{
	for (int i = 0; i < caps->num_fps; i++)
		if (caps->fps_lo[i] == lo && caps->fps_hi[i] == hi)
			return true;
	return false;
}

/* "English text""English text"
 *   "English text""English text"
 *  WARNING"4K" */
static bool resolve_capture_size(const struct camera2_info *cam, const struct camera2_caps *caps, int32_t want_w,
				 int32_t want_h, int32_t *out_w, int32_t *out_h)
{
	if (want_w > 0 && want_h > 0) {
		if (caps_has_size(caps, want_w, want_h)) {
			*out_w = want_w;
			*out_h = want_h;
			return true;
		}
		blog(LOG_WARNING, "android-camera:  %dx%d  '%s' （）"
				  "English text",
		     (int) want_w, (int) want_h, cam->id);
	}
	return caps_pick_auto_size(cam, caps, out_w, out_h);
}

static bool resolve_fps_range(const struct camera2_info *cam, const struct camera2_caps *caps, int32_t want_lo,
			      int32_t want_hi, int32_t *out_lo, int32_t *out_hi)
{
	if (want_lo > 0 && want_hi > 0) {
		if (caps_has_fps(caps, want_lo, want_hi)) {
			*out_lo = want_lo;
			*out_hi = want_hi;
			return true;
		}
		blog(LOG_WARNING, "android-camera:  %d-%d fps  '%s'  AE ，",
		     (int) want_lo, (int) want_hi, cam->id);
	}
	return caps_pick_auto_fps(caps, out_lo, out_hi);
}

/* **** id id
 *  raw    id
 *  NDK */
static bool choose_camera(struct camera2_source *c, struct camera2_info *out)
{
	struct camera2_info cams[MAX_CAMERAS];
	const int n = enum_cameras(c->manager, cams, MAX_CAMERAS);
	if (n <= 0) {
		set_error(c, "NDK  NDK  legacy");
		return false;
	}

	if (c->camera_id[0]) {
		for (int i = 0; i < n; i++) {
			if (strcmp(cams[i].id, c->camera_id) == 0) {
				*out = cams[i];
				return true;
			}
		}
		blog(LOG_WARNING, "android-camera:  '%s'  NDK （，"
				  "NDK  legacy",
		     c->camera_id);
	}

	for (int i = 0; i < n; i++) {
		if (c->facing_pref < 0 || cams[i].facing == c->facing_pref) {
			*out = cams[i];
			return true;
		}
	}

	blog(LOG_WARNING, "android-camera: =%d ， '%s'", c->facing_pref, cams[0].id);
	*out = cams[0];
	return true;
}

static void drop_frame(struct camera2_source *c, const char *why, int32_t v1, int32_t v2)
{
	c->frames_dropped++;
	if (c->frames_dropped <= 5)
		blog(LOG_WARNING, "android-camera: %s%d,%d", why, (int) v1, (int) v2);
}

/*  min/max/avgpx  pixelStrideY  1
 *  UV  2U V  1
 * "English text""English text"
 *    Y  min==max Y
 *  */
static void scan_plane(const uint8_t *p, int32_t row, int32_t w, int32_t h, int32_t px, uint8_t *mn, uint8_t *mx,
		       double *avg)
{
	uint8_t lo = 255, hi = 0;
	unsigned long long sum = 0;
	unsigned long long n = 0;

	for (int32_t r = 0; r < h; r++) {
		const uint8_t *q = p + (size_t) r * (size_t) row;
		for (int32_t x = 0; x < w; x++) {
			const uint8_t v = q[(size_t) x * (size_t) px];
			if (v < lo)
				lo = v;
			if (v > hi)
				hi = v;
			sum += v;
			n++;
		}
	}
	*mn = lo;
	*mx = hi;
	*avg = n ? (double) sum / (double) n : 0.0;
}

/*  YUV_420_888  obs_source_output_video
 *   -  rowStride  y*rowStride
 *   - U/V  pixelStride ** 1**=2 NV21/NV12
 *      libobs  NV12 ****"NV12"
 *     NdkImage.h:162-163 "plane #1 is always U (Cb), plane #2 is always V (Cr)"，NdkImage.h:168-170
 *     "U/V planes are guaranteed to have the same row stride and pixel stride"  **U **
 *      stride 2  Cb,Cr,Cb,Cr  HAL  NV12  NV21 NV21
 *      U  2 **"NV21  U/V"'English text'**
 *
 *   -  right/bottom **** dataLength
 *     "English text"
 * obs-source.c:2445-2453  frame->color_matrix
 * full_range=false  color_range_min/max :2454-2458
 * clamp(yuv, color_range_min, color_range_max)（data/format_conversion.effect:564）
 *   frame  0 ****
 * struct obs_source_frame out = {0} android-capture  YUYV
 *   linux-v4l2/v4l2-input.c:128  plan.md  */
static void push_frame(struct camera2_source *c, AImage *image)
{
	struct obs_source_frame out = {0};
	int32_t fw = 0, fh = 0, planes = 0;
	int32_t y_row = 0, u_row = 0, v_row = 0, u_px = 0, v_px = 0;
	uint8_t *y = NULL, *u = NULL, *v = NULL;
	int y_len = 0, u_len = 0, v_len = 0;
	AImageCropRect crop = {0};

	bool meta_ok = (AImage_getWidth(image, &fw) == AMEDIA_OK) && (AImage_getHeight(image, &fh) == AMEDIA_OK) &&
		       (AImage_getNumberOfPlanes(image, &planes) == AMEDIA_OK) && (AImage_getCropRect(image, &crop) == AMEDIA_OK) &&
		       (AImage_getPlaneData(image, 0, &y, &y_len) == AMEDIA_OK) &&
		       (AImage_getPlaneRowStride(image, 0, &y_row) == AMEDIA_OK) &&
		       (AImage_getPlaneData(image, 1, &u, &u_len) == AMEDIA_OK) &&
		       (AImage_getPlaneRowStride(image, 1, &u_row) == AMEDIA_OK) &&
		       (AImage_getPlanePixelStride(image, 1, &u_px) == AMEDIA_OK);
	if (!meta_ok || planes != 3 || fw <= 0 || fh <= 0 || y_row <= 0 || u_row <= 0) {
		drop_frame(c, "AImage  3", fw, planes);
		return;
	}

	/* YUV 4:2:0 + libobs  NV12  2
	 * graphics.c:2921  */
	int32_t l = crop.left, t = crop.top;
	int32_t cw = crop.right - l, ch = crop.bottom - t;
	if (l < 0) {
		cw += l;
		l = 0;
	}
	if (t < 0) {
		ch += t;
		t = 0;
	}
	if (l + cw > fw)
		cw = fw - l;
	if (t + ch > fh)
		ch = fh - t;
	cw &= ~1;
	ch &= ~1;
	if (cw <= 0 || ch <= 0) {
		drop_frame(c, "English text", crop.right, crop.bottom);
		return;
	}

	const int32_t half_cw = cw / 2, half_ch = ch / 2;
	const int32_t y_base = l + t * y_row;
	if (y_base + (ch - 1) * y_row + cw > y_len) {
		drop_frame(c, "Y", y_base, y_len);
		return;
	}

	const bool planar = (u_px == 1);
	if (planar) {
		if (AImage_getPlaneData(image, 2, &v, &v_len) != AMEDIA_OK ||
		    AImage_getPlaneRowStride(image, 2, &v_row) != AMEDIA_OK ||
		    AImage_getPlanePixelStride(image, 2, &v_px) != AMEDIA_OK || v_px != 1 || v_row <= 0) {
			drop_frame(c, "V pixelStride!=1", u_px, v_px);
			return;
		}
		const int32_t u_base = (l / 2) + (t / 2) * u_row;
		const int32_t v_base = (l / 2) + (t / 2) * v_row;
		if (u_base + (half_ch - 1) * u_row + half_cw > u_len ||
		    v_base + (half_ch - 1) * v_row + half_cw > v_len) {
			drop_frame(c, "English text", u_len, v_len);
			return;
		}

		out.format = VIDEO_FORMAT_I420;
		out.data[0] = y + y_base;
		out.data[1] = u + u_base;
		out.data[2] = v + v_base;
		out.linesize[0] = (uint32_t) y_row;
		out.linesize[1] = (uint32_t) u_row;
		out.linesize[2] = (uint32_t) v_row;
	} else if (u_px == 2) {
		/*  UV  half_cw   2  = cw
		 *  **U **uv_base + (half_ch-1)*u_row + 2*(half_cw-1)
		 *  V  u_lenHA2Q0SW11920x1080U
		 * dataLength = */2 - 1 = 1036799"U" 1
		 *  V  NdkImage.h
		 * U/V  row/pixel stridepixelStride=2
		 *  1 "English text"
		 *  0  2  */
		const int32_t uv_base = 2 * (l / 2) + (t / 2) * u_row;
		if (uv_base + (half_ch - 1) * u_row + 2 * (half_cw - 1) >= u_len) {
			drop_frame(c, "UV", uv_base, u_len);
			return;
		}

		out.format = VIDEO_FORMAT_NV12;
		out.data[0] = y + y_base;
		out.data[1] = u + uv_base;
		out.linesize[0] = (uint32_t) y_row;
		out.linesize[1] = (uint32_t) u_row;
	} else {
		drop_frame(c, "pixelStride  1  2", u_px, planes);
		return;
	}

	out.width = (uint32_t) cw;
	out.height = (uint32_t) ch;
	out.timestamp = os_gettime_ns();
	/* Android  8bit YUV  limited(16-235)
	 * "English text"
	 *  plan.md  uvc-input.c    */
	out.full_range = false;
	if (!video_format_get_parameters_for_format((enum video_colorspace) c->color_space_pref, VIDEO_RANGE_PARTIAL,
						    out.format, out.color_matrix, out.color_range_min,
						    out.color_range_max))
		blog(LOG_WARNING, "android-camera: cs=%d fmt=0x%x 601",
		     c->color_space_pref, (unsigned) out.format);

	obs_source_output_video(c->source, &out);

	c->frames_out++;
	os_atomic_inc_long(&c->frame_seq); // f ， struct
	if (c->frames_out == 1)
		/* "English text"
		 * "English text"get_properties
		 *  reader
		 * obs-source.c:1129-1135 UI  linux-v4l2
		 * v4l2-input.c:739:760 */
		obs_source_update_properties(c->source);

	if (c->frames_out == 1 || (c->frames_out % 300) == 0) {
		uint8_t ymn, ymx, umn, umx, vmn, vmx;
		double yavg, uavg, vavg;
		blog(LOG_INFO, "android-camera:  %llu   %dx%d fmt=%s  Y=%d U=%d =(%d,%d,%d,%d)"
			       "%dx%d",
		     (unsigned long long) c->frames_out, (unsigned) cw, (unsigned) ch,
		     planar ? "I420" : "NV12", y_row, u_row, crop.left, crop.top, crop.right, crop.bottom, fw, fh);

		/*  pixelStride
		 *  obs_source_output_video  V  U  +1 */
		scan_plane(out.data[0], y_row, cw, ch, 1, &ymn, &ymx, &yavg);
		scan_plane(out.data[1], u_row, half_cw, half_ch, planar ? 1 : 2, &umn, &umx, &uavg);
		scan_plane(planar ? out.data[2] : out.data[1] + 1, planar ? v_row : u_row, half_cw, half_ch,
			   planar ? 1 : 2, &vmn, &vmx, &vavg);
		blog(LOG_INFO, "android-camera:  %llu   Y %u~%u %.1f | U %u~%u %.1f | V %u~%u %.1f"
			       "Y  min==max",
		     (unsigned long long) c->frames_out, (unsigned) ymn, (unsigned) ymx, yavg, (unsigned) umn,
		     (unsigned) umx, uavg, (unsigned) vmn, (unsigned) vmx, vavg);
	}
}

/* AImageReader  onImageAvailable"English text"
 *   "The callback happens on one dedicated thread per AImageReader instance. It is okay to use
 *    AImageReader_* and AImage_* methods within the callback."（NdkImageReader.h:316-319）
 *      ALooper acquire/
 *    acquire  AMEDIA_IMGREADER_NO_BUFFER_AVAILABLE ****
 *    :320-324
 *  acquireLatestImage  NextImage"English text"
 *  NextImage "delay":206-211 */
static void on_image_available(void *context, AImageReader *reader)
{
	struct camera2_source *c = context;

	os_atomic_inc_long(&c->in_callback);

	if (os_atomic_load_long(&c->shutting_down))
		goto out;

	AImage *image = NULL;
	const media_status_t st = AImageReader_acquireLatestImage(reader, &image);
	if (st != AMEDIA_OK || !image) {
		if (st != AMEDIA_IMGREADER_NO_BUFFER_AVAILABLE)
			blog(LOG_WARNING, "android-camera: acquireLatestImage  media_status=%d", (int) st);
		goto out;
	}

	push_frame(c, image);
	AImage_delete(image);

out:
	os_atomic_dec_long(&c->in_callback);
}

/* c ** source **context  NULL
 *    deactivate/destroy
 *  close  bfree(data) c  use-after-free
 * f "****" camera2_video_tick
 *  unregister "ACameraDevice_close
 * "
 *  FRAME_STALL_NS 2  */
static void on_device_disconnected(void *context, ACameraDevice *device)
{
	UNUSED_PARAMETER(context);
	UNUSED_PARAMETER(device);
	blog(LOG_WARNING, "android-camera: /"
			  "%u ms", (unsigned)(FRAME_STALL_NS / 1000000ULL));
}

/* error NdkCameraDevice.h:119-125  @see Java
 * CameraDevice.StateCallback.ERROR_CAMERA_IN_USE / MAX_CAMERAS_IN_USE / CAMERA_DISABLED /
 * CAMERA_DEVICE / CAMERA_SERVICENDK  Java 1/2/3/4/5
 * "Java" NDK    */
static void on_device_error(void *context, ACameraDevice *device, int error)
{
	UNUSED_PARAMETER(context);
	UNUSED_PARAMETER(device);
	blog(LOG_WARNING, "android-camera:  error=%d1= 2= 3="
			  "4= 5=", error);
}

static void on_session_closed(void *context, ACameraCaptureSession *session)
{
	UNUSED_PARAMETER(context);
	UNUSED_PARAMETER(session);
	blog(LOG_INFO, "android-camera:");
}

static void on_session_ready(void *context, ACameraCaptureSession *session)
{
	UNUSED_PARAMETER(context);
	UNUSED_PARAMETER(session);
}

static void on_session_active(void *context, ACameraCaptureSession *session)
{
	UNUSED_PARAMETER(context);
	UNUSED_PARAMETER(session);
}

/* "English text"
 *  close_capture_locked  open_capture_locked
 * close_capture_locked "English text" */
static bool capture_is_open(const struct camera2_source *c)
{
	return c->s.reader || c->s.device || c->s.session || c->s.request;
}

/*   AE
 *  */
static void arm_watchdog(struct camera2_source *c)
{
	c->last_seq = os_atomic_load_long(&c->frame_seq);
	c->last_alive_ns = os_gettime_ns();
}

static void close_capture_locked(struct camera2_source *c, const char *why)
{
	struct camera2_stream *s = &c->s;

	if (!s->reader && !s->device && !s->session && !s->request)
		return;

	os_atomic_set_long(&c->shutting_down, 1);

	if (s->session) {
		const camera_status_t st = ACameraCaptureSession_stopRepeating(s->session);
		if (st != ACAMERA_OK)
			blog(LOG_WARNING, "android-camera: stopRepeating  %d%s", (int) st, camera_status_text(st));
		/* ** session **onClosed
		 * NdkCameraCaptureSession.h:80 */
		ACameraCaptureSession_close(s->session);
		s->session = NULL;
	}

	if (s->device) {
		const camera_status_t st = ACameraDevice_close(s->device);
		if (st != ACAMERA_OK)
			blog(LOG_WARNING, "android-camera: ACameraDevice_close  %d%s", (int) st,
			     camera_status_text(st));
		s->device = NULL;
	}

	if (s->reader) {
		AImageReader_setImageListener(s->reader, NULL);

		int waited_ms = 0;
		while (os_atomic_load_long(&c->in_callback) > 0 && waited_ms < 2000) {
			os_sleep_ms(1);
			waited_ms++;
		}
		if (os_atomic_load_long(&c->in_callback) > 0) {
			/*  reader delete   AImageReader_delete
			 *  join  struct camera2_source
			 *
			 *  data "free" context  &c */
			c->cb_thread_maybe_live = true;
			blog(LOG_ERROR, "android-camera:  2  onImageAvailable"
					"delete reader use-after-free");
		} else {
			c->cb_thread_maybe_live = false;
			AImageReader_delete(s->reader);
		}
		s->reader = NULL;
		s->window = NULL; //  reader ，
	}

	if (s->request) {
		ACaptureRequest_free(s->request);
		s->request = NULL;
	}
	if (s->session_params) {
		/*  session/device  const ACaptureRequest*
		 * "English text" free */
		ACaptureRequest_free(s->session_params);
		s->session_params = NULL;
	}
	if (s->target) {
		ACameraOutputTarget_free(s->target);
		s->target = NULL;
	}
	if (s->output) {
		ACaptureSessionOutput_free(s->output);
		s->output = NULL;
	}
	if (s->container) {
		ACaptureSessionOutputContainer_free(s->container);
		s->container = NULL;
	}

	/* f ****deactivate / update /  / destroy /
	 * "English text"
	 *  5 "English text" */
	c->next_retry_ns = 0;
	c->retry_ms = 0;

	blog(LOG_INFO, "android-camera: %s  %llu  %llu", why,
	     (unsigned long long) c->frames_out, (unsigned long long) c->frames_dropped);
}

static bool open_capture_locked(struct camera2_source *c)
{
	struct camera2_stream *s = &c->s;
	struct camera2_info cam;

	if (!c->manager) {
		set_error(c, "ACameraManager Camera2");
		return false;
	}
	if (!choose_camera(c, &cam))
		return false;
	if (!cam.raw[0]) {
		/* enum_cameras "Framework  id  NULL"
		 *  raw  reader return false  AImageReader */
		set_error(c, " '%s'  id （Framework  id），", cam.id);
		return false;
	}

	if (obs_android_camera_ready() && !obs_android_camera_has_permission()) {
		set_error(c, "CAMERA");
		blog(LOG_WARNING, "android-camera: %s", c->last_error);
		return false;
	}

	c->last_error[0] = 0;
	os_atomic_set_long(&c->shutting_down, 0);

	/*  + AE
	 *  1080p "English text"
	 *  */
	struct camera2_caps caps;
	if (!read_camera_caps(c->manager, &cam, &caps)) {
		set_error(c, " '%s' ，", cam.id);
		return false;
	}

	int32_t w = 0, h = 0;
	if (!resolve_capture_size(&cam, &caps, c->cap_w_pref, c->cap_h_pref, &w, &h)) {
		set_error(c, " '%s'  YUV_420_888 ", cam.id);
		return false;
	}

	/* LEGACY ****
	 *    */
	int32_t flo = 0, fhi = 0;
	const bool have_fps = resolve_fps_range(&cam, &caps, c->fps_lo_pref, c->fps_hi_pref, &flo, &fhi);
	if (!have_fps)
		blog(LOG_WARNING, "android-camera:  '%s'  AE ， CONTROL_AE_TARGET_FPS_RANGE，"
				  "English text", cam.id);

	bool ok = true;
	ACameraDevice_StateCallbacks dev_cb = {NULL, on_device_disconnected, on_device_error, NULL};
	/*  ACameraDevice_StateCallbacks
	 * context / onDisconnected / onError / onClientSharedAccessPriorityChanged
	 * API 36 NULL  */
	AImageReader_ImageListener listener = {c, on_image_available};
	ACameraCaptureSession_stateCallbacks sess_cb = {
		NULL, on_session_closed, on_session_ready, on_session_active};

	ok = (AImageReader_new(w, h, AIMAGE_FORMAT_YUV_420_888, MAX_IMAGES, &s->reader) == AMEDIA_OK) && s->reader;
	if (!ok) {
		set_error(c, "AImageReader_new(%d,%d)", (int) w, (int) h);
		goto fail;
	}
	if (AImageReader_setImageListener(s->reader, &listener) != AMEDIA_OK) {
		set_error(c, "AImageReader_setImageListener");
		ok = false;
		goto fail;
	}
	if (AImageReader_getWindow(s->reader, &s->window) != AMEDIA_OK || !s->window) {
		set_error(c, "AImageReader  ANativeWindow");
		ok = false;
		goto fail;
	}

	const camera_status_t ost = ACameraManager_openCamera(c->manager, cam.raw, &dev_cb, &s->device);
	if (ost != ACAMERA_OK || !s->device) {
		/* openCamera "English text"
		 * "English text"
		 *  */
		set_error(c, " '%s' ：%s（camera_status=%d）", cam.id, camera_status_text(ost), (int) ost);
		blog(LOG_ERROR, "android-camera: %s", c->last_error);
		ok = false;
		goto fail;
	}

	if (ACaptureSessionOutputContainer_create(&s->container) != ACAMERA_OK) {
		set_error(c, "English text");
		ok = false;
		goto fail;
	}
	if (ACaptureSessionOutput_create(s->window, &s->output) != ACAMERA_OK) {
		set_error(c, "session output");
		ok = false;
		goto fail;
	}
	if (ACaptureSessionOutputContainer_add(s->container, s->output) != ACAMERA_OK) {
		set_error(c, "English text");
		ok = false;
		goto fail;
	}

	/* ****"the application is strongly recommended to call
	 * ACameraDevice_createCaptureSessionWithSessionParameters with the target fps range before
	 * creating the capture session … helps avoid session reconfiguration delays in cases like 60fps"
	 * NdkCameraMetadataTags.h:723-730 key
	 * REQUEST_AVAILABLE_SESSION_KEYS
	 *  target  ACaptureRequest   3  const ACaptureRequest*
	 * NdkCameraDevice.h:791-796 ACameraMetadata */
	if (have_fps && caps.fps_is_session_key) {
		const int32_t init_pair[2] = {flo, fhi};
		if (ACameraDevice_createCaptureRequest(s->device, TEMPLATE_RECORD, &s->session_params) == ACAMERA_OK &&
		    s->session_params) {
			if (ACaptureRequest_setEntry_i32(s->session_params, ACAMERA_CONTROL_AE_TARGET_FPS_RANGE, 2, init_pair) !=
			    ACAMERA_OK) {
				blog(LOG_WARNING, "android-camera:  %d-%d fps",
					 (int) flo, (int) fhi);
				ACaptureRequest_free(s->session_params);
				s->session_params = NULL;
			}
		} else {
			s->session_params = NULL;
			blog(LOG_WARNING, "android-camera:");
		}
	}

	/* **** STREAM_CONFIGURE_FAIL stateCallbacks
	 *  onConfigureFailure
	 * "English text" set_error */
	camera_status_t sst;
	if (s->session_params)
		sst = ACameraDevice_createCaptureSessionWithSessionParameters(s->device, s->container, s->session_params,
											&sess_cb, &s->session);
	else
		sst = ACameraDevice_createCaptureSession(s->device, s->container, &sess_cb, &s->session);
	if (sst != ACAMERA_OK || !s->session) {
		set_error(c, "%scamera_status=%d%dx%d + %d-%dfps %s",
			  camera_status_text(sst), (int) sst, (int) w, (int) h, (int) flo, (int) fhi,
			  s->session_params ? "English text" : "");
		ok = false;
		goto fail;
	}

	if (ACameraDevice_createCaptureRequest(s->device, TEMPLATE_RECORD, &s->request) != ACAMERA_OK || !s->request) {
		set_error(c, "TEMPLATE_RECORD");
		ok = false;
		goto fail;
	}
	/* session  ACaptureSessionOutput
	 * request  ACameraOutputTarget
	 * NdkCaptureRequest.h:67-71request  target  session  */
	if (ACameraOutputTarget_create(s->window, &s->target) != ACAMERA_OK || !s->target) {
		set_error(c, "ACameraOutputTarget");
		ok = false;
		goto fail;
	}
	if (ACaptureRequest_addTarget(s->request, s->target) != ACAMERA_OK) {
		set_error(c, "English text");
		ok = false;
		goto fail;
	}

	/* ****"English text" AE
	 *  TEMPLATE_RECORD
	 * "English text" WARNING  goto fail
	 *    = min(aeTargetFpsRange.maxFps, 1/ minFrameDuration)
	 * NdkCameraMetadataTags.h:714-720"60  30" 60 */
	if (have_fps) {
		const int32_t pair[2] = {flo, fhi};
		const camera_status_t fst =
			ACaptureRequest_setEntry_i32(s->request, ACAMERA_CONTROL_AE_TARGET_FPS_RANGE, 2, pair);
		if (fst != ACAMERA_OK)
			blog(LOG_WARNING, "android-camera:  %d-%d fps %s",
				 (int) flo, (int) fhi, camera_status_text(fst));
	}

	ACaptureRequest *reqs[1] = {s->request};
	const camera_status_t rst = ACameraCaptureSession_setRepeatingRequest(s->session, NULL, 1, reqs, NULL);
	if (rst != ACAMERA_OK) {
		set_error(c, "%scamera_status=%d", camera_status_text(rst), (int) rst);
		ok = false;
		goto fail;
	}

	s->width = w;
	s->height = h;
	s->fps_lo = have_fps ? flo : 0;
	s->fps_hi = have_fps ? fhi : 0;
	c->frames_out = 0;
	c->frames_dropped = 0;
	arm_watchdog(c); // （AE ），

	/* "English text" facingcamera_id "
	 * "P-17-e
	 *
	 *  facing_pref
	 *  update  facing camera_id
	 *  obs_source_get_settings win-dshow.cpp:1074
	 * DShowInput::SetActive  active  */
	obs_data_t *live = obs_source_get_settings(c->source);
	if (live) {
		if (obs_data_get_int(live, "facing") != (long long)cam.facing)
			obs_data_set_int(live, "facing", cam.facing);
		obs_data_release(live);
	}

	/* "English text"
	 *  */
	char fps_text[64];
	if (!have_fps)
		snprintf(fps_text, sizeof(fps_text), "English text");
	else
		snprintf(fps_text, sizeof(fps_text), "%d-%d（%s）", (int) flo, (int) fhi,
			 s->session_params ? "+" : "English text");

	blog(LOG_INFO, "android-camera:  '%s'='%s' %s =%d° =%dx%d =%s "
			       "=YUV_420_888  maxImages=%d",
	     obs_source_get_name(c->source), cam.id, facing_name(cam.facing), cam.orientation, (int) w, (int) h,
	     fps_text, MAX_IMAGES);
	return true;

fail:
	close_capture_locked(c, "English text");
	return false;
}

/* activate / deactivate / update / destroy
 * "English text"   */
static bool open_capture(struct camera2_source *c)
{
	pthread_mutex_lock(&c->mtx);
	const bool ok = open_capture_locked(c);
	pthread_mutex_unlock(&c->mtx);
	return ok;
}

static void close_capture(struct camera2_source *c, const char *why)
{
	pthread_mutex_lock(&c->mtx);
	close_capture_locked(c, why);
	pthread_mutex_unlock(&c->mtx);
}

/* ---------------------------- f  ---------------------------- */
/*
 *   1) **"English text"** capture_allowed
 *       Qt applicationStateChangedlibobs/obs-android.h  P-17  +
 *      frontend/widgets/OBSAndroidPermissions.cpp/
 *      "English text"  e
 *      Activity
 *      ACAMERA_ERROR_CAMERA_IN_USE plan.md  P-17
 *   2) ** activate/deactivate/update **obs_source_video_tick
 *      "activate_refs  activate/deactivate"obs-source.c:1440-1461
 *      video_tick  obs-video.c
 *       / update()  c
 *
 *   3) ** active **obs-video.c:66-71  tick ****
 *       active  showing  "English text"
 *       camera2_update  */
static void camera2_video_tick(void *data, float seconds)
{
	struct camera2_source *c = data;
	const uint64_t now = os_gettime_ns();
	const bool allowed = obs_android_camera_capture_allowed();

	UNUSED_PARAMETER(seconds);

	/* 1) HOME /  /  close_capture  open */
	if (!allowed && capture_is_open(c)) {
		close_capture(c, "English text");
		set_error(c, "English text");
		return;
	}

	/* 2)  */
	const long seq = os_atomic_load_long(&c->frame_seq);
	if (seq != c->last_seq) {
		c->last_seq = seq;
		c->last_alive_ns = now;
		c->stall_count = 0;
		c->retry_ms = 0;
		c->next_retry_ns = 0;
	}

	/* 3)  FRAME_STALL_NS  4
	 *     onDisconnected/onError
	 *     */
	if (capture_is_open(c) && now - c->last_alive_ns > FRAME_STALL_NS) {
		const unsigned silent_ms = (unsigned)((now - c->last_alive_ns) / 1000000ULL);
		if (c->stall_count < 3)
			blog(LOG_WARNING, "android-camera:  '%s'  %u ms （ %u ），",
			     obs_source_get_name(c->source), silent_ms, c->stall_count + 1);
		else if (c->stall_count == 3)
			blog(LOG_WARNING, "android-camera:  '%s' ，",
			     obs_source_get_name(c->source));
		c->stall_count++;
		close_capture(c, "English text");
		set_error(c, "%u ms", silent_ms);
		/*  return 4 arm_watchdog
		 *  capture_is_open  false */
	}

	/* 4)  */
	if (allowed && !capture_is_open(c) && obs_source_active(c->source) && now >= c->next_retry_ns) {
		if (open_capture(c)) {
			c->retry_ms = 0;
			c->next_retry_ns = 0;
		} else {
			c->retry_ms = c->retry_ms ? (c->retry_ms * 2ULL > RETRY_BACKOFF_MAX_MS ? RETRY_BACKOFF_MAX_MS
											       : c->retry_ms * 2ULL)
						  : RETRY_BACKOFF_MIN_MS;
			c->next_retry_ns = now + c->retry_ms * 1000000ULL;
			blog(LOG_INFO, "android-camera:  '%s' （%s），%llu ms ",
			     obs_source_get_name(c->source), c->last_error[0] ? c->last_error : "()",
			     (unsigned long long) c->retry_ms);
		}
	}
}

/* -------------------------------  ------------------------------- */

static const char *camera2_getname(void *unused)
{
	UNUSED_PARAMETER(unused);
	return "Camera2";
}

static void camera2_get_defaults(obs_data_t *settings)
{
	obs_data_set_default_string(settings, "camera_id", "");
	obs_data_set_default_int(settings, "facing", -1);
	obs_data_set_default_int(settings, "colorspace", VIDEO_CS_DEFAULT);
	/* d **** int   key
	 * "1280x720" / "10-30" =  */
	obs_data_set_default_string(settings, "cap_size", "");
	obs_data_set_default_string(settings, "fps", "");
}

static void camera2_load_settings(struct camera2_source *data, obs_data_t *settings)
{
	scrub_id(data->camera_id, sizeof(data->camera_id), obs_data_get_string(settings, "camera_id"));

	const long long f = obs_data_get_int(settings, "facing");
	data->facing_pref = (f == ACAMERA_LENS_FACING_FRONT || f == ACAMERA_LENS_FACING_BACK) ? (int) f : -1;

	/* settings  colorspace  push_frame
	 * video_format_get_parameters_for_format  default
	 * "English text" DEFAULT */
	const long long cs = obs_data_get_int(settings, "colorspace");
	data->color_space_pref = (cs >= VIDEO_CS_DEFAULT && cs <= VIDEO_CS_2100_HLG) ? (int) cs : (int) VIDEO_CS_DEFAULT;

	/* / = "auto"
	 *  0/0 = "English text" resolve_*
	 *    */
	int cw = 0, ch = 0;
	if (sscanf(obs_data_get_string(settings, "cap_size"), "%dx%d", &cw, &ch) != 2 || cw <= 0 || ch <= 0)
		cw = ch = 0;
	data->cap_w_pref = cw;
	data->cap_h_pref = ch;

	int flo = 0, fhi = 0;
	if (sscanf(obs_data_get_string(settings, "fps"), "%d-%d", &flo, &fhi) != 2 || flo <= 0 || fhi <= 0 || flo > fhi)
		flo = fhi = 0;
	data->fps_lo_pref = flo;
	data->fps_hi_pref = fhi;
}

static void *camera2_create(obs_data_t *settings, obs_source_t *source)
{
	struct camera2_source *data = bzalloc(sizeof(*data));
	data->source = source;
	data->facing_pref = -1;
	/*  PTHREAD_MUTEX_INITIALIZER  windows  pthread
	 * threading.h  init_value  */
	pthread_mutex_init_value(&data->mtx);
	if (pthread_mutex_init(&data->mtx, NULL) != 0)
		blog(LOG_ERROR, "android-camera: /");
	camera2_load_settings(data, settings);

	data->manager = ACameraManager_create();
	if (!data->manager) {
		blog(LOG_ERROR, "android-camera: ACameraManager_create()    Camera2");
		return data;
	}

	/* b "English text" */
	struct camera2_info cams[MAX_CAMERAS];
	const int n = enum_cameras(data->manager, cams, MAX_CAMERAS);
	blog(LOG_INFO, "android-camera:  '%s' ，NDK  %d ", obs_source_get_name(source), n);

	log_camera_bus_state("English text");
	return data;
}

static void camera2_destroy(void *data)
{
	struct camera2_source *c = data;
	if (!c)
		return;
	/*  manager session  device  reader
	 *  manager manager
	 * deactivate close_capture  */
	close_capture(c, "destroy");
	if (c->cb_thread_maybe_live) {
		/*  reader  context=&c  datamanager
		 *  ERROR
		 *  2
		 *  obs_source_output_video  */
		blog(LOG_ERROR, "android-camera:  '%s'  ——  data//manager（）",
		     obs_source_get_name(c->source));
		return;
	}
	if (c->manager)
		ACameraManager_delete(c->manager);
	pthread_mutex_destroy(&c->mtx);
	bfree(c);
}

static void camera2_activate(void *data)
{
	struct camera2_source *c = data;
	blog(LOG_INFO, "android-camera:  '%s'activate='%s'（=%d）",
	     obs_source_get_name(c->source), c->camera_id[0] ? c->camera_id : "()", c->facing_pref);
	log_camera_bus_state("activate");

	if (!open_capture(c))
		blog(LOG_ERROR, "android-camera:  '%s' activate ：%s", obs_source_get_name(c->source),
		     c->last_error[0] ? c->last_error : "()");
}

static void camera2_deactivate(void *data)
{
	struct camera2_source *c = data;
	blog(LOG_INFO, "android-camera:  '%s' deactivate", obs_source_get_name(c->source));
	close_capture(c, "deactivate");
}

static void camera2_update(void *data, obs_data_t *settings)
{
	struct camera2_source *c = data;
	char old_id[CAMERA_ID_LEN];
	const int old_facing = c->facing_pref;
	const int32_t old_w = c->cap_w_pref, old_h = c->cap_h_pref;
	const int32_t old_flo = c->fps_lo_pref, old_fhi = c->fps_hi_pref;

	memcpy(old_id, c->camera_id, sizeof(old_id));
	camera2_load_settings(c, settings);

	const bool id_changed = strcmp(old_id, c->camera_id) != 0;
	const bool facing_changed = old_facing != c->facing_pref;
	const bool size_changed = old_w != c->cap_w_pref || old_h != c->cap_h_pref;
	const bool fps_changed = old_flo != c->fps_lo_pref || old_fhi != c->fps_hi_pref;

	if (!id_changed && !facing_changed && !size_changed && !fps_changed)
		return; //  push_frame ，

	/* reader  session
	 * ****  "English text"
	 *  */
	blog(LOG_INFO, "android-camera: ： '%s'→'%s'  %d→%d  %dx%d→%dx%d  %d-%d→%d-%d"
		       "0/ =", old_id, c->camera_id, old_facing, c->facing_pref, (int) old_w, (int) old_h,
		       (int) c->cap_w_pref, (int) c->cap_h_pref, (int) old_flo, (int) old_fhi, (int) c->fps_lo_pref,
		       (int) c->fps_hi_pref);

	/*  =  activate
	 *  activate "English text" */
	if (obs_source_active(c->source)) {
		close_capture(c, "update");
		if (!open_capture(c))
			blog(LOG_ERROR, "android-camera:  '%s' ：%s", obs_source_get_name(c->source),
			     c->last_error[0] ? c->last_error : "()");
	}
}

/*  add_button2  add_button
 * obs-properties.h:217  OBS_DEPRECATEDpriv  data
 *  data  NULL
 *  request_permission "English text"
 *  false  "English text" */
static bool on_request_permission(obs_properties_t *props, obs_property_t *property, void *data)
{
	UNUSED_PARAMETER(props);
	UNUSED_PARAMETER(property);
	struct camera2_source *c = data;

	const int r = obs_android_camera_request_permission();
	const char *what = r == 0 ? "English text"
				  : r == 1 ? "English text"
					   : "Activity >>";
	blog(LOG_INFO, "android-camera:  %d  %s", r, what);
	if (c)
		set_error(c, "%s", what);
	return false;
}

static obs_properties_t *camera2_properties(void *data)
{
	obs_properties_t *props = obs_properties_create();
	struct camera2_source *c = data;
	struct camera2_info cams[MAX_CAMERAS];

	/*
	 * USB/ */
	if (!obs_android_camera_ready()) {
		obs_properties_add_text(props, "bus_state",
					"App  obs_android_set_camera_host",
					OBS_TEXT_INFO);
	} else if (!obs_android_camera_has_permission()) {
		obs_properties_add_text(props, "perm_state",
					"CAMERA"
					">  > OBS Studio >",
					OBS_TEXT_INFO);
		obs_properties_add_button2(props, "request_perm", "English text", on_request_permission, c);
	}

	/*  data  NULL
	 *  manager   own_manager  */
	ACameraManager *manager = c ? c->manager : ACameraManager_create();
	const bool own_manager = c ? false : true;
	const int n = manager ? enum_cameras(manager, cams, MAX_CAMERAS) : -1;

	obs_property_t *list = obs_properties_add_list(props, "camera_id", "English text", OBS_COMBO_TYPE_LIST,
						       OBS_COMBO_FORMAT_STRING);
	if (n < 0) {
		obs_property_list_add_string(list, "English text", "");
	} else if (n == 0) {
		obs_property_list_add_string(list, "NDK  NDK  legacy", "");
	} else {
		for (int i = 0; i < n; i++) {
			char text[CAMERA_ID_LEN + 96];
			snprintf(text, sizeof(text), "%s '%s'（ %d°）", facing_name(cams[i].facing), cams[i].id,
				 cams[i].orientation);
			obs_property_list_add_string(list, text, cams[i].id);
		}
		obs_property_list_add_string(list, "English text", "");
	}

	obs_property_t *facing = obs_properties_add_list(props, "facing", "English text", OBS_COMBO_TYPE_LIST,
							 OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(facing, "English text", -1);
	obs_property_list_add_int(facing, "English text", ACAMERA_LENS_FACING_BACK);
	obs_property_list_add_int(facing, "English text", ACAMERA_LENS_FACING_FRONT);

	/* d   choose_camera +
	 * read_camera_caps"English text""English text"
	 * getCameraCharacteristicsb98  MuMu
	 * c==NULL    */
	struct camera2_caps caps;
	bool have_caps = false;
	if (c && manager) {
		struct camera2_info sel;
		if (choose_camera(c, &sel))
			have_caps = read_camera_caps(manager, &sel, &caps);
	}

	char auto_size[96];
	snprintf(auto_size, sizeof(auto_size), "%d%d", CAP_MAX_WIDTH, CAP_MAX_HEIGHT);

	obs_property_t *sizes = obs_properties_add_list(props, "cap_size", "English text", OBS_COMBO_TYPE_LIST,
						     OBS_COMBO_FORMAT_STRING);
	if (have_caps && caps.num_sizes > 0) {
		obs_property_list_add_string(sizes, auto_size, "");
		for (int i = 0; i < caps.num_sizes; i++) {
			char label[96];
			char val[32];
			snprintf(val, sizeof(val), "%dx%d", (int) caps.w[i], (int) caps.h[i]);
			snprintf(label, sizeof(label), "%s（%.1f MP）", val,
				 (double) caps.w[i] * (double) caps.h[i] / 1000000.0);
			obs_property_list_add_string(sizes, label, val);
		}
	} else {
		obs_property_list_add_string(sizes, "English text", "");
	}

	obs_property_t *fpsl = obs_properties_add_list(props, "fps", "English text", OBS_COMBO_TYPE_LIST,
						     OBS_COMBO_FORMAT_STRING);
	if (have_caps && caps.num_fps > 0) {
		obs_property_list_add_string(fpsl, "English text", "");
		for (int i = 0; i < caps.num_fps; i++) {
			char label[96];
			char val[24];
			snprintf(val, sizeof(val), "%d-%d", (int) caps.fps_lo[i], (int) caps.fps_hi[i]);
			if (caps.fps_lo[i] == caps.fps_hi[i])
				snprintf(label, sizeof(label), "%s fps", val);
			else
				snprintf(label, sizeof(label), "%s fpsAE", val);
			obs_property_list_add_string(fpsl, label, val);
		}
	} else {
		obs_property_list_add_string(fpsl, "AE", "");
	}

	/* "Android  8bit YUV  limited range"
	 *  push_frame  plan.md  uvc-input
	 *  DEFAULT */
	obs_property_t *cs = obs_properties_add_list(props, "colorspace", "English text", OBS_COMBO_TYPE_LIST,
						     OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(cs, "Rec. 709", VIDEO_CS_DEFAULT);
	obs_property_list_add_int(cs, "Rec. 601", VIDEO_CS_601);
	obs_property_list_add_int(cs, "Rec. 709", VIDEO_CS_709);

	if (c) {
		/* UI  64
		 * "English text" */
		char state[512];
		char asked_fps[48];
		if (c->s.fps_hi > 0)
			snprintf(asked_fps, sizeof(asked_fps), "%d-%dfps", (int) c->s.fps_lo, (int) c->s.fps_hi);
		else
			snprintf(asked_fps, sizeof(asked_fps), "English text");
		if (c->s.reader && c->s.session)
			snprintf(state, sizeof(state),
				 "%dx%d %s %llu  %llu"
				 "English text",
				 (int) c->s.width, (int) c->s.height, asked_fps, (unsigned long long) c->frames_out,
				 (unsigned long long) c->frames_dropped);
		else if (c->last_error[0])
			snprintf(state, sizeof(state), "%s", c->last_error);
		else
			snprintf(state, sizeof(state), "activate %llu  %llu",
				 (unsigned long long) c->frames_out, (unsigned long long) c->frames_dropped);
		obs_properties_add_text(props, "cap_state", state, OBS_TEXT_INFO);
	}

	if (own_manager && manager)
		ACameraManager_delete(manager);

	return props;
}

struct obs_source_info camera2_input_info = {
	.id = "android_camera_input",
	.type = OBS_SOURCE_TYPE_INPUT,
	/*  UVC  obs_source_output_video  ASYNC
	 *  obs_register_source "get_width/get_height" */
	.output_flags = OBS_SOURCE_ASYNC_VIDEO | OBS_SOURCE_DO_NOT_DUPLICATE,
	.get_name = camera2_getname,
	.create = camera2_create,
	.destroy = camera2_destroy,
	.activate = camera2_activate,
	.deactivate = camera2_deactivate,
	/* f // camera2_video_tick
	 *  video_tick   "English text"
	 *  */
	.video_tick = camera2_video_tick,
	.update = camera2_update,
	.get_defaults = camera2_get_defaults,
	.get_properties = camera2_properties,
	.icon_type = OBS_ICON_TYPE_CAMERA,
};

OBS_DECLARE_MODULE()

bool obs_module_load(void)
{
	obs_register_source(&camera2_input_info);

	/* obs_register_source  void blog
	 * "libobs"A2  */
	const uint32_t flags = obs_get_source_output_flags("android_camera_input");
	if (!flags) {
		blog(LOG_ERROR, "android-camera: 'android_camera_input' ， libobs ");
		return false;
	}

	blog(LOG_INFO, "android-camera:  'android_camera_input'（flags=0x%x）", (unsigned) flags);

	/*    b
	 *  UI  */
	ACameraManager *m = ACameraManager_create();
	if (m) {
		struct camera2_info cams[MAX_CAMERAS];
		const int n = enum_cameras(m, cams, MAX_CAMERAS);
		blog(LOG_INFO, "android-camera:  %d", n);
		ACameraManager_delete(m);
	} else {
		blog(LOG_ERROR, "android-camera: ACameraManager_create()");
	}
	log_camera_bus_state("English text");

	return true;
}
