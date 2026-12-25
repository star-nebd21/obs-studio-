// Nikon Webcam Z PTP/MTP Live View
//
// Nikon Z  MTP/PTP  remote live view  StartLiveView
// GetLiveViewImageEx  JPEG XGA 1024x768 PTP
// cmd  data  respBulk-Only Transport JPEG  turbojpeg  BGRA
// obs_source_output_video
//
// fd  android-capture(uvc-input.c)   Android  /dev/bus/usb
// USB  Java  UsbManager fd  libobs  Android USB
// obs-android.h libusb_wrap_sys_device() fd  Java
// close(fd) obs_android_usb_close()
//
// NikonZ 8 USB MTP Rev.2.00 z8-lv-protocol-brief.md
// OpenSession   0xD1A4(LiveViewProhibitionCondition)==0
// 0xD1AC()/0xD1BC()  GetLiveViewCompressedSize   StartLiveView
// DeviceReady    GetLiveViewImageEx EndLiveView  CloseSession
// EndLiveView  CloseSession
//
// pthread activate deactivate/destroy
// shutting_down  + join camera2-input.c libusb
// PTP

#include <libusb-1.0/libusb.h>
#include <turbojpeg.h>

#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include <obs-module.h>
#include <util/platform.h>
#include <util/threading.h>

/* obs.h  #ifdef __ANDROID__  uvc-input.c  */
#include <obs-android.h>

/* PTP  /  /  6.2/6.3/6.5.11 */
#define PTP_OP_GetDeviceInfo 0x1001
#define PTP_OP_OpenSession 0x1002
#define PTP_OP_CloseSession 0x1003
#define PTP_OP_GetDevicePropValue 0x1015
#define PTP_OP_SetDevicePropValue 0x1016
#define PTP_OP_DeviceReady 0x90C8
#define PTP_OP_StartLiveView 0x9201
#define PTP_OP_EndLiveView 0x9202
#define PTP_OP_GetLiveViewCompressedSize 0x9423
#define PTP_OP_GetLiveViewImageEx 0x9428

# define PTP_PROP_LV_PROHIBITION 0xD1A4 /*  == 0  remote LV */
#define PTP_PROP_LV_IMAGE_SIZE 0xD1AC  /* 1=QVGA 2=VGA 3=XGA */
#define PTP_PROP_LV_COMPRESSION 0xD1BC /* 0~5 */

#define PTP_RESP_OK 0x2001
#define PTP_RESP_INCOMPLETE_TRANSFER 0x2007
#define PTP_RESP_ACCESS_DENIED 0x200F
#define PTP_RESP_DEVICE_BUSY 0x2019
#define PTP_RESP_SESSION_ALREADY_OPEN 0x201E
#define PTP_RESP_NOT_LIVEVIEW 0xA00B

#define PTP_EVENT_LV_STATE_CHANGED 0xC10C /* Param1: 0=OFF 1=ON */

/* Nikon VIDPID / VID +  06/01/01 */
#define NIKON_VID 0x04B0

/* LiveViewObject  4 9.7.1
 *  8 =  1024 12 = JPEG JPEG  1024  */
#define LVO_HEADER_SIZE 1024
#define LVO_OFF_DISP_SIZE 8
#define LVO_OFF_JPEG_SIZE 12

/*  0 */
#define FALLBACK_EP_OUT 0x02
#define FALLBACK_EP_IN 0x81
#define FALLBACK_EP_INT 0x83

/* / 2 s  USB3
 *  5 s  XGA JPEG  KB */
#define PTP_CMD_TIMEOUT_MS 2000
#define PTP_DATA_TIMEOUT_MS 5000

/* DeviceReady  50-100 msStartLiveView  15 s  */
#define DEVICE_READY_POLL_MS 75
#define DEVICE_READY_TIMEOUT_MS 15000

/*  USB  +  */
#define MAX_CONSEC_USB_ERR 3
#define RETRY_BACKOFF_MIN_MS 1000ULL
#define RETRY_BACKOFF_MAX_MS 8000ULL

/* libusb  */
#define NK_ERR_PROTOCOL (-1000)
# define NK_ERR_NOT_OK (-1001) /*  OKresp  */

struct nikon_source {
	obs_source_t *source;

	/* settings usb_device  UsbDevice.getDeviceName() /dev/bus/usb/001/002 */
	char usb_device[OBS_ANDROID_USB_NAME_LEN];
	int lv_size;    /* 1/2/3 */
	int lv_quality; /* 0~5 */

	/*  camera2-input.cshutting_down  1  join */
	pthread_t thread;
	volatile long thread_started;
	volatile long shutting_down;

	/* UI mtx  */
	pthread_mutex_t mtx;
	char status[256];

	/*  */
	uint64_t frames_out;
	uint64_t frames_dropped;
	uint32_t cur_w;
	uint32_t cur_h;
};

/*  PTP  */
struct nikon_cam {
	libusb_context *ctx;
	libusb_device_handle *h;
	int iface;
	int config_value; /* SET_CONFIGURATION  */
	uint8_t ep_out;
	uint8_t ep_in;
	uint8_t ep_int;
	int bridge_fd; /*  fd， obs_android_usb_close */
	uint32_t tid;  /* ：OpenSession  0， 1  */
};

/* ---------------- PTP  LSB first 5 ---------------- */

static void put_u16le(uint8_t *p, uint16_t v)
{
	p[0] = (uint8_t) v;
	p[1] = (uint8_t) (v >> 8);
}

static void put_u32le(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t) v;
	p[1] = (uint8_t) (v >> 8);
	p[2] = (uint8_t) (v >> 16);
	p[3] = (uint8_t) (v >> 24);
}

static uint16_t get_u16le(const uint8_t *p)
{
	return (uint16_t) (p[0] | (p[1] << 8));
}

static uint32_t get_u32le(const uint8_t *p)
{
	return (uint32_t) p[0] | ((uint32_t) p[1] << 8) | ((uint32_t) p[2] << 16) | ((uint32_t) p[3] << 24);
}

/* LiveViewObject **** Z8  00 02 00 00 04 00=1024
 *  PTP "English text" */
static uint32_t get_u32be(const uint8_t *p)
{
	return ((uint32_t) p[0] << 24) | ((uint32_t) p[1] << 16) | ((uint32_t) p[2] << 8) | (uint32_t) p[3];
}

static void set_status(struct nikon_source *s, const char *fmt, ...)
{
	va_list args;
	va_start(args, fmt);
	pthread_mutex_lock(&s->mtx);
	vsnprintf(s->status, sizeof(s->status), fmt, args);
	pthread_mutex_unlock(&s->mtx);
	va_end(args);
}

/*  deactivate/destroy  */
static void sleep_check(struct nikon_source *s, uint32_t ms)
{
	while (ms-- && !os_atomic_load_long(&s->shutting_down))
		os_sleep_ms(1);
}

/* ---------------- USB  8Cancel  ClearFeature  DeviceReset ---------------- */

/* with_cancel=false "claim"
 *  App  force-stop  LV +
 * bulk  stall  OpenSession  -7 */
static void usb_recover(struct nikon_cam *c, bool with_cancel)
{
	/* 1)  Bulk-In GetLiveViewImageEx
	 *    ~ KB
	 *    OpenSession DeviceReset
	 *     */
	uint8_t *scratch = bmalloc(16384);
	uint32_t drained = 0;
	for (int i = 0; i < 64; i++) {
		int xfer = 0;
		const int r = libusb_bulk_transfer(c->h, c->ep_in, scratch, 16384, &xfer, 250);
		drained += (uint32_t) xfer;
		if (r == LIBUSB_ERROR_TIMEOUT && xfer == 0)
			break;
		if (r != 0 && r != LIBUSB_ERROR_TIMEOUT && r != LIBUSB_ERROR_OVERFLOW)
			break;
	}
	bfree(scratch);
	if (drained)
		blog(LOG_WARNING, "nikon:  Bulk-In  %u", (unsigned) drained);

	/* 2)  bulk  halt3.1  ClearFeature(ENDPOINT_HALT)
	 *     Cancel(0x64) DeviceReset(0x66)  idle */
	libusb_clear_halt(c->h, c->ep_in);
	libusb_clear_halt(c->h, c->ep_out);

	if (with_cancel) {
		uint8_t cancel[6];
		put_u16le(cancel, 0x4001); /* Cancellation Code */
		put_u32le(cancel + 2, c->tid);
		libusb_control_transfer(c->h, 0x21, 0x64, 0, 0, cancel, sizeof(cancel), 1000);
	}

	libusb_control_transfer(c->h, 0x21, 0x66, 0, 0, NULL, 0, 1000);

	blog(LOG_WARNING, "nikon: USB  Bulk-In + ClearFeature halt%s + DeviceReset",
	     with_cancel ? " + Cancel" : "");
}

/* ---------------- PTP cmd  data  resp 5 ---------------- */

static int ptp_send_cmd(struct nikon_cam *c, uint16_t code, int nparams, uint32_t p1, uint32_t p2, uint32_t p3)
{
	uint8_t buf[24];
	const uint32_t len = 12 + 4 * (uint32_t) nparams;
	int xfer = 0;

	put_u32le(buf, len);
	put_u16le(buf + 4, 1); /* Container Type = Command */
	put_u16le(buf + 6, code);
	put_u32le(buf + 8, c->tid);
	put_u32le(buf + 12, p1);
	put_u32le(buf + 16, p2);
	put_u32le(buf + 20, p3);

	const int r = libusb_bulk_transfer(c->h, c->ep_out, buf, (int) len, &xfer, PTP_CMD_TIMEOUT_MS);
	if (r != 0)
		return r;
	return xfer == (int) len ? 0 : LIBUSB_ERROR_IO;
}

/*  Bulk-In
 * GetLiveViewCompressedSize / 64
 *  URB "Container Length" */
static int ptp_recv_container(struct nikon_cam *c, uint8_t *buf, uint32_t cap, uint32_t *out_len,
			      unsigned timeout_ms)
{
	uint32_t got = 0;

	while (got < 12) {
		int xfer = 0;
		const int r = libusb_bulk_transfer(c->h, c->ep_in, buf + got, (int) (cap - got), &xfer, timeout_ms);
		got += (uint32_t) xfer;
		if (r != 0 && r != LIBUSB_ERROR_OVERFLOW)
			return r;
		if (xfer == 0)
			break;
	}
	if (got < 12)
		return LIBUSB_ERROR_IO;

	const uint32_t total = get_u32le(buf);
	if (total < 12 || total > cap)
		return NK_ERR_PROTOCOL;

	while (got < total) {
		int xfer = 0;
		const int r = libusb_bulk_transfer(c->h, c->ep_in, buf + got, (int) (total - got), &xfer, timeout_ms);
		got += (uint32_t) xfer;
		if (r != 0 && r != LIBUSB_ERROR_OVERFLOW)
			return r;
		if (xfer == 0)
			break;
	}
	if (got < total)
		return LIBUSB_ERROR_IO;

	*out_len = got;
	return 0;
}

/*  Type/TransactionID4  rparam */
static int ptp_read_resp(struct nikon_cam *c, uint16_t *resp, uint32_t *rparam)
{
	uint8_t buf[64];
	uint32_t len = 0;

	const int r = ptp_recv_container(c, buf, sizeof(buf), &len, PTP_CMD_TIMEOUT_MS);
	if (r != 0)
		return r;
	if (get_u16le(buf + 4) != 3 || get_u32le(buf + 8) != c->tid)
		return NK_ERR_PROTOCOL;
	*resp = get_u16le(buf + 6);
	if (rparam)
		*rparam = len >= 16 ? get_u32le(buf + 12) : 0;
	return 0;
}

/* cmd  resp OK  NK_ERR_NOT_OK *resp */
static int ptp_simple(struct nikon_cam *c, uint16_t code, int nparams, uint32_t p1, uint16_t *resp, uint32_t *rparam)
{
	c->tid++;
	int r = ptp_send_cmd(c, code, nparams, p1, 0, 0);
	if (r != 0)
		return r;
	r = ptp_read_resp(c, resp, rparam);
	if (r != 0)
		return r;
	return *resp == PTP_RESP_OK ? 0 : NK_ERR_NOT_OK;
}

/* SetDevicePropValue cmd  data  resp
 * payload 4  */
static int ptp_data_out(struct nikon_cam *c, uint16_t code, uint32_t p1, const uint8_t *payload, uint32_t plen,
			uint16_t *resp)
{
	uint8_t buf[64];
	int xfer = 0;

	if (plen + 12 > sizeof(buf))
		return NK_ERR_PROTOCOL;

	c->tid++;
	int r = ptp_send_cmd(c, code, 1, p1, 0, 0);
	if (r != 0)
		return r;

	put_u32le(buf, 12 + plen);
	put_u16le(buf + 4, 2); /* Data */
	put_u16le(buf + 6, code);
	put_u32le(buf + 8, c->tid);
	memcpy(buf + 12, payload, plen);

	r = libusb_bulk_transfer(c->h, c->ep_out, buf, (int) (12 + plen), &xfer, PTP_CMD_TIMEOUT_MS);
	if (r != 0)
		return r;
	if (xfer != (int) (12 + plen))
		return LIBUSB_ERROR_IO;

	r = ptp_read_resp(c, resp, NULL);
	if (r != 0)
		return r;
	return *resp == PTP_RESP_OK ? 0 : NK_ERR_NOT_OK;
}

/* cmd  data  resp
 * Bulk-Only
 *  NK_ERR_NOT_OK + *resp */
static int ptp_data_in(struct nikon_cam *c, uint16_t code, int nparams, uint32_t p1, uint8_t *buf, uint32_t cap,
		       uint32_t *payload_len, uint16_t *resp, unsigned data_timeout_ms)
{
	uint32_t len = 0;

	c->tid++;
	int r = ptp_send_cmd(c, code, nparams, p1, 0, 0);
	if (r != 0)
		return r;

	r = ptp_recv_container(c, buf, cap, &len, data_timeout_ms);
	if (r != 0)
		return r;

	if (get_u16le(buf + 4) == 3) {
		/*  */
		*resp = get_u16le(buf + 6);
		return *resp == PTP_RESP_OK ? NK_ERR_PROTOCOL : NK_ERR_NOT_OK;
	}
	if (get_u16le(buf + 4) != 2 || get_u16le(buf + 6) != code || get_u32le(buf + 8) != c->tid)
		return NK_ERR_PROTOCOL;

	*payload_len = get_u32le(buf) - 12;

	r = ptp_read_resp(c, resp, NULL);
	if (r != 0)
		return r;
	return *resp == PTP_RESP_OK ? 0 : NK_ERR_NOT_OK;
}

/* ----------------  /  ---------------- */

/*  VID +  06/01/01  0  */
static void find_endpoints(struct nikon_cam *c)
{
	struct libusb_config_descriptor *cfg = NULL;
	libusb_device *dev = libusb_get_device(c->h);
	bool found = false;

	c->iface = 0;
	c->ep_out = FALLBACK_EP_OUT;
	c->ep_in = FALLBACK_EP_IN;
	c->ep_int = FALLBACK_EP_INT;

	int r = libusb_get_active_config_descriptor(dev, &cfg);
	if (r != 0)
		r = libusb_get_config_descriptor(dev, 0, &cfg);
	if (r != 0 || !cfg) {
		blog(LOG_WARNING, "nikon: %d 0x%02X/0x%02X/0x%02X", r,
		     c->ep_out, c->ep_in, c->ep_int);
		return;
	}

	c->config_value = cfg->bConfigurationValue;

	for (int i = 0; i < cfg->bNumInterfaces && !found; i++) {
		const struct libusb_interface *itf = &cfg->interface[i];
		for (int a = 0; a < itf->num_altsetting && !found; a++) {
			const struct libusb_interface_descriptor *alt = &itf->altsetting[a];
			if (alt->bInterfaceClass != 0x06 || alt->bInterfaceSubClass != 0x01 ||
			    alt->bInterfaceProtocol != 0x01)
				continue;
			c->iface = alt->bInterfaceNumber;
			for (int e = 0; e < alt->bNumEndpoints; e++) {
				const struct libusb_endpoint_descriptor *ep = &alt->endpoint[e];
				const uint8_t type = ep->bmAttributes & LIBUSB_TRANSFER_TYPE_MASK;
				if (type == LIBUSB_TRANSFER_TYPE_BULK &&
				    (ep->bEndpointAddress & LIBUSB_ENDPOINT_DIR_MASK) == LIBUSB_ENDPOINT_OUT)
					c->ep_out = ep->bEndpointAddress;
				else if (type == LIBUSB_TRANSFER_TYPE_BULK)
					c->ep_in = ep->bEndpointAddress;
				else if (type == LIBUSB_TRANSFER_TYPE_INTERRUPT)
					c->ep_int = ep->bEndpointAddress;
			}
			found = true;
		}
	}
	libusb_free_config_descriptor(cfg);

	blog(LOG_INFO, "nikon: %s %d out=0x%02X in=0x%02X int=0x%02X",
	     found ? "PTP" : "06/01/01", c->iface, c->ep_out,
	     c->ep_in, c->ep_int);
}

/*  true  LiveViewStateChanged(OFF)
 * libusb  timeout=0 "English text""English text"
 *  0  */
static bool drain_events(struct nikon_cam *c)
{
	uint8_t buf[64];
	int xfer = 0;
	bool lv_off = false;

	for (int i = 0; i < 4; i++) {
		const int r = libusb_bulk_transfer(c->h, c->ep_int, buf, sizeof(buf), &xfer, 5);
		if (r != 0 || xfer < 12)
			break;
		if (get_u16le(buf + 4) == 4) { /* Event */
			const uint16_t code = get_u16le(buf + 6);
			const uint32_t param = xfer >= 16 ? get_u32le(buf + 12) : 0;
			if (code == PTP_EVENT_LV_STATE_CHANGED) {
				blog(LOG_WARNING, "nikon:  LiveViewStateChanged  %s", param ? "ON" : "OFF");
				if (param == 0)
					lv_off = true;
			} else {
				blog(LOG_INFO, "nikon:  0x%04X param=%u", (unsigned) code, (unsigned) param);
			}
		}
	}
	return lv_off;
}

/* ---------------- Live View  ---------------- */

/* StartLiveView + DeviceReady  Busy 2OK "English text"
 *  0 =  remote live view */
static int start_liveview(struct nikon_source *s, struct nikon_cam *c)
{
	uint16_t resp = 0;

	int r = ptp_simple(c, PTP_OP_StartLiveView, 0, 0, &resp, NULL);
	if (r != 0) {
		blog(LOG_WARNING, "nikon: StartLiveView  r=%d resp=0x%04X", r, (unsigned) resp);
		return r;
	}

	const uint64_t deadline = os_gettime_ns() + (uint64_t) DEVICE_READY_TIMEOUT_MS * 1000000ULL;
	while (!os_atomic_load_long(&s->shutting_down)) {
		r = ptp_simple(c, PTP_OP_DeviceReady, 0, 0, &resp, NULL);
		if (r == 0)
			return 0;
		if (r == NK_ERR_NOT_OK && resp == PTP_RESP_DEVICE_BUSY) {
			if (os_gettime_ns() >= deadline) {
				blog(LOG_WARNING, "nikon: DeviceReady  %d ms  Busy",
				     DEVICE_READY_TIMEOUT_MS);
				return NK_ERR_NOT_OK;
			}
			sleep_check(s, DEVICE_READY_POLL_MS);
			continue;
		}
		blog(LOG_WARNING, "nikon: DeviceReady  r=%d resp=0x%04X", r, (unsigned) resp);
		return r;
	}
	return LIBUSB_ERROR_INTERRUPTED;
}

/*  fd  libusb    LiveView
 * fd
 * fail_count >=2  SET_CONFIGURATION
 *  true =  Live Viewfalse =  */
static bool nikon_run_once(struct nikon_source *s, bool *perm_requested, int fail_count)
{
	struct nikon_cam c = {0};
	struct obs_android_usb_device devs[8];
	uint8_t *rx = NULL;
	uint8_t *bgra = NULL;
	size_t bgra_size = 0;
	tjhandle tj = NULL;
	bool lv_started = false;
	bool session_open = false;
	int usb_errs = 0;

	/* ---- 1.  ---- */
	if (!s->usb_device[0]) {
		set_status(s, "Nikon");
		return false;
	}
	const int ndev = obs_android_usb_enum_devices(devs, 8);
	if (ndev < 0) {
		set_status(s, "USB  App  obs_android_set_usb_host");
		return false;
	}
	bool found = false;
	bool has_perm = false;
	for (int i = 0; i < ndev; i++) {
		if (strcmp(devs[i].name, s->usb_device) == 0) {
			found = true;
			has_perm = devs[i].has_permission;
			break;
		}
	}
	if (!found) {
		set_status(s, " '%s'  USB （？）", s->usb_device);
		return false;
	}
	if (!has_perm) {
		set_status(s, " '%s' ", s->usb_device);
		/*  */
		if (!*perm_requested) {
			const int pr = obs_android_usb_request_permission(s->usb_device);
			blog(LOG_INFO, "nikon:  %d%s", pr,
			     pr == 1 ? "English text" : pr == 0 ? "English text" : "English text");
			*perm_requested = true;
		}
		return false;
	}
	*perm_requested = false;

	/* ---- 2.  fd libusb ---- */
	c.bridge_fd = obs_android_usb_open(s->usb_device);
	if (c.bridge_fd <= 0) {
		set_status(s, "fd=%d", c.bridge_fd);
		return false;
	}
	set_status(s, "USB/PTP");

	/* fd  Java  libusb
	 * NETLINK_KOBJECT_UEVENT   Android  SELinux  netlink
	 * socketlibusb_init  -1/LIBUSB_ERROR_IO
	 * NO_DEVICE_DISCOVERY  /dev/bus/usb wrap_sys_device  */
	const struct libusb_init_option opts[] = {{LIBUSB_OPTION_NO_DEVICE_DISCOVERY, {0}}};
	int r = libusb_init_context(&c.ctx, opts, 1);
	if (r != 0) {
		blog(LOG_ERROR, "nikon: libusb_init_context  %d", r);
		set_status(s, "libusb  %d", r);
		goto out;
	}
	r = libusb_wrap_sys_device(c.ctx, (intptr_t) c.bridge_fd, &c.h);
	if (r != 0 || !c.h) {
		blog(LOG_ERROR, "nikon: libusb_wrap_sys_device(fd=%d)  %d", c.bridge_fd, r);
		set_status(s, "USB fd %d", r);
		c.h = NULL;
		goto out;
	}
	find_endpoints(&c);

	/* GetDeviceStatusPIMA 0xA1/0x67
	 *  0x66 bulk  EP0
	 *  SET_CONFIGURATION  */
	{
		uint8_t st[4] = {0};
		int sr = libusb_control_transfer(c.h, 0xA1, 0x67, 0, 0, st, sizeof(st), 1000);
		if (sr < 0)
			sr = libusb_control_transfer(c.h, 0xA1, 0x66, 0, 0, st, sizeof(st), 1000);
		if (sr == 4)
			blog(LOG_INFO, "nikon: GetDeviceStatus code=0x%04X0x2001=OK 0x2019=Busy",
			     (unsigned) get_u16le(st + 2));
		else
			blog(LOG_WARNING, "nikon: GetDeviceStatus  r=%d"
					  "/", sr);
	}

	/*  >=2
	 *  a) SET_CONFIGURATION/data toggle/
	 *      -6(BUSY)Android usbfs
	 *  b) libusb_reset_device USBDEVFS_RESET USB
	 *        root  fd
	 *     Java
	 *     "English text" 001/002  001/003 */
	if (fail_count >= 2 && c.config_value > 0) {
		const int cr = libusb_set_configuration(c.h, c.config_value);
		blog(LOG_WARNING, "nikon:  %d  SET_CONFIGURATION(%d) r=%d", fail_count,
		     c.config_value, cr);
	}
	if (fail_count >= 3) {
		const int rr = libusb_reset_device(c.h);
		blog(LOG_WARNING, "nikon:  %d  USBDEVFS_RESET r=%d%s", fail_count, rr,
		     rr == 0 ? "English text" : "");
	}

	r = libusb_claim_interface(c.h, c.iface);
	if (r != 0) {
		blog(LOG_ERROR, "nikon: claim interface %d  %d", c.iface, r);
		set_status(s, "USB %d  UVC", r);
		goto out;
	}

	/* App  force-stop
	 *  idle  OpenSession  */
	c.tid = 0;
	usb_recover(&c, false);

	tj = tjInitDecompress();
	if (!tj) {
		blog(LOG_ERROR, "nikon: tjInitDecompress %s", tjGetErrorStr());
		set_status(s, "JPEG");
		goto out;
	}

	/* ---- 3. PTP  ---- */
	uint16_t resp = 0;
	uint32_t rparam = 0;
	/* OpenSession  0 1  5.1ptp_*
	 *  ++  0xFFFFFFFF 0 */
	c.tid = 0xFFFFFFFF;
	r = ptp_simple(&c, PTP_OP_OpenSession, 1, 1, &resp, &rparam);
	if (r == NK_ERR_NOT_OK && resp == PTP_RESP_SESSION_ALREADY_OPEN) {
		blog(LOG_INFO, "nikon:");
	} else if (r != 0) {
		blog(LOG_ERROR, "nikon: OpenSession  r=%d resp=0x%04X", r, (unsigned) resp);
		set_status(s, "OpenSession resp=0x%04X", (unsigned) resp);
		goto out;
	}
	session_open = true;

	/* LiveViewProhibitionCondition(0xD1A4)  == 0// */
	uint8_t propbuf[64];
	uint32_t plen = 0;
	r = ptp_data_in(&c, PTP_OP_GetDevicePropValue, 1, PTP_PROP_LV_PROHIBITION, propbuf, sizeof(propbuf), &plen,
			&resp, PTP_CMD_TIMEOUT_MS);
	if (r != 0) {
		blog(LOG_ERROR, "nikon: GetDevicePropValue(0xD1A4)  r=%d resp=0x%04X", r, (unsigned) resp);
		set_status(s, "LiveView resp=0x%04X", (unsigned) resp);
		goto out;
	}
	const uint32_t prohibit = plen >= 4 ? get_u32le(propbuf + 12) : 0xFFFFFFFF;
	if (prohibit != 0) {
		blog(LOG_WARNING, "nikon: LiveViewProhibitionCondition=0x%08Xbit8  / bit15  /"
				  "bit17  / bit28  Live View",
		     (unsigned) prohibit);
		set_status(s, "Live View 0x%08X///", (unsigned) prohibit);
		goto out;
	}

	/*  LiveView StartLiveView  */
	uint8_t v8 = (uint8_t) s->lv_size;
	r = ptp_data_out(&c, PTP_OP_SetDevicePropValue, PTP_PROP_LV_IMAGE_SIZE, &v8, 1, &resp);
	if (r != 0) {
		blog(LOG_WARNING, "nikon:  LiveViewImageSize=%d  r=%d resp=0x%04X", s->lv_size, r,
		     (unsigned) resp);
		set_status(s, "LiveView resp=0x%04X", (unsigned) resp);
		goto out;
	}
	v8 = (uint8_t) s->lv_quality;
	r = ptp_data_out(&c, PTP_OP_SetDevicePropValue, PTP_PROP_LV_COMPRESSION, &v8, 1, &resp);
	if (r != 0) {
		blog(LOG_WARNING, "nikon:  LiveViewImageCompression=%d  r=%d resp=0x%04X", s->lv_quality, r,
		     (unsigned) resp);
		set_status(s, "JPEG resp=0x%04X", (unsigned) resp);
		goto out;
	}

	/*  LiveViewObjectMaxSize  5 */
	uint32_t max_size = 0;
	{
		r = ptp_data_in(&c, PTP_OP_GetLiveViewCompressedSize, 0, 0, propbuf, sizeof(propbuf), &plen, &resp,
				PTP_CMD_TIMEOUT_MS);
		if (r != 0) {
			blog(LOG_ERROR, "nikon: GetLiveViewCompressedSize  r=%d resp=0x%04X", r, (unsigned) resp);
			set_status(s, "LiveView resp=0x%04X", (unsigned) resp);
			goto out;
		}
		max_size = plen >= 4 ? get_u32le(propbuf + 12) : 0;
	}
	if (max_size < LVO_HEADER_SIZE + 4096 || max_size > 64U * 1024U * 1024U) {
		blog(LOG_ERROR, "nikon: LiveViewObjectMaxSize=%u", (unsigned) max_size);
		set_status(s, "%u", (unsigned) max_size);
		goto out;
	}
	rx = bmalloc(max_size);
	blog(LOG_INFO, "nikon: LiveViewObject  %u", (unsigned) max_size);

	/* ---- 4.  Live View ---- */
	set_status(s, "Live View");
	r = start_liveview(s, &c);
	if (r != 0) {
		set_status(s, "StartLiveView");
		goto out;
	}
	lv_started = true;
	blog(LOG_INFO, "nikon:  remote live view %d %d", s->lv_size, s->lv_quality);

	/* ---- 5.  ---- */
	uint32_t last_len = 0;
	uint64_t last_hash = 0;
	uint32_t poll_count = 0;
	bool need_restart_lv = false;

	while (!os_atomic_load_long(&s->shutting_down)) {
		/*  5 ms 30
		 * LiveViewStateChanged(OFF) =  LV */
		if (++poll_count % 30 == 0 && drain_events(&c))
			need_restart_lv = true;

		if (need_restart_lv) {
			blog(LOG_INFO, "nikon:  StartLiveView");
			r = start_liveview(s, &c);
			if (r != 0) {
				if (++usb_errs > MAX_CONSEC_USB_ERR)
					break;
				usb_recover(&c, true);
			} else {
				usb_errs = 0;
				need_restart_lv = false;
			}
			continue;
		}

		uint32_t frame_payload = 0;
		r = ptp_data_in(&c, PTP_OP_GetLiveViewImageEx, 0, 0, rx, max_size, &frame_payload, &resp,
				PTP_DATA_TIMEOUT_MS);
		if (r == NK_ERR_NOT_OK) {
			if (resp == PTP_RESP_NOT_LIVEVIEW) {
				/*  remote LV  LV  StartLiveView */
				need_restart_lv = true;
				continue;
			}
			if (resp == PTP_RESP_INCOMPLETE_TRANSFER || resp == PTP_RESP_ACCESS_DENIED) {
				blog(LOG_INFO, "nikon: GetLiveViewImageEx resp=0x%04X", (unsigned) resp);
				sleep_check(s, 50);
				continue;
			}
			blog(LOG_WARNING, "nikon: GetLiveViewImageEx  resp=0x%04X",
			     (unsigned) resp);
			break;
		}
		if (r != 0) {
			blog(LOG_WARNING, "nikon: GetLiveViewImageEx USB/ %d %d", r, usb_errs + 1);
			usb_recover(&c, true);
			if (++usb_errs > MAX_CONSEC_USB_ERR) {
				blog(LOG_ERROR, "nikon:  USB  %d", MAX_CONSEC_USB_ERR);
				break;
			}
			continue;
		}
		usb_errs = 0;

		/* LiveViewObject rx  12  PTP  rx+12
		 *  get_u32be  0-1  00 02
		 *  8 = 1024 12 = JPEG JPEG  1024  */
		const uint8_t *obj = rx + 12;
		if (frame_payload < LVO_HEADER_SIZE + 2 || obj[0] != 0x00 || obj[1] != 0x02) {
			s->frames_dropped++;
			if (s->frames_dropped <= 5 || s->frames_dropped % 300 == 0)
				blog(LOG_WARNING, "nikon: LiveViewObject payload=%u=%02X %02X",
				     (unsigned) frame_payload, obj[0], obj[1]);
			continue;
		}
		const uint32_t jpeg_len = get_u32be(obj + LVO_OFF_JPEG_SIZE);
		if (jpeg_len == 0 || LVO_HEADER_SIZE + jpeg_len > frame_payload) {
			s->frames_dropped++;
			blog(LOG_WARNING, "nikon: JPEG  %u payload=%u", (unsigned) jpeg_len,
			     (unsigned) frame_payload);
			continue;
		}
		const uint8_t *jpeg = obj + LVO_HEADER_SIZE;

		/*  +  */
		uint64_t hash = 1469598103934665603ULL; /* FNV-1a */
		for (uint32_t i = 0; i < jpeg_len; i++)
			hash = (hash ^ jpeg[i]) * 1099511628211ULL;
		if (jpeg_len == last_len && hash == last_hash) {
			sleep_check(s, 10); /* ， */
			continue;
		}

		/* JPEG → BGRA */
		int jw = 0, jh = 0, jsub = 0, jcs = 0;
		if (tjDecompressHeader3(tj, jpeg, jpeg_len, &jw, &jh, &jsub, &jcs) != 0 || jw <= 0 || jh <= 0) {
			s->frames_dropped++;
			blog(LOG_WARNING, "nikon: JPEG %s", tjGetErrorStr());
			continue;
		}
		const size_t need = (size_t) jw * (size_t) jh * 4;
		if (need > bgra_size) {
			bfree(bgra);
			bgra = bmalloc(need);
			bgra_size = need;
		}
		if (tjDecompress2(tj, jpeg, jpeg_len, bgra, jw, jw * 4, jh, TJPF_BGRA, 0) != 0) {
			s->frames_dropped++;
			blog(LOG_WARNING, "nikon: JPEG %s", tjGetErrorStr());
			continue;
		}

		struct obs_source_frame out = {0};
		out.width = (uint32_t) jw;
		out.height = (uint32_t) jh;
		out.format = VIDEO_FORMAT_BGRA;
		out.data[0] = bgra;
		out.linesize[0] = (uint32_t) jw * 4;
		out.full_range = true;
		out.timestamp = os_gettime_ns();
		/*  uvc-input.c YUV  color_matrix / range
		 * BGRA  YUV v4l2-input.c:128 */
		video_format_get_parameters_for_format(VIDEO_CS_DEFAULT, VIDEO_RANGE_FULL, VIDEO_FORMAT_BGRA,
						       out.color_matrix, out.color_range_min, out.color_range_max);
		obs_source_output_video(s->source, &out);

		last_len = jpeg_len;
		last_hash = hash;
		s->frames_out++;
		s->cur_w = (uint32_t) jw;
		s->cur_h = (uint32_t) jh;

		if (s->frames_out == 1 || s->frames_out % 300 == 0)
			blog(LOG_INFO, "nikon:  %llu  %dx%dJPEG %u  %llu",
			     (unsigned long long) s->frames_out, jw, jh, (unsigned) jpeg_len,
			     (unsigned long long) s->frames_dropped);
		if (s->frames_out == 1 || s->frames_out % 150 == 0)
			set_status(s, "%dx%d %llu", jw, jh, (unsigned long long) s->frames_out);
	}

out:
	/* EndLiveView  CloseSession CloseSession
	 *  EndLiveView  */
	if (lv_started) {
		uint16_t eresp = 0;
		const int er = ptp_simple(&c, PTP_OP_EndLiveView, 0, 0, &eresp, NULL);
		if (er != 0)
			blog(LOG_INFO, "nikon: EndLiveView r=%d resp=0x%04XCloseSession", er,
			     (unsigned) eresp);
	}
	if (session_open) {
		uint16_t cresp = 0;
		ptp_simple(&c, PTP_OP_CloseSession, 0, 0, &cresp, NULL);
	}
	if (tj)
		tjDestroy(tj);
	if (c.h) {
		libusb_release_interface(c.h, c.iface);
		libusb_close(c.h);
	}
	if (c.ctx)
		libusb_exit(c.ctx);
	if (c.bridge_fd > 0)
		obs_android_usb_close(c.bridge_fd); /* fd  Java， */
	if (rx)
		bfree(rx);
	if (bgra)
		bfree(bgra);

	blog(LOG_INFO, "nikon:  %llu  %llu", (unsigned long long) s->frames_out,
	     (unsigned long long) s->frames_dropped);
	return lv_started;
}

static void *nikon_thread_main(void *arg)
{
	struct nikon_source *s = arg;
	uint64_t retry_ms = 0;
	bool perm_requested = false;
	int fail_count = 0;

	blog(LOG_INFO, "nikon: （ '%s'， %d， %d）", s->usb_device, s->lv_size,
	     s->lv_quality);

	while (!os_atomic_load_long(&s->shutting_down)) {
		const bool progress = nikon_run_once(s, &perm_requested, fail_count);
		if (os_atomic_load_long(&s->shutting_down))
			break;
		fail_count = progress ? 0 : fail_count + 1;
		/* camera2  */
		retry_ms = retry_ms ? (retry_ms * 2 > RETRY_BACKOFF_MAX_MS ? RETRY_BACKOFF_MAX_MS : retry_ms * 2)
				    : RETRY_BACKOFF_MIN_MS;
		char prev[sizeof(s->status)];
		pthread_mutex_lock(&s->mtx);
		snprintf(prev, sizeof(prev), "%s", s->status);
		pthread_mutex_unlock(&s->mtx);
		blog(LOG_INFO, "nikon: %llu ms %s", (unsigned long long) retry_ms, prev);
		sleep_check(s, (uint32_t) retry_ms);
	}

	blog(LOG_INFO, "nikon:");
	return NULL;
}

/* ----------------  ---------------- */

static void nikon_start_thread(struct nikon_source *s)
{
	if (os_atomic_load_long(&s->thread_started))
		return;
	os_atomic_set_long(&s->shutting_down, 0);
	if (pthread_create(&s->thread, NULL, nikon_thread_main, s) != 0) {
		blog(LOG_ERROR, "nikon:");
		return;
	}
	os_atomic_set_long(&s->thread_started, 1);
}

static void nikon_stop_thread(struct nikon_source *s)
{
	if (!os_atomic_load_long(&s->thread_started))
		return;
	os_atomic_set_long(&s->shutting_down, 1);
	/* join  PTP  2 s /  5 s deactivate/destroy
	 * UI  camera2-input.c "133 ms"
	 * // */
	pthread_join(s->thread, NULL);
	os_atomic_set_long(&s->thread_started, 0);
}

/* ----------------  ---------------- */

static const char *nikon_getname(void *unused)
{
	UNUSED_PARAMETER(unused);
	return "Nikon WebcamZ";
}

static void nikon_get_defaults(obs_data_t *settings)
{
	obs_data_set_default_string(settings, "usb_device", "");
	obs_data_set_default_int(settings, "lv_size", 3);   /* XGA 1024x768 */
	obs_data_set_default_int(settings, "lv_quality", 3);
}

static void nikon_settings_apply(struct nikon_source *s, obs_data_t *settings)
{
	const char *dev = obs_data_get_string(settings, "usb_device");
	snprintf(s->usb_device, sizeof(s->usb_device), "%s", dev ? dev : "");

	const long long size = obs_data_get_int(settings, "lv_size");
	s->lv_size = (size >= 1 && size <= 3) ? (int) size : 3;

	const long long q = obs_data_get_int(settings, "lv_quality");
	s->lv_quality = (q >= 0 && q <= 5) ? (int) q : 3;
}

static void *nikon_create(obs_data_t *settings, obs_source_t *source)
{
	struct nikon_source *s = bzalloc(sizeof(*s));
	s->source = source;
	/*  camera2-input.c PTHREAD_MUTEX_INITIALIZER  windows pthread  */
	pthread_mutex_init_value(&s->mtx);
	if (pthread_mutex_init(&s->mtx, NULL) != 0)
		blog(LOG_ERROR, "nikon:");
	nikon_settings_apply(s, settings);
	return s;
}

static void nikon_destroy(void *data)
{
	struct nikon_source *s = data;
	if (!s)
		return;
	nikon_stop_thread(s);
	pthread_mutex_destroy(&s->mtx);
	bfree(s);
}

static void nikon_activate(void *data)
{
	nikon_start_thread(data);
}

static void nikon_deactivate(void *data)
{
	nikon_stop_thread(data);
}

static void nikon_update(void *data, obs_data_t *settings)
{
	struct nikon_source *s = data;
	const char *dev = obs_data_get_string(settings, "usb_device");
	const long long size = obs_data_get_int(settings, "lv_size");
	const long long q = obs_data_get_int(settings, "lv_quality");

	/*  uvc-input.c "vs" */
	const bool changed = strcmp(dev ? dev : "", s->usb_device) != 0 || (int) size != s->lv_size ||
			     (int) q != s->lv_quality;
	if (!changed)
		return;

	nikon_stop_thread(s);
	nikon_settings_apply(s, settings);
	if (obs_source_active(s->source))
		nikon_start_thread(s);
}

/*  false  camera2  */
static bool on_request_permission(obs_properties_t *props, obs_property_t *property, void *data)
{
	UNUSED_PARAMETER(props);
	UNUSED_PARAMETER(property);
	struct nikon_source *s = data;

	if (!s || !s->usb_device[0]) {
		blog(LOG_INFO, "nikon:");
		return false;
	}
	const int r = obs_android_usb_request_permission(s->usb_device);
	blog(LOG_INFO, "nikon:  '%s' ， %d（%s）", s->usb_device, r,
	     r == 1 ? "English text"
	     : r == 0 ? "English text"
		      : "Activity");
	return false;
}

static obs_properties_t *nikon_properties(void *data)
{
	struct nikon_source *s = data;
	obs_properties_t *props = obs_properties_create();

	/*  uvc-input.c */
	obs_property_t *dev_list = obs_properties_add_list(props, "usb_device", "Nikon USB",
							   OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
	struct obs_android_usb_device devs[8];
	const int n = obs_android_usb_enum_devices(devs, 8);
	if (n < 0) {
		obs_property_list_add_string(dev_list, "USB  App  obs_android_set_usb_host",
					     "");
	} else if (n == 0) {
		obs_property_list_add_string(dev_list, "USB MTP",
					     "");
	} else {
		for (int i = 0; i < n; i++) {
			char text[OBS_ANDROID_USB_LABEL_LEN + OBS_ANDROID_USB_NAME_LEN + 16];
			snprintf(text, sizeof(text), "%s [%s]%s", devs[i].label, devs[i].name,
				 devs[i].has_permission ? "" : "English text");
			obs_property_list_add_string(dev_list, text, devs[i].name);
		}
		obs_property_list_add_string(dev_list, "English text", "");
	}

	obs_properties_add_button2(props, "request_perm", "USB", on_request_permission, s);

	obs_property_t *size_list = obs_properties_add_list(props, "lv_size", "Live View", OBS_COMBO_TYPE_LIST,
							    OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(size_list, "QVGA 320×240", 1);
	obs_property_list_add_int(size_list, "VGA 640×480", 2);
	obs_property_list_add_int(size_list, "XGA 1024768", 3);

	obs_properties_add_int_slider(props, "lv_quality", "JPEG 0  ~ 5", 0, 5, 1);

	if (s) {
		char state[512];
		pthread_mutex_lock(&s->mtx);
		snprintf(state, sizeof(state), "%s", s->status);
		pthread_mutex_unlock(&s->mtx);
		if (!state[0])
			snprintf(state, sizeof(state), "%llu",
				 (unsigned long long) s->frames_out);
		obs_properties_add_text(props, "cap_state", state, OBS_TEXT_INFO);
	}

	return props;
}

struct obs_source_info nikon_source_info = {
	.id = "nikon_webcam_input",
	.type = OBS_SOURCE_TYPE_INPUT,
	/*  obs_source_output_video  libobs  uvc-input.c */
	.output_flags = OBS_SOURCE_ASYNC_VIDEO | OBS_SOURCE_DO_NOT_DUPLICATE,
	.get_name = nikon_getname,
	.create = nikon_create,
	.destroy = nikon_destroy,
	.activate = nikon_activate,
	.deactivate = nikon_deactivate,
	.update = nikon_update,
	.get_defaults = nikon_get_defaults,
	.get_properties = nikon_properties,
	.icon_type = OBS_ICON_TYPE_CAMERA,
};

OBS_DECLARE_MODULE()

bool obs_module_load(void)
{
	const struct libusb_version *uv = libusb_get_version();

	/* obs_register_source  void blog
	 * android-capture "libobs" */
	obs_register_source(&nikon_source_info);

	const uint32_t flags = obs_get_source_output_flags("nikon_webcam_input");
	if (!flags) {
		blog(LOG_ERROR, "nikon-source: 'nikon_webcam_input' ， libobs ");
		return false;
	}

	blog(LOG_INFO, "nikon-source:  'nikon_webcam_input'（flags=0x%x / libusb %u.%u.%u.%u）",
	     (unsigned) flags, (unsigned) uv->major, (unsigned) uv->minor, (unsigned) uv->micro,
	     (unsigned) uv->nano);
	return true;
}
