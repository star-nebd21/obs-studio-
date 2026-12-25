// 2  1 AAudio  /
//
// A4 2  4 "English text" id  Java
// AudioDeviceInfo.getId() AAudio  libobs
// obs_android_audio_* "id  setDeviceId   id"
//
// "English text"USB libusb + UAC  OTG
// plan.md 8.8  10
//
// "English text"libobs  media-io/audio-io.c
// audio_output_open  pthread_create +  mixer
// obs_reset_audio()  Android AAudio
// 5

#include <aaudio/AAudio.h>

#include <dlfcn.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include <obs-module.h>
#include <obs-android.h>
#include <util/platform.h>
#include <util/threading.h>

#define AAUDIO_READ_TIMEOUT_NS 20000000LL
#define AAUDIO_MAX_READ_FRAMES 4096
#define AAUDIO_MIN_READ_FRAMES 96

/* AAudio  MMAP  API 36  __ANDROID_API__=29/35
 * clang  "'AAudio_getMMapPolicy' is unavailable: introduced in Android 36"
 *  .qoder/a4-aaudio-api.log  4  minSdk  Android 10+
 * "English text"
 *
 *  int32_t  aaudio_policy_t / AAudio_DeviceType typedef
 *  NEVER=1/AUTO=2/ALWAYS=3
 * "typedef enum AAudio_DeviceType : int32_t" int32 int32_t  ABI */
typedef int32_t (*fn_aaudio_set_mmap_policy)(int32_t);
typedef int32_t (*fn_aaudio_get_mmap_policy)(void);
typedef int32_t (*fn_aaudio_platform_mmap_policy)(int32_t device, int32_t direction);
typedef bool (*fn_aaudio_stream_is_mmap_used)(AAudioStream *);

static struct {
	fn_aaudio_set_mmap_policy set;
	fn_aaudio_get_mmap_policy get;
	fn_aaudio_platform_mmap_policy platform;
	fn_aaudio_stream_is_mmap_used used;
	bool tried;
} g_mmap;

static void mmapResolveOnce(void)
{
	g_mmap.tried = true;

	/* RTLD_NOWlibaaudio
	 * "API 36" */
	void *h = dlopen("libaaudio.so", RTLD_NOW | RTLD_LOCAL);
	if (!h) {
		blog(LOG_WARNING, "aaudio: dlopen(\"libaaudio.so\")   MMAP");
		return;
	}

	g_mmap.set = (fn_aaudio_set_mmap_policy) dlsym(h, "AAudio_setMMapPolicy");
	g_mmap.get = (fn_aaudio_get_mmap_policy) dlsym(h, "AAudio_getMMapPolicy");
	g_mmap.platform = (fn_aaudio_platform_mmap_policy) dlsym(h, "AAudio_getPlatformMMapPolicy");
	g_mmap.used = (fn_aaudio_stream_is_mmap_used) dlsym(h, "AAudioStream_isMMapUsed");

	blog(LOG_INFO, "aaudio: MMAP API 36   set=%p get=%p platform=%p isUsed=%p%s",
	     (void *) g_mmap.set, (void *) g_mmap.get, (void *) g_mmap.platform, (void *) g_mmap.used,
	     (g_mmap.set || g_mmap.used) ? "" : "NULLMMAP");
}

static inline void mmapResolve(void)
{
	static pthread_once_t once = PTHREAD_ONCE_INIT;
	pthread_once(&once, mmapResolveOnce);
}

struct aaudio_source {
	obs_source_t *source;

	AAudioStream *stream;
	pthread_t thread;
	bool thread_started;
	os_event_t *stop_event;

	uint8_t *buf;
	size_t buf_size;
	int32_t read_frames;

	/* settings */
	int32_t device_id;
	int32_t sample_rate;
	int32_t channels;
	aaudio_input_preset_t preset;
	int32_t sharing_mode;
	int32_t perf_mode;
	int32_t mmap_policy; /* AAUDIO_UNSPECIFIED "English text" */

	/* -1 =  */
	int32_t resolved_type;

	/* open  AAudio    */
	int32_t rate;
	int32_t nch;
	size_t bpf;
	enum audio_format obf;
	enum speaker_layout layout;

	uint64_t pushes;
	uint64_t frames_total;
};

static aaudio_input_preset_t parse_preset(const char *s)
{
	if (!s)
		return AAUDIO_INPUT_PRESET_GENERIC;
	if (strcmp(s, "camcorder") == 0)
		return AAUDIO_INPUT_PRESET_CAMCORDER;
	if (strcmp(s, "voice_recognition") == 0)
		return AAUDIO_INPUT_PRESET_VOICE_RECOGNITION;
	if (strcmp(s, "voice_communication") == 0)
		return AAUDIO_INPUT_PRESET_VOICE_COMMUNICATION;
	if (strcmp(s, "unprocessed") == 0)
		return AAUDIO_INPUT_PRESET_UNPROCESSED;
	return AAUDIO_INPUT_PRESET_GENERIC;
}

static const char *preset_name(aaudio_input_preset_t p)
{
	switch (p) {
	case AAUDIO_INPUT_PRESET_CAMCORDER:
		return "camcorder";
	case AAUDIO_INPUT_PRESET_VOICE_RECOGNITION:
		return "voice_recognition";
	case AAUDIO_INPUT_PRESET_VOICE_COMMUNICATION:
		return "voice_communication";
	case AAUDIO_INPUT_PRESET_UNPROCESSED:
		return "unprocessed";
	default:
		return "generic";
	}
}

/*  ObsAudioHost.MAX_ENTRIES obs_audio_host.cpp  16
 * "+" */
#define AUDIO_DEV_MAX 16

/* --- A4  AAudio  ---------------------------------------
 * "android-29" -c .qoder/a4-aaudio-api.log
 *  2 SHARING_MODE_EXCLUSIVE=0 / SHARED=1PERFORMANCE_MODE_NONE=10 /
 * POWER_SAVING=11 / LOW_LATENCY=12POLICY_NEVER=1 / AUTO=2 / ALWAYS=3
 *  AAudio_setMMapPolicy()  dlsym
 *
 * AAUDIO_PERFORMANCE_MODE_POWER_SAVING
 *  NONE    */
static int32_t parse_sharing_mode(const char *s)
{
	if (s && strcmp(s, "exclusive") == 0)
		return AAUDIO_SHARING_MODE_EXCLUSIVE;
	return AAUDIO_SHARING_MODE_SHARED;
}

static const char *sharing_mode_text(int32_t m)
{
	return (m == AAUDIO_SHARING_MODE_EXCLUSIVE) ? "exclusive" : "shared";
}

static int32_t parse_perf_mode(const char *s)
{
	if (s && strcmp(s, "low_latency") == 0)
		return AAUDIO_PERFORMANCE_MODE_LOW_LATENCY;
	if (s && strcmp(s, "power_saving") == 0)
		return AAUDIO_PERFORMANCE_MODE_POWER_SAVING;
	return AAUDIO_PERFORMANCE_MODE_NONE;
}

static const char *perf_mode_text(int32_t m)
{
	switch (m) {
	case AAUDIO_PERFORMANCE_MODE_LOW_LATENCY:
		return "low_latency";
	case AAUDIO_PERFORMANCE_MODE_POWER_SAVING:
		return "power_saving";
	default:
		return "none";
	}
}

static int32_t parse_mmap_policy(const char *s)
{
	if (s && strcmp(s, "never") == 0)
		return AAUDIO_POLICY_NEVER;
	if (s && strcmp(s, "auto") == 0)
		return AAUDIO_POLICY_AUTO;
	if (s && strcmp(s, "always") == 0)
		return AAUDIO_POLICY_ALWAYS;
	return AAUDIO_UNSPECIFIED;
}

static const char *mmap_policy_text(int32_t p)
{
	switch (p) {
	case AAUDIO_POLICY_NEVER:
		return "never";
	case AAUDIO_POLICY_AUTO:
		return "auto";
	case AAUDIO_POLICY_ALWAYS:
		return "always";
	default:
		return "unspecified";
	}
}

static void aaudio_settings_apply(struct aaudio_source *data, obs_data_t *settings)
{
	data->device_id = (int32_t) obs_data_get_int(settings, "device_id");
	data->sample_rate = (int32_t) obs_data_get_int(settings, "sample_rate");
	data->channels = (int32_t) obs_data_get_int(settings, "channels");
	data->preset = parse_preset(obs_data_get_string(settings, "input_preset"));
	data->sharing_mode = parse_sharing_mode(obs_data_get_string(settings, "sharing_mode"));
	data->perf_mode = parse_perf_mode(obs_data_get_string(settings, "performance_mode"));
	data->mmap_policy = parse_mmap_policy(obs_data_get_string(settings, "mmap_policy"));

	if (data->channels < 1 || data->channels > 2) {
		blog(LOG_WARNING, "aaudio:  %d  1~2 2", (int) data->channels);
		data->channels = 2;
	}
	if (data->sample_rate < 8000 || data->sample_rate > 192000)
		data->sample_rate = 0; /* 0 = AAUDIO_UNSPECIFIED， */
}

static void aaudio_stream_close(struct aaudio_source *data)
{
	if (!data->stream)
		return;

	aaudio_result_t res = AAudioStream_close(data->stream);
	if (res != AAUDIO_OK)
		blog(LOG_WARNING, "aaudio: AAudioStream_close  %d (%s)", (int) res,
		     AAudio_convertResultToText(res));
	data->stream = NULL;
}

static const char *aaudio_mmap_used_text(AAudioStream *stream)
{
	if (!g_mmap.used)
		return "( API 36)";
	return g_mmap.used(stream) ? "English text" : "English text";
}

/*  settings  device_id  AAudio
 *    A3  uvc_bridge_acquire
 * "/  /"
 *
 *  AAUDIO_UNSPECIFIED(=0)"0"
 * id<=0  aaudio_properties */
static void aaudio_resolve_device(struct aaudio_source *data, int32_t *out_id)
{
	*out_id = AAUDIO_UNSPECIFIED;
	data->resolved_type = -1;

	if (data->device_id <= 0) {
		blog(LOG_INFO, "aaudio: = setDeviceId AAudio");
		return;
	}

	struct obs_android_audio_device devs[AUDIO_DEV_MAX];
	int n = obs_android_audio_enum_devices(devs, AUDIO_DEV_MAX);

	if (n < 0) {
		blog(LOG_WARNING,
		     "aaudio: enum  -1"
		     "id=%d AAudio",
		     (int) data->device_id);
		*out_id = data->device_id;
		return;
	}

	for (int i = 0; i < n; i++) {
		if (devs[i].id != data->device_id)
			continue;

		*out_id = devs[i].id;
		data->resolved_type = devs[i].type;
		blog(LOG_INFO, "aaudio:  id=%d type=%d%s %d", (int) devs[i].id,
		     (int) devs[i].type, devs[i].label[0] ? devs[i].label : devs[i].product, n);
		if (!devs[i].is_source)
			blog(LOG_WARNING, "aaudio:  is_source=falseAAudio");
		return;
	}

	blog(LOG_WARNING, "aaudio:  id=%d  %d",
	     (int) data->device_id, n);
}

static bool aaudio_stream_open(struct aaudio_source *data)
{
	AAudioStreamBuilder *builder = NULL;
	aaudio_result_t res = AAudio_createStreamBuilder(&builder);
	if (res != AAUDIO_OK || !builder) {
		blog(LOG_ERROR, "aaudio: AAudio_createStreamBuilder  %d (%s)", (int) res,
		     AAudio_convertResultToText(res));
		return false;
	}

	AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_INPUT);
	/* A1  shared + noneEXCLUSIVE
	 * A4  A1  */
	AAudioStreamBuilder_setSharingMode(builder, data->sharing_mode);
	AAudioStreamBuilder_setPerformanceMode(builder, data->perf_mode);
	AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_FLOAT);
	AAudioStreamBuilder_setChannelCount(builder, data->channels);
	AAudioStreamBuilder_setSampleRate(builder, data->sample_rate);
	AAudioStreamBuilder_setInputPreset(builder, data->preset);

	int32_t want_id = AAUDIO_UNSPECIFIED;
	aaudio_resolve_device(data, &want_id);
	if (want_id != AAUDIO_UNSPECIFIED)
		AAudioStreamBuilder_setDeviceId(builder, want_id);

	/* MMAP  "This will only affect the current process"
	 *  UNSPECIFIED=
	 *    */
	mmapResolve();
	bool mmap_armed = false;
	if (data->mmap_policy != AAUDIO_UNSPECIFIED) {
		if (g_mmap.set) {
			aaudio_result_t mres = g_mmap.set(data->mmap_policy);
			mmap_armed = (mres == AAUDIO_OK);
			blog(LOG_INFO, "aaudio: AAudio_setMMapPolicy(%s)  %d%s",
			     mmap_policy_text(data->mmap_policy), (int) mres, AAudio_convertResultToText(mres));
		} else {
			blog(LOG_WARNING,
			     "aaudio:  mmap_policy=%s AAudio_setMMapPolicy API 36"
			     "English text",
			     mmap_policy_text(data->mmap_policy));
		}
	}

	res = AAudioStreamBuilder_openStream(builder, &data->stream);
	AAudioStreamBuilder_delete(builder);

	if (mmap_armed) {
		aaudio_result_t rres = g_mmap.set(AAUDIO_UNSPECIFIED);
		if (rres != AAUDIO_OK)
			blog(LOG_WARNING, "aaudio:  MMAP  %d%s  %s", (int) rres,
			     AAudio_convertResultToText(rres), mmap_policy_text(data->mmap_policy));
	}

	if (res != AAUDIO_OK || !data->stream) {
		data->stream = NULL;
		blog(LOG_ERROR,
		     "aaudio:  %d (%s)rate=%d ch=%d preset=%s sharing=%s perf=%s mmap=%s"
		     "device_id =%dsettings  %d",
		     (int) res, AAudio_convertResultToText(res), (int) data->sample_rate, (int) data->channels,
		     preset_name(data->preset), sharing_mode_text(data->sharing_mode), perf_mode_text(data->perf_mode),
		     mmap_policy_text(data->mmap_policy), (int) want_id, (int) data->device_id);
		return false;
	}

	/*  MMAP "MMAP"
	 *  NULL */
	if (g_mmap.platform && data->resolved_type >= 0) {
		int32_t pv = g_mmap.platform(data->resolved_type, AAUDIO_DIRECTION_INPUT);
		char note[96] = "";
		if (pv < 0)
			snprintf(note, sizeof(note), "%s", AAudio_convertResultToText(pv));
		blog(LOG_INFO, "aaudio: AAudio_getPlatformMMapPolicy(type=%d, INPUT) = %d%s（1=never 2=auto 3=always）",
		     (int) data->resolved_type, (int) pv, note);
	}

	/*  */
	data->rate = AAudioStream_getSampleRate(data->stream);
	data->nch = AAudioStream_getChannelCount(data->stream);

	aaudio_format_t fmt = AAudioStream_getFormat(data->stream);
	switch (fmt) {
	case AAUDIO_FORMAT_PCM_FLOAT:
		data->bpf = 4;
		data->obf = AUDIO_FORMAT_FLOAT;
		break;
	case AAUDIO_FORMAT_PCM_I16:
		data->bpf = 2;
		data->obf = AUDIO_FORMAT_16BIT;
		break;
	default:
		blog(LOG_ERROR, "aaudio:  %d float32/s16  libobs", (int) fmt);
		aaudio_stream_close(data);
		return false;
	}

	if (data->nch == 1)
		data->layout = SPEAKERS_MONO;
	else if (data->nch == 2)
		data->layout = SPEAKERS_STEREO;
	else {
		blog(LOG_ERROR, "aaudio:  %d  1/2", (int) data->nch);
		aaudio_stream_close(data);
		return false;
	}

	int32_t burst = AAudioStream_getFramesPerBurst(data->stream);
	int32_t want = burst * 2;
	if (want < AAUDIO_MIN_READ_FRAMES)
		want = AAUDIO_MIN_READ_FRAMES;
	if (want > AAUDIO_MAX_READ_FRAMES)
		want = AAUDIO_MAX_READ_FRAMES;
	data->read_frames = want;

	data->buf_size = (size_t) want * data->bpf * (size_t) data->nch;
	data->buf = bmalloc(data->buf_size);

	res = AAudioStream_requestStart(data->stream);
	if (res != AAUDIO_OK) {
		blog(LOG_ERROR, "aaudio: AAudioStream_requestStart  %d (%s)", (int) res,
		     AAudio_convertResultToText(res));
		bfree(data->buf);
		data->buf = NULL;
		data->buf_size = 0;
		aaudio_stream_close(data);
		return false;
	}

	int32_t got_id = AAudioStream_getDeviceId(data->stream);
	int32_t got_sharing = AAudioStream_getSharingMode(data->stream);
	int32_t got_perf = AAudioStream_getPerformanceMode(data->stream);

	blog(LOG_INFO,
	     "aaudio:    rate=%d ch=%d preset=%s sharing=%s perf=%s mmap=%s device=%d /"
	     "rate=%d ch=%d format=%s sharing=%s perf=%d device_id=%d xrun=%d mmap=%s burst=%d read=%d buf=%d/%d",
	     (int) data->sample_rate, (int) data->channels, preset_name(data->preset),
	     sharing_mode_text(data->sharing_mode), perf_mode_text(data->perf_mode), mmap_policy_text(data->mmap_policy),
	     (int) want_id, (int) data->rate, (int) data->nch, (fmt == AAUDIO_FORMAT_PCM_FLOAT) ? "float32" : "s16",
	     sharing_mode_text(got_sharing), (int) got_perf, (int) got_id, (int) AAudioStream_getXRunCount(data->stream),
	     aaudio_mmap_used_text(data->stream), (int) burst, (int) data->read_frames,
	     (int) AAudioStream_getBufferSizeInFrames(data->stream),
	     (int) AAudioStream_getBufferCapacityInFrames(data->stream));

	return true;
}

static void *aaudio_capture_thread(void *param)
{
	struct aaudio_source *data = param;
	uint64_t ts = os_gettime_ns();

	while (os_event_try(data->stop_event) != 0) {
		aaudio_result_t got = AAudioStream_read(data->stream, data->buf, data->read_frames,
							AAUDIO_READ_TIMEOUT_NS);
		if (got == 0)
			continue; /* ：， */
		if (got < 0) {
			if (got == AAUDIO_ERROR_TIMEOUT)
				continue;
			blog(got == AAUDIO_ERROR_DISCONNECTED ? LOG_WARNING : LOG_ERROR,
			     "aaudio: AAudioStream_read  %d (%s)state=%d", (int) got,
			     AAudio_convertResultToText(got), (int) AAudioStream_getState(data->stream));
			break;
		}

		struct obs_source_audio out = {0};
		out.data[0] = data->buf;
		out.frames = (uint32_t) got;
		out.format = data->obf;
		out.speakers = data->layout;
		out.samples_per_sec = (uint32_t) data->rate;
		out.timestamp = ts;

		ts += (uint64_t) got * 1000000000ULL / (uint64_t) data->rate;

		obs_source_output_audio(data->source, &out);

		data->pushes++;
		data->frames_total += (uint64_t) got;
		if (data->pushes == 1 || data->pushes % 100 == 0)
			blog(LOG_INFO, "aaudio:  %llu  %d  %llu   %.2f",
			     (unsigned long long) data->pushes, (int) got, (unsigned long long) data->frames_total,
			     (double) data->frames_total / (double) data->rate);
	}

	return NULL;
}

static void aaudio_capture_stop(struct aaudio_source *data)
{
	if (data->thread_started) {
		os_event_signal(data->stop_event);
		pthread_join(data->thread, NULL);
		data->thread_started = false;
		blog(LOG_INFO, "aaudio:  %llu  / %llu", (unsigned long long) data->pushes,
		     (unsigned long long) data->frames_total);
	}

	aaudio_stream_close(data);

	if (data->buf) {
		bfree(data->buf);
		data->buf = NULL;
		data->buf_size = 0;
	}

	os_event_reset(data->stop_event);
}

static bool aaudio_capture_start(struct aaudio_source *data)
{
	if (data->thread_started)
		return true;
	if (!data->stream && !aaudio_stream_open(data))
		return false;

	if (pthread_create(&data->thread, NULL, aaudio_capture_thread, data) != 0) {
		blog(LOG_ERROR, "aaudio:");
		aaudio_stream_close(data);
		return false;
	}

	data->thread_started = true;
	return true;
}

static const char *aaudio_getname(void *unused)
{
	UNUSED_PARAMETER(unused);
	return "AAudio Android";
}

static void *aaudio_create(obs_data_t *settings, obs_source_t *source)
{
	struct aaudio_source *data = bzalloc(sizeof(*data));
	data->source = source;

	if (os_event_init(&data->stop_event, OS_EVENT_TYPE_MANUAL) != 0) {
		blog(LOG_ERROR, "aaudio: os_event_init");
		bfree(data);
		return NULL;
	}

	aaudio_settings_apply(data, settings);
	return data;
}

static void aaudio_destroy(void *ptr)
{
	struct aaudio_source *data = ptr;
	if (!data)
		return;

	aaudio_capture_stop(data);
	os_event_destroy(data->stop_event);
	bfree(data);
}

static void aaudio_activate(void *ptr)
{
	struct aaudio_source *data = ptr;
	aaudio_capture_start(data);
}

static void aaudio_deactivate(void *ptr)
{
	struct aaudio_source *data = ptr;
	aaudio_capture_stop(data);
}

static void aaudio_update(void *ptr, obs_data_t *settings)
{
	struct aaudio_source *data = ptr;
	bool running = data->thread_started;

	if (running)
		aaudio_capture_stop(data);

	aaudio_settings_apply(data, settings);

	if (running && obs_source_active(data->source))
		aaudio_capture_start(data);
}

static void aaudio_get_defaults(obs_data_t *settings)
{
	obs_data_set_default_int(settings, "device_id", 0);
	obs_data_set_default_int(settings, "sample_rate", 48000);
	obs_data_set_default_int(settings, "channels", 2);
	obs_data_set_default_string(settings, "input_preset", "generic");
	/*  A1  + NONE +  MMAP
	 * A4 A1  */
	obs_data_set_default_string(settings, "sharing_mode", "shared");
	obs_data_set_default_string(settings, "performance_mode", "none");
	obs_data_set_default_string(settings, "mmap_policy", "unspecified");
}

static obs_properties_t *aaudio_properties(void *unused)
{
	obs_properties_t *props = obs_properties_create();

	UNUSED_PARAMETER(unused);

	/* A4"English text" Java  AudioDeviceInfo
	 * AAudio  libobs  obs_android_audio_*
	 *  A3  USB
	 *  JSON  idaaudio_resolve_device
	 * "English text" */
	obs_property_t *dev_list = obs_properties_add_list(props, "device_id", "English text", OBS_COMBO_TYPE_LIST,
							   OBS_COMBO_FORMAT_INT);

	struct obs_android_audio_device devs[AUDIO_DEV_MAX];
	int n = obs_android_audio_enum_devices(devs, AUDIO_DEV_MAX);

	if (!obs_android_audio_ready()) {
		obs_property_list_add_int(dev_list,
					  "App  obs_android_set_audio_host", 0);
	} else if (n < 0) {
		obs_property_list_add_int(dev_list, "English text",
					  0);
	} else {
		obs_property_list_add_int(dev_list,
					  (n == 0) ? "RECORD_AUDIO"
						   : "AAudio",
					  0);

		int hidden = 0;
		for (int i = 0; i < n; i++) {
			/* id<=0 0 "English text" AAUDIO_UNSPECIFIED
			 * is_source=false  */
			if (devs[i].id <= 0 || !devs[i].is_source) {
				hidden++;
				continue;
			}
			obs_property_list_add_int(dev_list, devs[i].label, devs[i].id);
		}
		if (hidden)
			blog(LOG_INFO, "aaudio:  %d  %d id<=0  is_source=false", n, hidden);
		if (!obs_android_audio_has_permission())
			blog(LOG_WARNING, "aaudio:  RECORD_AUDIO");
	}

	obs_properties_add_int(props, "sample_rate", "Hz0 =", 0, 192000, 100);
	obs_properties_add_int(props, "channels", "1  2", 1, 2, 1);

	obs_property_t *p = obs_properties_add_list(props, "input_preset", "English text", OBS_COMBO_TYPE_LIST,
						    OBS_COMBO_FORMAT_STRING);
	obs_property_list_add_string(p, "generic", "generic");
	obs_property_list_add_string(p, "camcorder/", "camcorder");
	obs_property_list_add_string(p, "voice_recognition", "voice_recognition");
	obs_property_list_add_string(p, "voice_communication", "voice_communication");
	obs_property_list_add_string(p, "unprocessed", "unprocessed");

	/*  A4 "English text" AAudio.h
	 * "English text" */
	p = obs_properties_add_list(props, "sharing_mode", "English text", OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
	obs_property_list_add_string(p, "shared AudioFlinger /", "shared");
	obs_property_list_add_string(p, "exclusive", "exclusive");

	p = obs_properties_add_list(props, "performance_mode", "English text", OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
	obs_property_list_add_string(p, "none", "none");
	obs_property_list_add_string(p, "low_latency", "low_latency");
	obs_property_list_add_string(p, "power_saving none", "power_saving");

	p = obs_properties_add_list(props, "mmap_policy", "MMAP  API 36  dlsym",
				    OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
	obs_property_list_add_string(p, "unspecified", "unspecified");
	obs_property_list_add_string(p, "never", "never");
	obs_property_list_add_string(p, "auto MMAP", "auto");
	obs_property_list_add_string(p, "always MMAP", "always");

	return props;
}

struct obs_source_info aaudio_input_info = {
	.id = "android_audio_input",
	.type = OBS_SOURCE_TYPE_INPUT,
	.output_flags = OBS_SOURCE_AUDIO | OBS_SOURCE_DO_NOT_DUPLICATE,
	.get_name = aaudio_getname,
	.create = aaudio_create,
	.destroy = aaudio_destroy,
	.activate = aaudio_activate,
	.deactivate = aaudio_deactivate,
	.update = aaudio_update,
	.get_defaults = aaudio_get_defaults,
	.get_properties = aaudio_properties,
	.icon_type = OBS_ICON_TYPE_AUDIO_INPUT,
};

OBS_DECLARE_MODULE()

bool obs_module_load(void)
{
	/* obs_register_source  void blog  */
	obs_register_source(&aaudio_input_info);

	if (!obs_get_source_output_flags("android_audio_input")) {
		blog(LOG_ERROR, "android-audio: 'android_audio_input' ， libobs ");
		return false;
	}

	blog(LOG_INFO, "android-audio:  'android_audio_input'（AAudio ）");
	return true;
}
