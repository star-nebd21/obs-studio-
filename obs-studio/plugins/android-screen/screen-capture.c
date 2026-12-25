// P-18 MediaProjection + AImageReadera
// b c /d
// e  P-18-e  **a~e **
// e "English text"48000Hz2614  614
// ****MuMu  AudioFlinger  REMOTE_SUBMIX
// `0 Tracks / Total writes: 0` 1   "English text"
// `audio_peak_all`"0""English text"
// f 0.8~1.5
// plan.md  P-18-e
//
// ****Camera2
// SurfaceFlinger

// 1) ** capture_allowed **
// CAMERA_IN_USE  OBS ****
// "English text" Home
// video_tick
// 2) **"English text"**VirtualDisplay
// 300  / 292   1.03 fps 300  / 20.000  = 15 fpsb

// "English text" FIRST_FRAME_NS
//
// NDK 30 / libobs
// 1) AIMAGE_FORMAT_RGBA_8888  R,G,B,ANdkImage.h:57-74
// AHARDWAREBUFFER_FORMAT_R8G8B8A8_UNORM  VK_FORMAT_R8G8B8A8_UNORM
// libobs  VIDEO_FORMAT_RGBA** BGRA**
// BGRAGS_BGRA  Android  gl_swap_rb_bgra
// gl-subsystem.h:176-223  BGRA
// 2)  YUV  libobs "English text"get_convert_type  RGBA
// `full_range ? CONVERT_NONE : CONVERT_RGB_LIMITED`obs-source.c:1747-1751
// CONVERT_NONE  gs_texture_set_image :2495-2499obs_source_frame
// obs.h:283-285 YUV  full range  full_range=true
// "English text" P-19
// 3)  convert_video_formatVIDEO_FORMAT_RGBA  GS_RGBAobs-internal.h:1082
// Android  GS_RGBA  GL_SRGB8_ALPHA8 format=GL_RGBA
// 1) ** alpha**P-17-c
// "alpha  0" A  255
// push_frame  A  min/max
// 4) window  reader AImageReader_getWindow  ANativeWindow_release
// camera2-input.c:121
//
// native Java ObsProjectionHost
// ****   AImageReader  ANativeWindow*  void*
// ANativeWindow_toSurface  Surface  Java  createVirtualDisplay
// libobs/obs-android.h  P-18  OBSAndroidPermissions.cpp

#include <media/NdkImageReader.h>
#include <media/NdkImage.h>

/* pthread   OBS  os_mutex_*threading.h
 *  include <pthread.h>  os_event_*DARRAY "English text" */
#include <pthread.h>

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include <obs-module.h>
#include <util/darray.h>
#include <util/platform.h>
# include <util/threading.h> /* os_atomic_*os_event_* */

#include <obs-android.h>

/*   maxImages  2
 * acquireLatestImage "English text" acquire  maxImages  AImage_delete
 *  AMEDIA_IMGREADER_MAX_IMAGES_ACQUIRED4 = 2latest + 2 */
#define MAX_IMAGES 4

/* activate
 *  video_tick  60Hz    60
 * 1 "English text" */
#define RETRY_INTERVAL_NS (1000ULL * 1000000ULL)

/* "English text" 2
 * 3   b  101 ms"English text" 1
 * VirtualDisplay
 *  RETRY_INTERVAL_NS video_tick  1  */
#define FIRST_FRAME_NS (3000ULL * 1000000ULL)

/* ****
 * "English text"
 *
 * "English text" +  mediaProjection  P-18-a
 *  longcreate  UI destroy  */
static volatile long live_sources = 0;

struct screen_source {
	obs_source_t *source;

	/* "English text""English text" 4
	 * window  reader close  delete reader window */
	AImageReader *reader;
	ANativeWindow *window;
	uint32_t width;
	uint32_t height;

	/*  reader
	 *  AImageReader_delete  join  */
	volatile long in_callback;
	volatile long shutting_down;

	uint64_t next_try_ns;   // ， RETRY_INTERVAL_NS
	bool consent_asked;     //  activate episode ， try_start
	bool cb_thread_maybe_live;

	/*  open_capture  video_tick
	 * frames_at_open "English text"frames_out
	 * "English text"
	 *  0  */
	uint64_t opened_ns;
	uint64_t frames_at_open;
	bool no_frame_warned;

	uint64_t frames_out;
	uint64_t frames_dropped;
	char last_error[256];
};

static void set_error(struct screen_source *c, const char *fmt, ...)
{
	va_list args;

	va_start(args, fmt);
	vsnprintf(c->last_error, sizeof(c->last_error), fmt, args);
	va_end(args);

	blog(LOG_WARNING, "android-screen: %s", c->last_error);
}

static void drop_frame(struct screen_source *c, const char *why, int32_t a, int32_t b)
{
	c->frames_dropped++;
	if (c->frames_dropped == 1 || (c->frames_dropped % 300) == 0)
		blog(LOG_WARNING, "android-screen: %s=%d,%d  %llu", why, (int)a, (int)b,
		     (unsigned long long)c->frames_dropped);
}

/*  RGBA  libobs
 * "English text"
 *        alpha */
static void push_frame(struct screen_source *c, AImage *image)
{
	struct obs_source_frame out = {0};
	int32_t fw = 0, fh = 0, planes = 0, row = 0, px = 0, len = 0;
	uint8_t *buf = NULL;
	AImageCropRect crop = {0};

	const bool meta_ok = (AImage_getWidth(image, &fw) == AMEDIA_OK) &&
			     (AImage_getHeight(image, &fh) == AMEDIA_OK) &&
			     (AImage_getNumberOfPlanes(image, &planes) == AMEDIA_OK) &&
			     (AImage_getCropRect(image, &crop) == AMEDIA_OK) &&
			     (AImage_getPlaneData(image, 0, &buf, &len) == AMEDIA_OK) &&
			     (AImage_getPlaneRowStride(image, 0, &row) == AMEDIA_OK) &&
			     (AImage_getPlanePixelStride(image, 0, &px) == AMEDIA_OK);
	if (!meta_ok || planes != 1 || fw <= 0 || fh <= 0 || row <= 0) {
		drop_frame(c, "AImage  1", fw, planes);
		return;
	}
	/* RGBA_8888  pixelStride  4
	 *  4  */
	if (px != 4) {
		drop_frame(c, "RGBA  pixelStride  4", px, row);
		return;
	}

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
	if (crop.right > fw)
		cw -= crop.right - fw;
	if (crop.bottom > fh)
		ch -= crop.bottom - fh;
	if (cw <= 0 || ch <= 0) {
		drop_frame(c, "English text", (int)crop.right, (int)crop.bottom);
		return;
	}

	const int32_t need = t * row + l * 4 + (ch - 1) * row + cw * 4;
	if (need > len) {
		drop_frame(c, "English text", need, len);
		return;
	}

	out.format = VIDEO_FORMAT_RGBA; //  1 ，
	out.width = (uint32_t)cw;
	out.height = (uint32_t)ch;
	out.data[0] = buf + t * row + l * 4;
	out.linesize[0] = (uint32_t)row;
	out.timestamp = os_gettime_ns();
	/*  full range  sRGB"8bit YUV  limited"
	 *    2  */
	out.full_range = true;

	/*  = **** +  300 "English text"
	 *  d /   A
	 *
	 *    1280x720  92  0
	 *  255  255  */
	if (c->frames_out == c->frames_at_open || (c->frames_out % 300) == 0) {
		uint8_t amin = 255, amax = 0;
		for (int32_t y = 0; y < ch; y += 16) {
			const uint8_t *rp = out.data[0] + (size_t)y * row;
			for (int32_t x = 0; x < cw; x += 16) {
				const uint8_t a = rp[x * 4 + 3];
				if (a < amin)
					amin = a;
				if (a > amax)
					amax = a;
			}
		}
		blog(LOG_INFO,
		     "android-screen:  %llu   %dx%d =%d =(%d,%d,%d,%d)  %dx%d alpha=[%u,%u]",
		     (unsigned long long)(c->frames_out + 1), (int)cw, (int)ch, row, (int)crop.left, (int)crop.top,
		     (int)crop.right, (int)crop.bottom, fw, fh, (unsigned)amin, (unsigned)amax);
		if (amin == 0)
			blog(LOG_WARNING, "android-screen:  alpha  0"
					  "alpha");
	}

	obs_source_output_video(c->source, &out);

	c->frames_out++;
	if (c->frames_out == 1)
		obs_source_update_properties(c->source); // "English text"
}

/* reader
 *  AImage  maxImages  acquire  */
static void on_image_available(void *context, AImageReader *reader)
{
	struct screen_source *c = context;

	os_atomic_inc_long(&c->in_callback);

	if (os_atomic_load_long(&c->shutting_down) || !reader)
		goto out;

	AImage *image = NULL;
	const media_status_t st = AImageReader_acquireLatestImage(reader, &image);
	if (st != AMEDIA_OK || !image) {
		drop_frame(c, "acquireLatestImage", (int)st, 0);
		goto out;
	}

	push_frame(c, image);
	AImage_delete(image);

out:
	os_atomic_dec_long(&c->in_callback);
}

/* ===================== P-18-e =====================
 *
 *  AudioPlaybackCapture
 * **** read_audio ****drain
 * "English text""English text"
 *  live_sources
 *  PCM   audio_sinks
 *
 * ****obs_source_get_ref / obs_source_release
 * obs_source_output_audio "English text"
 *
 *  obs-android.h  10 ms
 * "English text"
 */

/* 48k  21 ms  10 ms"English text"
 *  */
#define AUDIO_READ_FRAMES 1024

static pthread_mutex_t audio_mx = PTHREAD_MUTEX_INITIALIZER;
static DARRAY(obs_source_t *) audio_sinks;
static long audio_users = 0; /* ； audio_sinks.num ， audio_mx  */
static pthread_t audio_thread;
static bool audio_thread_started = false;
static os_event_t *audio_stop = NULL;
static int16_t *audio_buf = NULL;
static uint32_t audio_rate = 0, audio_ch = 0;
static uint64_t audio_pushes = 0, audio_frames_total = 0;
/* **"0""English text"**
 *    140  650  mp4  -91 dB */
static int audio_peak_win = 0;  /* （200 ） || */
static int audio_peak_all = 0;  /*  || */
static bool audio_nonzero_logged = false;

static void *audio_pump_thread(void *param)
{
	struct obs_source_audio out = {0};
	uint64_t ts = os_gettime_ns();

	UNUSED_PARAMETER(param);

	/*  start pthread_create  */
	out.data[0] = (uint8_t *)audio_buf;
	out.format = AUDIO_FORMAT_16BIT;
	out.speakers = (audio_ch == 1) ? SPEAKERS_MONO : SPEAKERS_STEREO;
	out.samples_per_sec = audio_rate;

	while (os_event_try(audio_stop) != 0) {
		const uint32_t got = obs_android_screen_read_audio(audio_buf, AUDIO_READ_FRAMES);
		if (got == 0) {
			os_sleep_ms(10); // ，"English text"（）
			continue;
		}

		out.frames = got;
		out.timestamp = ts;
		/*  os_gettime_ns() libobs
		 * / aaudio-input.c:464-473  */
		ts += (uint64_t)got * 1000000000ULL / (uint64_t)audio_rate;

		int peak = 0;
		for (uint32_t i = 0; i < got * audio_ch; i++) {
			const int v = (audio_buf[i] < 0) ? -(int)audio_buf[i] : (int)audio_buf[i];
			if (v > peak)
				peak = v;
		}
		if (peak > audio_peak_win)
			audio_peak_win = peak;
		if (peak > audio_peak_all) {
			audio_peak_all = peak;
			if (!audio_nonzero_logged) {
				audio_nonzero_logged = true;
				blog(LOG_INFO, "android-screen:  %d/32767 %llu", peak,
				     (unsigned long long)(audio_pushes + 1));
			}
		}

		pthread_mutex_lock(&audio_mx);
		for (size_t i = 0; i < audio_sinks.num; i++)
			obs_source_output_audio(audio_sinks.array[i], &out);
		pthread_mutex_unlock(&audio_mx);

		audio_frames_total += got;
		audio_pushes++;
		if (audio_pushes == 1 || (audio_pushes % 200) == 0) {
			blog(LOG_INFO,
			     "android-screen:  %llu  %u  %llu   %.2f  %d %d 32767",
			     (unsigned long long)audio_pushes, got, (unsigned long long)audio_frames_total,
			     (double)audio_frames_total / (double)audio_rate, audio_peak_win, audio_peak_all);
			audio_peak_win = 0;
		}
	}
	return NULL;
}

/* "English text"   c->last_error
 * "English text" */
static bool audio_pump_start(void)
{
	if (audio_thread_started)
		return true;

	uint32_t rate = 0, ch = 0;
	if (!obs_android_screen_start_audio(&rate, &ch)) {
		blog(LOG_WARNING, "android-screen:");
		return false;
	}
	if (ch != 1 && ch != 2) {
		/*  1/2  obs  planar S16  =
		 * 3  layout  */
		blog(LOG_WARNING, "android-screen:  %u  1/2", (unsigned)ch);
		obs_android_screen_stop_audio();
		return false;
	}

	audio_rate = rate;
	audio_ch = ch;
	audio_buf = bmalloc((size_t)AUDIO_READ_FRAMES * ch * sizeof(int16_t));
	if (os_event_init(&audio_stop, OS_EVENT_TYPE_MANUAL) != 0) {
		blog(LOG_ERROR, "android-screen: os_event_init");
		goto fail;
	}
	if (pthread_create(&audio_thread, NULL, audio_pump_thread, NULL) != 0) {
		blog(LOG_ERROR, "android-screen:");
		os_event_destroy(audio_stop);
		audio_stop = NULL;
		goto fail;
	}
	audio_thread_started = true;
	blog(LOG_INFO, "android-screen:  %uHz%u %d", (unsigned)rate,
	     (unsigned)ch, AUDIO_READ_FRAMES);
	return true;

fail:
	bfree(audio_buf);
	audio_buf = NULL;
	obs_android_screen_stop_audio(); //  AudioRecord，
	audio_rate = audio_ch = 0;
	return false;
}

/* ** release ** join
 *  stopAudio  short[]global ref
 * "English text" OBSAndroidPermissions.cpp "English text" */
static void audio_pump_stop(void)
{
	if (audio_thread_started) {
		os_event_signal(audio_stop);
		pthread_join(audio_thread, NULL);
		audio_thread_started = false;
		blog(LOG_INFO, "android-screen:  %llu  / %llu   %.2f  %d/32767",
		     (unsigned long long)audio_pushes, (unsigned long long)audio_frames_total,
		     (double)audio_frames_total / (double)(audio_rate ? audio_rate : 1), audio_peak_all);
	}
	if (audio_stop) {
		os_event_destroy(audio_stop);
		audio_stop = NULL;
	}
	bfree(audio_buf);
	audio_buf = NULL;
	obs_android_screen_stop_audio();
	audio_rate = audio_ch = 0;
	audio_pushes = 0;
	audio_frames_total = 0;
	audio_peak_win = 0;
	audio_peak_all = 0;
	audio_nonzero_logged = false;
}

/*  open_capture    */
static void audio_pump_acquire(struct screen_source *c)
{
	obs_source_t *ref = obs_source_get_ref(c->source);
	if (!ref) // ：，
		return;

	pthread_mutex_lock(&audio_mx);
	da_push_back(audio_sinks, &ref);
	audio_users++;
	audio_pump_start(); // ，：
	pthread_mutex_unlock(&audio_mx);
}

/* close_capture  acquire  */
static void audio_pump_release(struct screen_source *c)
{
	pthread_mutex_lock(&audio_mx);
	const size_t idx = da_find(audio_sinks, &c->source, 0);
	if (idx != DARRAY_INVALID) {
		obs_source_t *ref = audio_sinks.array[idx];
		da_erase(audio_sinks, idx);
		obs_source_release(ref);
		if (--audio_users == 0)
			audio_pump_stop();
	}
	pthread_mutex_unlock(&audio_mx);
}

/*  mixer
 *  */
static void audio_state_line(char *out, size_t out_sz)
{
	pthread_mutex_lock(&audio_mx);
	snprintf(out, out_sz, "%s%ld  %llu   %.2f  %d/32767%s",
		 audio_thread_started ? "English text" : "English text", audio_users, (unsigned long long)audio_frames_total,
		 (double)audio_frames_total / (double)(audio_rate ? audio_rate : 1), audio_peak_all,
		 (audio_thread_started && audio_peak_all == 0) ? "0 =" : "");
	pthread_mutex_unlock(&audio_mx);
}

static void close_capture(struct screen_source *c, const char *why)
{
	if (!c->reader)
		return;

	blog(LOG_INFO, "android-screen: %s", why);
	os_atomic_set_long(&c->shutting_down, 1);

	/*  join
	 *  */
	audio_pump_release(c);

	/*  reader"English text"
	 *  Java  display  */
	obs_android_screen_stop_display();

	if (c->reader) {
		AImageReader_setImageListener(c->reader, NULL);

		int waited_ms = 0;
		while (os_atomic_load_long(&c->in_callback) > 0 && waited_ms < 2000) {
			os_sleep_ms(1);
			waited_ms++;
		}
		if (os_atomic_load_long(&c->in_callback) > 0) {
			/*  reader delete
			 * AImageReader_delete  join  context  */
			c->cb_thread_maybe_live = true;
			blog(LOG_ERROR, "android-screen:  2  onImageAvailable"
					"delete reader use-after-free");
		} else {
			c->cb_thread_maybe_live = false;
			AImageReader_delete(c->reader);
		}
		c->reader = NULL;
		c->window = NULL; //  reader ，
	}

	c->width = 0;
	c->height = 0;
	os_atomic_set_long(&c->shutting_down, 0);
}

static bool open_capture(struct screen_source *c)
{
	uint32_t w = 0, h = 0, dpi = 0;

	/* "English text"
	 *  frames_out == frames_at_open 3
	 * "English text" reader  */
	c->opened_ns = os_gettime_ns();
	c->frames_at_open = c->frames_out;
	c->no_frame_warned = false;

	if (!obs_android_screen_display_size(&w, &h, &dpi)) {
		set_error(c, "Java");
		return false;
	}

	const media_status_t rst = AImageReader_new((int32_t)w, (int32_t)h, AIMAGE_FORMAT_RGBA_8888, MAX_IMAGES,
						    &c->reader);
	if (rst != AMEDIA_OK || !c->reader) {
		c->reader = NULL;
		set_error(c, "AImageReader_new(%u,%u,RGBA_8888,%d) media_status=%d", w, h, MAX_IMAGES,
			  (int)rst);
		return false;
	}

	AImageReader_ImageListener listener = {c, on_image_available};
	if (AImageReader_setImageListener(c->reader, &listener) != AMEDIA_OK) {
		set_error(c, "AImageReader_setImageListener");
		close_capture(c, "English text");
		return false;
	}

	if (AImageReader_getWindow(c->reader, &c->window) != AMEDIA_OK || !c->window) {
		c->window = NULL;
		set_error(c, "AImageReader  ANativeWindow");
		close_capture(c, "English text");
		return false;
	}

	/*  Java
	 * "WxH@Ddpi =0 Java =..."   */
	if (!obs_android_screen_start_display(c->window)) {
		set_error(c, "（%ux%u）， '' ", w, h);
		close_capture(c, "English text");
		return false;
	}

	c->width = w;
	c->height = h;

	/*  AudioRecord
	 * "English text"
	 * "English text" */
	audio_pump_acquire(c);

	blog(LOG_INFO, "android-screen:  %ux%u", w, h);
	return true;
}

/* "English text"activate  tick
 *  tick 1
 *  */
static void try_start(struct screen_source *c)
{
	if (c->reader || os_atomic_load_long(&c->shutting_down))
		return;

	if (!obs_android_screen_ready()) {
		set_error(c, "English text");
		return;
	}

	if (!obs_android_screen_has_consent()) {
		/*  episode  startActivity  Activity
		 *  Activity **** onCreate
		 * 60Hz  tick
		 * "English text""English text"
		 * activate  */
		if (!c->consent_asked) {
			c->consent_asked = true;
			const int r = obs_android_screen_request_consent();
			if (r < 0)
				set_error(c, "%d  Context  Activity  Java",
					  r);
			else
				blog(LOG_INFO, "android-screen:  %d", r);
		}
		return;
	}

	if (!open_capture(c))
		return;

	c->consent_asked = false; // ，
}

/*
 *  */
static void check_live(struct screen_source *c)
{
	if (!obs_android_screen_has_consent()) {
		/*   "English text"Java  onStop
		 *
		 *  reader
		 * consent_asked "English text" try_start
		 *   activate  */
		close_capture(c, "English text");
		c->consent_asked = true;
		return;
	}

	uint32_t w = 0, h = 0, dpi = 0;
	if (!obs_android_screen_display_size(&w, &h, &dpi)) {
		/*  Java  +
		 *  */
		return;
	}
	if (w == c->width && h == c->height)
		return;

	/* VirtualDisplay  createVirtualDisplay
	 *
	 *  `wm size` "English text"
	 *
	 * "English text" 35 ****22:37:30.602
	 *  createVirtualDisplay  `SecurityException:  don't use a token that has
	 * timed out` Java  `onStop`
	 * "English text" open_capture  try_start
	 *       22:39:43  */
	blog(LOG_INFO, "android-screen:  %ux%u  %ux%u", c->width, c->height, w, h);
	close_capture(c, "English text");
	/*  open_capture reader  reader  try_start
	 * "English text" */
}

static const char *screen_getname(void *unused)
{
	UNUSED_PARAMETER(unused);
	return "MediaProjection";
}

static void *screen_create(obs_data_t *settings, obs_source_t *source)
{
	struct screen_source *c = bzalloc(sizeof(*c));

	c->source = source;
	os_atomic_inc_long(&live_sources);
	UNUSED_PARAMETER(settings); // ：
	return c;
}

static void screen_destroy(void *data)
{
	struct screen_source *c = data;

	close_capture(c, "English text");

	/* deactivate
	 * "English text"
	 *   +  mediaProjection
	 *  stopProjection "English text"
	 *
	 *  data  */
	if (os_atomic_dec_long(&live_sources) == 0) {
		blog(LOG_INFO, "android-screen:");
		obs_android_screen_release_consent();
	}

	if (c->cb_thread_maybe_live) {
		/* reader  context=&c  data
		 * camera2-input.c:1425
		 *    2  obs_source_output_video  */
		blog(LOG_ERROR, "android-screen:  '%s'  ——  data（）",
		     obs_source_get_name(c->source));
		return;
	}

	bfree(c);
}

static void screen_activate(void *data)
{
	struct screen_source *c = data;

	c->consent_asked = false;
	try_start(c);
}

static void screen_deactivate(void *data)
{
	struct screen_source *c = data;

	close_capture(c, "English text");
}

static void screen_video_tick(void *data, float seconds)
{
	struct screen_source *c = data;
	const uint64_t now = os_gettime_ns();

	UNUSED_PARAMETER(seconds);

	/*
	 *  Java
	 *  60Hz  tick  120  */
	if (now < c->next_try_ns)
		return;
	c->next_try_ns = now + RETRY_INTERVAL_NS;

	if (c->reader) {
		if (!c->no_frame_warned && c->frames_out == c->frames_at_open &&
		    (now - c->opened_ns) > FIRST_FRAME_NS) {
			c->no_frame_warned = true;
			blog(LOG_WARNING, "android-screen:  %llu ms  %ux%u %llu"
					  "SurfaceFlinger"
					  "2",
			     (unsigned long long)((now - c->opened_ns) / 1000000ULL), c->width, c->height,
			     (unsigned long long)c->frames_out);
		}
		check_live(c);
		return;
	}

	try_start(c);
}

static obs_properties_t *screen_properties(void *data)
{
	obs_properties_t *props = obs_properties_create();
	struct screen_source *c = data;
	char state[512];
	char audio[192];

	if (c && c->reader)
		snprintf(state, sizeof(state),
			 "%ux%u %llu  %llu"
			 "English text",
			 c->width, c->height, (unsigned long long)c->frames_out,
			 (unsigned long long)c->frames_dropped);
	else if (c && c->last_error[0])
		snprintf(state, sizeof(state), "%s", c->last_error);
	else if (c)
		snprintf(state, sizeof(state), "activate %llu  %llu",
			 (unsigned long long)c->frames_out, (unsigned long long)c->frames_dropped);
	else
		snprintf(state, sizeof(state), "English text");

	obs_properties_add_text(props, "cap_state", state, OBS_TEXT_INFO);

	/*
	 * "English text" */
	audio_state_line(audio, sizeof(audio));
	obs_properties_add_text(props, "cap_audio", audio, OBS_TEXT_INFO);
	return props;
}

struct obs_source_info android_screen_capture_info = {
	.id = "android_screen_capture",
	.type = OBS_SOURCE_TYPE_INPUT,
	/* ASYNC obs_source_output_video  obs_register_source
	 * "get_width/get_height"
	 * AUDIOe  obs_source_output_audio
	 * libobs /obs-source.c:382
	 * obs-audio.c:47 "English text" */
	.output_flags = OBS_SOURCE_ASYNC_VIDEO | OBS_SOURCE_AUDIO | OBS_SOURCE_DO_NOT_DUPLICATE,
	.get_name = screen_getname,
	.create = screen_create,
	.destroy = screen_destroy,
	.activate = screen_activate,
	.deactivate = screen_deactivate,
	.video_tick = screen_video_tick,
	.get_properties = screen_properties,
};

OBS_DECLARE_MODULE()

bool obs_module_load(void)
{
	obs_register_source(&android_screen_capture_info);

	/* obs_register_source  void blog
	 * "libobs"A2  */
	const uint32_t flags = obs_get_source_output_flags("android_screen_capture");
	if (!flags) {
		blog(LOG_ERROR, "android-screen: 'android_screen_capture' ， libobs ");
		return false;
	}

	blog(LOG_INFO, "android-screen:  'android_screen_capture'（flags=0x%x， ready=%d）",
	     (unsigned)flags, (int)obs_android_screen_ready());
	return true;
}
