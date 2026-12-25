// UVC USB Webcam / HDMI  UVC-over-libusb root
//
// libuvc libuvc  uvc_init(&ctx, NULL)
// libusb    Android libusb  NETLINK_KOBJECT_UEVENT
// socketSELinux  -1/LIBUSB_ERROR_IOnikon-source
// libusb_init_context(LIBUSB_OPTION_NO_DEVICE_DISCOVERY) +
// libusb_wrap_sys_device(fd)libuvc 0.0.7  uvc_init
// own_usb_ctx=0
//
// uvcvideo  /dev/videoNclaim
// LIBUSB_ERROR_BUSYCamera2  root  /dev/videoN
// claim  detach  ROM  USBDEVFS_DISCONNECT
// "+"set_auto_detach +  detach
//
// ** UVC payload **
// **payload **   0  payload  BMH EOF hex dump
// 12  0c 8e/0c 8d + JPEG
// /HLE  +
// BMH EOH/ payload EOF
// =  PTS  PTS  2^-32+ FID
// MJPEG  FFD8 FFD9
//
// bulk/ -1(IO)/-4(NO_DEVICE)
// vid:pidlabel
// clear_halt    reset_device
// GET probe  readback  SET+commit SET_INTERFACE
//
// UGREEN 95348 / MS2130  UVC
// N   = VideoControlEP0  probe/commit claim
// N+1 = VideoStreamingbulk IN MS2130  alt-setting
// probe/commit payload  UVC 1.0/1.1
// MJPEGturbojpeg YUYV VIDEO_FORMAT_YUY2NV12
//
// fd  nikon-source   Java  UsbManager fd  libobs
// Android USB obs-android.hfd  Java  close(fd)
// obs_android_usb_close()
//
// nikon-source   pthread activate
// deactivate/destroy shutting_down  + joinlibusb


#include <libusb-1.0/libusb.h>
#include <turbojpeg.h>

#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include <obs-module.h>
#include <util/platform.h>
#include <util/threading.h>

/* obs.h  #ifdef __ANDROID__  nikon-source  */
#include <obs-android.h>

/* ---------------- UVC  4.3.1.1 / A.9 ---------------- */

#define UVC_CC_VIDEO 0x0E
#define UVC_SC_VIDEOCONTROL 0x01
#define UVC_SC_VIDEOSTREAMING 0x02

/* class-specific CS_INTERFACE = 0x24 bDescriptorSubType */
#define VC_HEADER 0x01
#define VS_FORMAT_UNCOMPRESSED 0x04
#define VS_FRAME_UNCOMPRESSED 0x05
#define VS_FORMAT_MJPEG 0x06
#define VS_FRAME_MJPEG 0x07

/* probe/commit  */
#define UVC_SET_CUR 0x01
#define UVC_GET_CUR 0x81
#define UVC_GET_LEN 0x85
#define UVC_GET_DEF 0x87
#define UVC_VS_PROBE_CONTROL 0x01
#define UVC_VS_COMMIT_CONTROL 0x02

/* UVC payload  2-5byte0 = HLEbyte1 = BMH */
# define UVC_BMH_FID 0x01 /* Frame ID */
#define UVC_BMH_EOF 0x02 /* End of Frame */
# define UVC_BMH_ERR 0x40 /*  payload  payload  */
#define UVC_MAX_HLE 12

# define MAX_FRAME_BYTES (32U * 1024U * 1024U) /*  */
# define MAX_MODES 64                          /*  format  frame  */

/*  USB  +  nikon-source */
#define MAX_CONSEC_USB_ERR 5
#define RETRY_BACKOFF_MIN_MS 1000ULL
#define RETRY_BACKOFF_MAX_MS 8000ULL
/*  = IN  -1
 *  30s  1  1617 GET probe -1  */
#define DEAD_ROUND_LIMIT 5U
#define DEAD_ROUND_BACKOFF_MS 30000ULL

/* bulk / */
#define BULK_TIMEOUT_MS 1000
/* bulk  URB 64KB  16  =  1MB
 *  xHCI  URB /256KB8
 * FIFO  */
#define BULK_CHUNK_SIZE (64U * 1024U)
/*  bulk libuvc  8
 * Windows UVC 64KB  32 =  2MB FIFO
 * HDMI  xHCI 1080p60 YUYV 250MB/s
 * /64KB memcpy +
 *  720p  */
#define XFER_IN_FLIGHT 32
/* Linux uvcvideo  URB
 *  XFER_ERR_RATE_LIMIT  XFER_ERR_BAD_SECONDS  */
#define XFER_ERR_RATE_LIMIT 20U
#define XFER_ERR_BAD_SECONDS 5U
/* "English text"
 *   1080p60 YUYV
 * "English text""English text" */
#define FREEZE_WATCHDOG_NS 8000000000ULL
#define FREEZE_MAX_RETRY 3U
/*  payload PTS  PTS
 *  2^-32+ FID  EOF
 * payload  EOF "English text" = EOF  */
#define REJECT_RESYNC 64U
/*  =  */
#define BADFRAME_RESYNC 30U
/*  =  < sbuf_cap -  */
#define SBUF_HIGH_WATER (768U * 1024U)
/* MJPEG FFD9  */
#define FRAME_TAIL_SEARCH 512U
/*  hex dump  64  */
#define RESYNC_DUMP_AFTER 3

/*  = 1   1  bulk
 * clear_halt    reset_device   */
#define STALL_CLEAR_HALT 8U
#define STALL_RENEGOTIATE 16U
#define STALL_RESET_DEVICE 24U
#define STALL_TEARDOWN 32U

/*  format GUID  4  FourCC ASCIIUVC  A */
#define FOURCC_YUY2 0x32595559 /* "YUY2" */
#define FOURCC_NV12 0x3231564E /* "NV12" */

enum uvc_mode_kind {
	MODE_MJPEG = 0,
	MODE_YUYV,
	MODE_NV12,
};

/*  = format   frame  */
struct uvc_mode {
	enum uvc_mode_kind kind;
	uint8_t fmt_index;
	uint8_t frame_index;
	uint16_t w;
	uint16_t h;
	uint8_t bpp;
	uint32_t max_frame_size;
	uint32_t def_interval; /* 100 ns  */
	/* bFrameIntervalType==0  [min,max]  step */
	uint32_t min_iv;
	uint32_t max_iv;
	uint32_t step_iv;
	uint32_t intervals[16];
	int n_intervals;
};

struct uvc_source {
	obs_source_t *source;

	/* usb_device  UsbDevice.getDeviceName() /dev/bus/usb/002/002 */
	char usb_device[OBS_ANDROID_USB_NAME_LEN];
	int width;
	int height;
	int fps;
	int prefer_fmt;      /* enum uvc_mode_kind，-1 = （ MJPEG） */
	char fmt_setting[16]; /* video_format ， */
	char usb_id[16];      /*  "vid:pid"（label ）， */

	/*  nikon-source/camera2-input.cshutting_down  1  join */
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
	uint32_t cur_fps_x100; /*  ×100（） */
};

/*  */
struct uvc_dev {
	libusb_context *ctx;
	libusb_device_handle *h;
	int bridge_fd; /*  fd， obs_android_usb_close */

	int vc_iface;
	int vs_iface;
	int vs_alt; /* VS  altsetting（ SET_INTERFACE ） */
	uint8_t ep_in;
	uint16_t uvc_version;  /* bcdUVC， probe  */
	uint32_t probe_len;    /* 26（1.0）/ 34（1.1）/ 48（1.5），GET_LEN  */
	uint32_t payload_size; /* dwMaxPayloadTransferSize（0 = ，） */

	struct uvc_mode modes[MAX_MODES];
	int n_modes;
	int chosen; /* modes[] ，-1 =  */

	uint32_t quirks;           /*  uvc_quirks （0 = ） */
	int eff_fmt;               /* （； = s->prefer_fmt） */
	int eff_w, eff_h, eff_fps; /* /（） */

	uint32_t frame_interval; /* ，100 ns */
	uint32_t frame_buf_size; /* dwMaxVideoFrameSize （，） */
};

/* bulk  payload
 *  payload  0  EOF  payload/
 *  */
struct uvc_stream {
	uint8_t *sbuf; /* （，） */
	size_t sbuf_cap;
	size_t sbuf_len;
	size_t scan_off; /* ： */

	uint8_t hle; /* （，0 = ； = 12） */

	uint64_t sync_read;     /* （） */
	unsigned resync_streak; /* ， RESYNC_DUMP_AFTER  hex dump */
	unsigned rejected;      /* "English text"， REJECT_RESYNC  */
	unsigned bad_streak;    /* ， BADFRAME_RESYNC  */
	bool diag_dumped;       /*  dump， */
	uint64_t frames_done;   /* （）， */

	uint8_t *frame_buf; /* （ payload ） */
	size_t frame_cap;
	size_t frame_len;
	uint32_t frame_total; /* ；MJPEG = 0（） */
	bool assembling;
	uint8_t last_fid;
	uint32_t frame_pts; /*  PTS（ PTS ） */
	bool has_pts;

	uint64_t err_first_ns; /*  BMH ERR  ns（0 = ） */
	uint64_t err_count;    /*  BMH ERR  */

	uint64_t ll_err;       /* ： ns（0 = ） */
	uint64_t ll_highwater;
	uint64_t ll_badframe;
	uint64_t ll_overflow;
	uint64_t ll_resync;
};

/* ---------------- UVC / LSB first ---------------- */

static uint16_t get_u16le(const uint8_t *p)
{
	return (uint16_t) (p[0] | (p[1] << 8));
}

static uint32_t get_u32le(const uint8_t *p)
{
	return (uint32_t) p[0] | ((uint32_t) p[1] << 8) | ((uint32_t) p[2] << 16) | ((uint32_t) p[3] << 24);
}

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

static const char *mode_kind_name(enum uvc_mode_kind k)
{
	switch (k) {
	case MODE_MJPEG:
		return "MJPEG";
	case MODE_YUYV:
		return "YUYV";
	case MODE_NV12:
		return "NV12";
	default:
		return "?";
	}
}

/* MJPEG  0 */
static uint32_t raw_frame_bytes(const struct uvc_mode *m)
{
	if (m->kind == MODE_YUYV)
		return (uint32_t) m->w * (uint32_t) m->h * 2;
	if (m->kind == MODE_NV12)
		return (uint32_t) m->w * (uint32_t) m->h * 3 / 2;
	return 0;
}

static void set_status(struct uvc_source *s, const char *fmt, ...)
{
	va_list args;
	va_start(args, fmt);
	pthread_mutex_lock(&s->mtx);
	vsnprintf(s->status, sizeof(s->status), fmt, args);
	pthread_mutex_unlock(&s->mtx);
	va_end(args);
}

/*  deactivate/destroy  */
static void sleep_check(struct uvc_source *s, uint32_t ms)
{
	while (ms-- && !os_atomic_load_long(&s->shutting_down))
		os_sleep_ms(1);
}

/* ---------------- VS format/frame  modes[] ---------------- */

/* fps  100 ns  */
static uint32_t pick_interval(const struct uvc_mode *m, int fps)
{
	if (fps <= 0)
		return m->def_interval;

	const uint32_t want = 10000000U / (uint32_t) fps;

	if (m->n_intervals > 0) {
		uint32_t best = m->intervals[0];
		for (int i = 1; i < m->n_intervals; i++) {
			const uint32_t iv = m->intervals[i];
			const int64_t d_old = (int64_t) best - (int64_t) want;
			const int64_t d_new = (int64_t) iv - (int64_t) want;
			if (d_new * d_new < d_old * d_old)
				best = iv;
		}
		return best;
	}
	if (m->min_iv == 0 || m->max_iv == 0)
		return m->def_interval;

	uint32_t iv = want < m->min_iv ? m->min_iv : want > m->max_iv ? m->max_iv : want;
	if (m->step_iv)
		iv = m->min_iv + ((iv - m->min_iv) / m->step_iv) * m->step_iv;
	return iv;
}

/*  modes[]  frame false =  */
static bool add_mode(struct uvc_dev *d, enum uvc_mode_kind kind, uint8_t fmt_index, uint8_t bpp,
		     const uint8_t *f /* FRAME （ 3 ） */, size_t flen)
{
	if (d->n_modes >= MAX_MODES || flen < 26)
		return false;

	struct uvc_mode *m = &d->modes[d->n_modes];
	memset(m, 0, sizeof(*m));
	m->kind = kind;
	m->fmt_index = fmt_index;
	m->frame_index = f[3];
	m->bpp = bpp;
	m->w = get_u16le(f + 5);
	m->h = get_u16le(f + 7);
	m->max_frame_size = get_u32le(f + 17);
	m->def_interval = get_u32le(f + 21);
	m->min_iv = m->def_interval;
	m->max_iv = m->def_interval;
	m->step_iv = 0;

	const uint8_t itype = f[25];
	if (itype == 0) {
		/* dwMinFrameInterval/dwMaxFrameInterval/dwFrameIntervalStep */
		if (flen >= 38) {
			m->min_iv = get_u32le(f + 26);
			m->max_iv = get_u32le(f + 30);
			m->step_iv = get_u32le(f + 34);
		}
	} else {
		const int n = itype > 16 ? 16 : itype;
		for (int i = 0; i < n && 26 + 4 * (i + 1) <= (int) flen; i++)
			m->intervals[m->n_intervals++] = get_u32le(f + 26 + 4 * i);
	}

	if (m->w == 0 || m->h == 0)
		return true; /*  frame ， */
	d->n_modes++;
	return true;
}

/*  altsetting  extra  MJPEG / YUY2NV12 frame  modes[] */
static void parse_vs_extra(struct uvc_dev *d, const uint8_t *extra, int len)
{
	enum uvc_mode_kind cur_kind = MODE_MJPEG;
	uint8_t cur_fmt = 0;
	uint8_t cur_bpp = 0;
	bool cur_valid = false;
	int off = 0;

	while (off + 3 <= len) {
		const uint8_t dlen = extra[off];
		const uint8_t dtype = extra[off + 1];
		const uint8_t subtype = extra[off + 2];
		if (dlen < 3 || off + dlen > len)
			break;

		if (dtype == 0x24 /* CS_INTERFACE */) {
			switch (subtype) {
			case VS_FORMAT_MJPEG:
				cur_kind = MODE_MJPEG;
				cur_fmt = extra[off + 3];
				cur_bpp = 0;
				cur_valid = true;
				break;
			case VS_FORMAT_UNCOMPRESSED: {
				const uint32_t fourcc = get_u32le(extra + off + 5);
				cur_fmt = extra[off + 3];
				cur_bpp = extra[off + 21];
				cur_valid = true;
				if (fourcc == FOURCC_YUY2)
					cur_kind = MODE_YUYV;
				else if (fourcc == FOURCC_NV12)
					cur_kind = MODE_NV12;
				else
					cur_valid = false; /* UYVY/RGB ， */
				break;
			}
			case VS_FRAME_MJPEG:
			case VS_FRAME_UNCOMPRESSED:
				if (cur_valid &&
				    ((subtype == VS_FRAME_MJPEG) == (cur_kind == MODE_MJPEG)))
					add_mode(d, cur_kind, cur_fmt, cur_bpp, extra + off, dlen);
				break;
			default:
				break;
			}
		}
		off += dlen;
	}
}

/*  VC/VS bulk IN bcdUVC VS  */
static bool uvc_scan_device(struct uvc_dev *d)
{
	struct libusb_config_descriptor *cfg = NULL;
	libusb_device *dev = libusb_get_device(d->h);

	d->vc_iface = -1;
	d->vs_iface = -1;
	d->vs_alt = 0;
	d->ep_in = 0;
	d->uvc_version = 0x0100;
	d->n_modes = 0;

	int r = libusb_get_active_config_descriptor(dev, &cfg);
	if (r != 0)
		r = libusb_get_config_descriptor(dev, 0, &cfg);
	if (r != 0 || !cfg) {
		blog(LOG_ERROR, "uvc: %d", r);
		return false;
	}

	for (int i = 0; i < cfg->bNumInterfaces; i++) {
		const struct libusb_interface *itf = &cfg->interface[i];
		for (int a = 0; a < itf->num_altsetting; a++) {
			const struct libusb_interface_descriptor *alt = &itf->altsetting[a];
			if (alt->bInterfaceClass != UVC_CC_VIDEO)
				continue;

			if (alt->bInterfaceSubClass == UVC_SC_VIDEOCONTROL && d->vc_iface < 0) {
				d->vc_iface = alt->bInterfaceNumber;
				/* VC_HEADER  bcdUVC  probe  */
				const uint8_t *ex = alt->extra;
				if (alt->extra_length >= 5 && ex[1] == 0x24 && ex[2] == VC_HEADER)
					d->uvc_version = get_u16le(ex + 3);
				continue;
			}
			if (alt->bInterfaceSubClass != UVC_SC_VIDEOSTREAMING)
				continue;

			/*  bulk IN  altsettingMS2130
			 * alt-setting  */
			uint8_t bulk_in = 0;
			for (int e = 0; e < alt->bNumEndpoints; e++) {
				const struct libusb_endpoint_descriptor *ep = &alt->endpoint[e];
				const uint8_t type = ep->bmAttributes & LIBUSB_TRANSFER_TYPE_MASK;
				if (type == LIBUSB_TRANSFER_TYPE_BULK &&
				    (ep->bEndpointAddress & LIBUSB_ENDPOINT_DIR_MASK) == LIBUSB_ENDPOINT_IN)
					bulk_in = ep->bEndpointAddress;
			}
			if (!bulk_in) {
				blog(LOG_WARNING,
				     "uvc: VS  %d alt %d  bulk IN",
				     alt->bInterfaceNumber, alt->bAlternateSetting);
				continue;
			}

			if (d->vs_iface < 0) {
				d->vs_iface = alt->bInterfaceNumber;
				d->vs_alt = alt->bAlternateSetting;
				d->ep_in = bulk_in;
			}
			parse_vs_extra(d, alt->extra, alt->extra_length);
		}
	}
	libusb_free_config_descriptor(cfg);

	blog(LOG_INFO, "uvc: VC =%d VS =%d bulk-IN=0x%02X bcdUVC=0x%04X =%d", d->vc_iface,
	     d->vs_iface, d->ep_in, (unsigned) d->uvc_version, d->n_modes);

	if (d->vs_iface < 0 || d->ep_in == 0 || d->n_modes == 0) {
		blog(LOG_ERROR, "uvc:  UVC / UVC");
		return false;
	}

	for (int i = 0; i < d->n_modes; i++) {
		const struct uvc_mode *m = &d->modes[i];
		blog(LOG_INFO, "uvc:   [%d] %s fmt=%u frame=%u %ux%u =%u(100ns) =%d =%u", i,
		     mode_kind_name(m->kind), (unsigned) m->fmt_index, (unsigned) m->frame_index,
		     (unsigned) m->w, (unsigned) m->h, (unsigned) m->def_interval, m->n_intervals,
		     (unsigned) m->max_frame_size);
	}
	return true;
}

/* ---------------- vid:pid   ---------------- */

# define QUIRK_PREFER_YUYV 0x01 /* MJPEG/NV12  bug YUYV  */

struct uvc_quirk {
	uint16_t vid;
	uint16_t pid;
	uint32_t flags;
};

static const struct uvc_quirk uvc_quirks[] = {
	/* UGREEN 95348MS2130 MJPEG/NV12 Windows
	 * YUYV  16666660fps */
	{0x2b89, 0x5348, QUIRK_PREFER_YUYV},
};

static uint32_t quirks_for(const char *usb_id /* "2b89:5348" （label ） */)
{
	unsigned vid = 0, pid = 0;
	if (!usb_id || sscanf(usb_id, "%x:%x", &vid, &pid) != 2)
		return 0;
	for (size_t i = 0; i < sizeof(uvc_quirks) / sizeof(uvc_quirks[0]); i++)
		if (uvc_quirks[i].vid == vid && uvc_quirks[i].pid == pid)
			return uvc_quirks[i].flags;
	return 0;
}

/* ----------------  MJPEG 1080p   MJPEG   ---------------- */

static int mode_score(const struct uvc_dev *d, int idx, const struct uvc_source *s)
{
	const struct uvc_mode *m = &d->modes[idx];
	UNUSED_PARAMETER(s); /* （d->eff_*） */

	/*  +  */
	if (d->eff_fmt >= 0 && m->kind == (enum uvc_mode_kind) d->eff_fmt && m->w == d->eff_w &&
	    m->h == d->eff_h)
		return 100;
	/*  + 1080p */
	if (d->eff_fmt >= 0 && m->kind == (enum uvc_mode_kind) d->eff_fmt && m->w == 1920 && m->h == 1080)
		return 90;
	/* MJPEG 1080p */
	if (m->kind == MODE_MJPEG && m->w == 1920 && m->h == 1080)
		return 80;
	/*  */
	if (m->w == d->eff_w && m->h == d->eff_h)
		return 70;
	return -1; /*  */
}

static int choose_mode(struct uvc_dev *d, const struct uvc_source *s)
{
	int best = -1;
	int best_score = -1;
	uint32_t best_area = 0;

	for (int i = 0; i < d->n_modes; i++) {
		const struct uvc_mode *m = &d->modes[i];
		const int score = mode_score(d, i, s);
		if (score > best_score) {
			best_score = score;
			best = i;
			best_area = 0;
			continue;
		}
		/* MJPEG  */
		if (score == best_score || (best_score < 0)) {
			const uint32_t area = (uint32_t) m->w * (uint32_t) m->h;
			const int kind_rank = m->kind == MODE_MJPEG ? 1 : 0;
			const int best_rank = best >= 0 && d->modes[best].kind == MODE_MJPEG ? 1 : 0;
			if (best < 0 || kind_rank > best_rank || (kind_rank == best_rank && area > best_area)) {
				best = i;
				best_area = area;
			}
		}
	}

	/*  YUYV  YUYV
	 * MJPEG/NV12  MJPEG  */
	if (best >= 0 && (d->quirks & QUIRK_PREFER_YUYV) && d->modes[best].kind != MODE_YUYV) {
		const struct uvc_mode *bm = &d->modes[best];
		for (int i = 0; i < d->n_modes; i++) {
			const struct uvc_mode *m = &d->modes[i];
			if (m->kind == MODE_YUYV && m->w == bm->w && m->h == bm->h) {
				blog(LOG_WARNING,
				     "uvc:  YUYV MJPEG/NV12  YUYV  %s %ux%u",
				     mode_kind_name(bm->kind), (unsigned) bm->w, (unsigned) bm->h);
				best = i;
				break;
			}
		}
	}

	/* MS21301080p  fps MJPEG
	 *  MJPEG MJPEG  MJPEG
	 *
	 * QUIRK_PREFER_YUYV  MJPEG  MJPEG  */
	if (best >= 0 && d->modes[best].kind != MODE_MJPEG && !(d->quirks & QUIRK_PREFER_YUYV)) {
		const struct uvc_mode *bm = &d->modes[best];
		const uint32_t biv = pick_interval(bm, d->eff_fps);
		const uint32_t best_fps100 = biv ? (uint32_t) (1000000000ULL / biv) : 0;
		int mj = -1;
		uint32_t mj_fps100 = 0;
		for (int i = 0; i < d->n_modes; i++) {
			const struct uvc_mode *m = &d->modes[i];
			if (m->kind != MODE_MJPEG || m->w != bm->w || m->h != bm->h)
				continue;
			const uint32_t iv = pick_interval(m, d->eff_fps);
			const uint32_t f = iv ? (uint32_t) (1000000000ULL / iv) : 0;
			if (mj < 0 || f > mj_fps100) {
				mj = i;
				mj_fps100 = f;
			}
		}
		if (mj >= 0 && mj_fps100 > best_fps100) {
			blog(LOG_INFO,
			     "uvc:  MJPEG（ %ux%u：%s  ≈%.2f fps，MJPEG  ≈%.2f fps； video_format='%s'）",
			     (unsigned) bm->w, (unsigned) bm->h, mode_kind_name(bm->kind), best_fps100 / 100.0,
			     mj_fps100 / 100.0, s->fmt_setting);
			best = mj;
		}
	}
	return best;
}

/* ---------------- probe/commit UVC  4.3.1.1 ---------------- */

/* GET_LEN  probe  bcdUVC 1.0=26 / 1.1=34 / 1.5=48 */
static uint32_t probe_struct_len(struct uvc_dev *d)
{
	uint8_t l[2] = {0};
	const int r = libusb_control_transfer(d->h, 0xA1, UVC_GET_LEN, UVC_VS_PROBE_CONTROL << 8,
					      (uint16_t) d->vs_iface, l, sizeof(l), 1000);
	if (r == 2) {
		const uint32_t n = get_u16le(l);
		if (n >= 26 && n <= 48)
			return n;
	}
	return d->uvc_version >= 0x0150 ? 48 : d->uvc_version >= 0x0110 ? 34 : 26;
}

/*  probe  d /  / payload  */
static void probe_readback(struct uvc_dev *d, const uint8_t *p, uint32_t len)
{
	if (len >= 26) {
		d->frame_interval = get_u32le(p + 4);
		d->frame_buf_size = get_u32le(p + 22);
	}
	if (len >= 34)
		d->payload_size = get_u32le(p + 26);
}

/* probe  GET_DEF Windows UVC
 * bFormatIndex/bFrameIndex/dwFrameInterval   SET probe  GET probe
 *  3  200ms SET probe SET commit
 * GET_DEF  interval/maxframe/bmHint
 *  CBR
 * GET 3  readback  SET+commit
 * GET probe  -1 SET  OUT  GET
 *  0 = d->frame_interval/frame_buf_size/payload_size  */
static int negotiate_try(struct uvc_dev *d, struct uvc_source *s)
{
	uint8_t probe[48];
	uint8_t back[48];
	uint8_t hand[48];
	const struct uvc_mode *m = &d->modes[d->chosen];
	UNUSED_PARAMETER(s); /* （d->eff_*） */

	d->probe_len = probe_struct_len(d);
	d->payload_size = 0;
	memset(probe, 0, sizeof(probe));
	memset(back, 0, sizeof(back));

	/*  fps
	 *  YUYV  166666  30fps
	 *  60fps = "English text" */
	const uint32_t want_iv = pick_interval(m, d->eff_fps);
	if (d->eff_fps > 0 && want_iv != 10000000U / (uint32_t) d->eff_fps)
		blog(LOG_WARNING, "uvc:  %d fps %s %.2f fpsinterval %u  %u",
		     d->eff_fps, m->n_intervals > 0 ? "English text" : "English text",
		     10000000.0 / want_iv, 10000000U / (uint32_t) d->eff_fps, (unsigned) want_iv);

	/*  + GET_DEF bmHint bit0 =
	 * dwFrameInterval dwMaxVideoFrameSize
	 * 16384  4 MB */
	memset(hand, 0, sizeof(hand));
	put_u16le(hand, 0x0001);
	hand[2] = m->fmt_index;
	hand[3] = m->frame_index;
	put_u32le(hand + 4, want_iv);
	put_u32le(hand + 22, m->kind == MODE_MJPEG ? m->max_frame_size : raw_frame_bytes(m));

	int r = libusb_control_transfer(d->h, 0xA1, UVC_GET_DEF, UVC_VS_PROBE_CONTROL << 8,
					(uint16_t) d->vs_iface, probe, (uint16_t) d->probe_len, 1000);
	if (r == (int) d->probe_len) {
		char hex[48 * 3 + 1];
		for (uint32_t i = 0; i < d->probe_len; i++)
			snprintf(hex + i * 3, 4, "%02x ", probe[i]);
		blog(LOG_INFO, "uvc: GET_DEF probe %u %s", (unsigned) d->probe_len, hex);
		blog(LOG_INFO,
		     "uvc:  fmt=%u frame=%u interval=%u(%u fps) maxframe=%u payload=%u |"
		     "interval=%u maxframe=%u",
		     (unsigned) probe[2], (unsigned) probe[3], (unsigned) get_u32le(probe + 4),
		     get_u32le(probe + 4) ? 10000000U / get_u32le(probe + 4) : 0U,
		     (unsigned) get_u32le(probe + 22),
		     d->probe_len >= 34 ? (unsigned) get_u32le(probe + 26) : 0U,
		     (unsigned) get_u32le(hand + 4), (unsigned) get_u32le(hand + 22));
		/* bFormatIndex / bFrameIndex / dwFrameIntervalbmHint
		 *  Windows  */
		probe[2] = m->fmt_index;
		probe[3] = m->frame_index;
		put_u32le(probe + 4, want_iv);
	} else {
		blog(LOG_WARNING, "uvc: GET_DEF probe  r=%d", r);
		memcpy(probe, hand, sizeof(probe));
	}

	r = libusb_control_transfer(d->h, 0x21, UVC_SET_CUR, UVC_VS_PROBE_CONTROL << 8, (uint16_t) d->vs_iface,
					probe, (uint16_t) d->probe_len, 1000);
	if (r != (int) d->probe_len) {
		blog(LOG_ERROR, "uvc: SET probe  r=%d %u", r, (unsigned) d->probe_len);
		return r < 0 ? r : LIBUSB_ERROR_IO;
	}

	bool got = false;
	for (int t = 0; t < 3 && !got; t++) {
		if (t)
			os_sleep_ms(200);
		r = libusb_control_transfer(d->h, 0xA1, UVC_GET_CUR, UVC_VS_PROBE_CONTROL << 8,
					    (uint16_t) d->vs_iface, back, (uint16_t) d->probe_len, 1000);
		got = r == (int) d->probe_len;
		if (!got)
			blog(LOG_WARNING, "uvc: GET probe  %d/3  r=%d", t + 1, r);
	}

	if (got) {
		probe_readback(d, back, d->probe_len);
		/*  SET  probe commit */
		r = libusb_control_transfer(d->h, 0x21, UVC_SET_CUR, UVC_VS_PROBE_CONTROL << 8,
					    (uint16_t) d->vs_iface, back, (uint16_t) d->probe_len, 1000);
		if (r != (int) d->probe_len)
			blog(LOG_WARNING, "uvc:  SET probe  r=%d commit", r);
	} else {
		blog(LOG_WARNING, "uvc: GET probe 3    readback SET+commit");
		memcpy(back, probe, sizeof(back));
		d->frame_interval = want_iv;
		d->frame_buf_size = m->kind == MODE_MJPEG ? m->max_frame_size : raw_frame_bytes(m);
		r = libusb_control_transfer(d->h, 0x21, UVC_SET_CUR, UVC_VS_PROBE_CONTROL << 8,
					    (uint16_t) d->vs_iface, back, (uint16_t) d->probe_len, 1000);
		if (r != (int) d->probe_len)
			blog(LOG_WARNING, "uvc:  readback  SET  r=%d commit", r);
	}

	r = libusb_control_transfer(d->h, 0x21, UVC_SET_CUR, UVC_VS_COMMIT_CONTROL << 8, (uint16_t) d->vs_iface,
					back, (uint16_t) d->probe_len, 1000);
	if (r != (int) d->probe_len) {
		blog(LOG_ERROR, "uvc: SET commit  r=%d", r);
		return r < 0 ? r : LIBUSB_ERROR_IO;
	}

	if (d->frame_interval == 0)
		d->frame_interval = m->def_interval;

	blog(LOG_INFO,
	     "uvc:   %s %ux%u interval=%u(%u fps) maxframe=%u payload=%uprobe  %u bcdUVC=0x%04Xreadback %s",
	     mode_kind_name(m->kind), (unsigned) m->w, (unsigned) m->h, (unsigned) d->frame_interval,
	     d->frame_interval ? 10000000U / d->frame_interval : 0U, (unsigned) d->frame_buf_size,
	     (unsigned) d->payload_size, (unsigned) d->probe_len, (unsigned) d->uvc_version,
	     got ? "English text" : "English text");
	return 0;
}

/*  SET_INTERFACE alt0alt  VS
 *  VS  */
static int uvc_negotiate(struct uvc_dev *d, struct uvc_source *s)
{
	int r = negotiate_try(d, s);
	if (r == 0 || d->vs_iface < 0)
		return r;

	blog(LOG_WARNING, "uvc: %dSET_INTERFACE alt0alt%d", r, d->vs_alt);
	const int s0 = libusb_set_interface_alt_setting(d->h, d->vs_iface, 0);
	os_sleep_ms(100);
	const int s1 = libusb_set_interface_alt_setting(d->h, d->vs_iface, d->vs_alt);
	blog(LOG_WARNING, "uvc: SET_INTERFACE alt0 r=%d alt%d r=%d", s0, d->vs_alt, s1);
	return negotiate_try(d, s);
}

/* ----------------  ---------------- */

static const char *tj_subsamp_name(int s)
{
	switch (s) {
	case TJSAMP_444: return "444";
	case TJSAMP_422: return "422";
	case TJSAMP_420: return "420";
	case TJSAMP_GRAY: return "gray";
	case TJSAMP_440: return "440";
	case TJSAMP_411: return "411";
	default: return "?";
	}
}

static const char *tj_cs_name(int c)
{
	switch (c) {
	case TJCS_RGB: return "RGB";
	case TJCS_YCbCr: return "YCbCr";
	case TJCS_GRAY: return "GRAY";
	case TJCS_CMYK: return "CMYK";
	case TJCS_YCCK: return "YCCK";
	default: return "?";
	}
}

/*  64 / 30 =
 * bpp=4  BGRAB/G/R ;bpp=1  YUYV  Y64
 * NV12  Y  len  Y  UV  128  */
static bool frame_is_black(const uint8_t *buf, size_t len, int bpp)
{
	for (size_t p = 0; p < len; p += 64) {
		if (bpp == 4) {
			if (buf[p] >= 30 || (p + 1 < len && buf[p + 1] >= 30) || (p + 2 < len && buf[p + 2] >= 30))
				return false;
		} else if (buf[p] >= 30) {
			return false;
		}
	}
	return true;
}

static void push_frame_bgra(struct uvc_source *s, uint8_t *bgra, int w, int h)
{
	struct obs_source_frame out = {0};
	out.width = (uint32_t) w;
	out.height = (uint32_t) h;
	out.format = VIDEO_FORMAT_BGRA;
	out.data[0] = bgra;
	out.linesize[0] = (uint32_t) w * 4;
	out.full_range = true;
	out.timestamp = os_gettime_ns();
	/* YUV  color_matrix/range  v4l2-input.c:128 */
	video_format_get_parameters_for_format(VIDEO_CS_DEFAULT, VIDEO_RANGE_FULL, VIDEO_FORMAT_BGRA,
					       out.color_matrix, out.color_range_min, out.color_range_max);
	obs_source_output_video(s->source, &out);

	/* WSL  splash_raw.jpg
	 * libjpeg-turbo 2.1.5/3.1.0 Pillowffmpeg 7/8 B=G=R=7
	 * Android " +
	 * /" < 30 =  HDMI /
	 *  =  */
	if (s->frames_out < 3 || (s->frames_out + 1) % 300 == 0) {
		const int cw = w < 64 ? w : 64;
		const int ch = h < 64 ? h : 64;
		uint64_t sb = 0, sg = 0, sr = 0;
		for (int yy = 0; yy < ch; yy++) {
			const uint8_t *row =
				bgra + (size_t) (h / 2 - ch / 2 + yy) * (size_t) w * 4 + (size_t) (w / 2 - cw / 2) * 4;
			for (int xx = 0; xx < cw; xx++) {
				sb += row[xx * 4];
				sg += row[xx * 4 + 1];
				sr += row[xx * 4 + 2];
			}
		}
		const uint64_t n = (uint64_t) cw * (uint64_t) ch;
		uint64_t fb = 0, fg = 0, fr = 0;
		unsigned mb = 0, mg = 0, mr = 0;
		for (size_t p = 0; p < (size_t) w * (size_t) h; p++) {
			const uint8_t b = bgra[p * 4], g = bgra[p * 4 + 1], r = bgra[p * 4 + 2];
			fb += b;
			fg += g;
			fr += r;
			if (b > mb)
				mb = b;
			if (g > mg)
				mg = g;
			if (r > mr)
				mr = r;
		}
		const uint64_t fn = (uint64_t) w * (uint64_t) h;
		const bool black = mb < 30 && mg < 30 && mr < 30;
		blog(LOG_INFO,
		     "uvc:  #%llu  B=%llu G=%llu R=%llu |  B=%llu G=%llu R=%llu"
		     "B=%u G=%u R=%u%sshowing=%d active=%d",
		     (unsigned long long) (s->frames_out + 1), (unsigned long long) (sb / n),
		     (unsigned long long) (sg / n), (unsigned long long) (sr / n),
		     (unsigned long long) (fb / fn), (unsigned long long) (fg / fn),
		     (unsigned long long) (fr / fn), mb, mg, mr,
		     black ? "HDMI /" : "English text",
		     obs_source_showing(s->source) ? 1 : 0, obs_source_active(s->source) ? 1 : 0);
	}
}

static void push_frame_yuv(struct uvc_source *s, const struct uvc_mode *m, const uint8_t *buf, uint32_t len)
{
	struct obs_source_frame out = {0};
	out.width = m->w;
	out.height = m->h;
	out.timestamp = os_gettime_ns();

	if (m->kind == MODE_YUYV) {
		if (len < (uint32_t) m->w * (uint32_t) m->h * 2) {
			s->frames_dropped++;
			return;
		}
		out.format = VIDEO_FORMAT_YUY2;
		out.data[0] = (uint8_t *) buf;
		out.linesize[0] = (uint32_t) m->w * 2;
	} else { /* NV12 */
		if (len < (uint32_t) m->w * (uint32_t) m->h * 3 / 2) {
			s->frames_dropped++;
			return;
		}
		out.format = VIDEO_FORMAT_NV12;
		out.data[0] = (uint8_t *) buf;
		out.linesize[0] = m->w;
		out.data[1] = (uint8_t *) buf + (size_t) m->w * (size_t) m->h;
		out.linesize[1] = m->w;
	}
	/* UVC  limited range(16-235)  */
	out.full_range = false;
	video_format_get_parameters_for_format(VIDEO_CS_DEFAULT, VIDEO_RANGE_PARTIAL, out.format,
					       out.color_matrix, out.color_range_min, out.color_range_max);
	obs_source_output_video(s->source, &out);
}

/* ---------------- bulk  +  ---------------- */

static void sbuf_consume(struct uvc_stream *st, size_t n)
{
	if (n >= st->sbuf_len) {
		st->sbuf_len = 0;
		return;
	}
	memmove(st->sbuf, st->sbuf + n, st->sbuf_len - n);
	st->sbuf_len -= n;
}

/* UVC  2()+4(PTS)+6(SCR) 2/6/8/12 5
 *  JPEG  HLE=5 196  */
static bool hle_valid(uint8_t hle)
{
	return hle == 2 || hle == 6 || hle == 8 || hle == 12;
}

/*  1  IO  bulk
 *  ERR  7  */
static bool log_allow(uint64_t *slot)
{
	const uint64_t now = os_gettime_ns();
	if (now - *slot < 1000000000ULL)
		return false;
	*slot = now;
	return true;
}

/*  scan_off HLE
 * BMH bit7(EOH)=1bit4()=0 SIZE_MAX
 *  FID/PTS  1/1024
 *  PTS  2^-32 PTS
 *  EOF=0  ERR=00xA3  EOF0xCC  ERR
 *  */
static size_t scan_candidate(const struct uvc_stream *st)
{
	for (size_t i = st->scan_off; i + 2 <= st->sbuf_len; i++) {
		const uint8_t b0 = st->sbuf[i];
		const uint8_t b1 = st->sbuf[i + 1];
		if (!(st->hle ? b0 == st->hle : hle_valid(b0)) || (b1 & 0x90) != 0x80)
			continue;
		if (!st->hle && (b1 & (UVC_BMH_ERR | UVC_BMH_EOF)) != 0)
			continue;
		return i;
	}
	return SIZE_MAX;
}

/*  FRAME_TAIL_SEARCH  FFD9
 *  EOI  0 */
static size_t find_eoi_tail(const uint8_t *p, size_t len)
{
	const size_t start = len > FRAME_TAIL_SEARCH ? len - FRAME_TAIL_SEARCH : 0;
	for (size_t q = len - 1; q > start; q--) {
		if (p[q - 1] == 0xFF && p[q] == 0xD9)
			return q + 1;
	}
	return 0;
}

/*  dump 64  +  32  FF D8
 * "N"
 *  N */
static void dump_diag(struct uvc_stream *st)
{
	if (st->diag_dumped)
		return;
	st->diag_dumped = true;

	const size_t n = st->sbuf_len < 64 ? st->sbuf_len : 64;
	char line[64 * 3 + 1];
	line[0] = '\0'; /* n==0  loop ， blog("%s")  */
	for (size_t i = 0; i < n; i++)
		snprintf(line + i * 3, 4, "%02x ", st->sbuf[i]);
	blog(LOG_WARNING, "uvc:  %zu %s", n, line);

	const size_t fn = st->frame_len < 32 ? st->frame_len : 32;
	char fline[32 * 3 + 1];
	fline[0] = '\0';
	for (size_t i = 0; i < fn; i++)
		snprintf(fline + i * 3, 4, "%02x ", st->frame_buf[i]);
	blog(LOG_WARNING, "uvc:  %zu  %zu %s%s", st->frame_len, fn,
	     fline, fn >= 2 && st->frame_buf[0] == 0xFF && st->frame_buf[1] == 0xD8 ? "FFD8"
										  : "FFD8");
}

/*
 * HLE=8/BMH=0xA30xCC  5  */
static void stream_resync(struct uvc_stream *st, const char *why)
{
	st->resync_streak++;
	const bool relearn = st->resync_streak % 5 == 0;
	if (log_allow(&st->ll_resync))
		blog(LOG_WARNING, "uvc: %s %zu %s", why, st->frame_len,
		     relearn ? "5" : "");
	if (relearn)
		st->hle = 0;
	st->scan_off = 0;
	st->assembling = false;
	st->frame_len = 0;
	st->has_pts = false;
	st->rejected = 0;
	if (st->resync_streak == RESYNC_DUMP_AFTER)
		dump_diag(st);
}

/* / = 12
 *  st = {0}  hle = 0  */
static void stream_reset_parse(struct uvc_stream *st)
{
	st->sbuf_len = 0;
	st->scan_off = 0;
	st->sync_read = 0;
	st->assembling = false;
	st->frame_len = 0;
	st->has_pts = false;
	st->rejected = 0;
	st->bad_streak = 0;
}

/* BMH ERR  Linux uvcvideo drain
 *  SET_INTERFACE/ MS2130  alt
 *  1617  IN  -1
 *  10  reset_device
 *  true =  break  */
static bool handle_err_header(struct uvc_source *s, struct uvc_stream *st)
{
	st->err_count++;
	const uint64_t now = os_gettime_ns();
	if (!st->err_first_ns)
		st->err_first_ns = now;
	const uint64_t dur = now - st->err_first_ns;

	if (log_allow(&st->ll_err))
		blog(LOG_WARNING,
		     "uvc: BMH ERR %llu  %.1f",
		     (unsigned long long) st->err_count, dur / 1e9);

	if (dur >= 10000000000ULL) {
		blog(LOG_ERROR, "uvc: BMH ERR  10");
		set_status(s, "BMH ERR");
		return true;
	}
	return false;
}

/* ----------------  fd  detach    bulk  ---------------- */

/*  bulk XFER_IN_FLIGHT
 *  libusb_handle_events_timeout()
 * / */
struct uvc_xfer_pipe {
	struct libusb_transfer *done[XFER_IN_FLIGHT];
	int done_head;
	int done_tail;
	struct libusb_transfer *err[XFER_IN_FLIGHT]; /*  COMPLETED （ x->status） */
	int err_head;
	int err_tail;
	int error; /* ：NO_DEVICE （），0 =  */

	/* Linux uvcvideo  +  */
	uint64_t win_start_ns;   /*  1  */
	unsigned win_errs;       /*  */
	unsigned bad_seconds;    /*  */
	uint64_t total_resub;    /*  */
	uint64_t err_kind[8];    /*  LIBUSB_TRANSFER_* （1=IO 2=TO 4=STALL 6=OVF） */
};

static void LIBUSB_CALL uvc_bulk_cb(struct libusb_transfer *x)
{
	struct uvc_xfer_pipe *p = x->user_data;
	if (x->status == LIBUSB_TRANSFER_COMPLETED) {
		/*  */
		p->done[p->done_tail++ % XFER_IN_FLIGHT] = x;
	} else if (x->status == LIBUSB_TRANSFER_NO_DEVICE) {
		if (!p->error)
			p->error = x->status; /* ： */
	} else if (x->status != LIBUSB_TRANSFER_CANCELLED) {
		/* IO/STALL/OVERFLOW/TIMED_OUT
		 *  xHCI
		 *  */
		p->err[p->err_tail++ % XFER_IN_FLIGHT] = x;
	}
}

static bool uvc_run_once(struct uvc_source *s, bool *perm_requested)
{
	struct uvc_dev d = {0};
	struct uvc_stream st = {0};
	struct obs_android_usb_device devs[8];
	uint8_t *bgra = NULL;
	size_t bgra_size = 0;
	tjhandle tj = NULL;
	bool streaming = false;
	bool progress = false;
	struct uvc_xfer_pipe pipe = {0};
	struct libusb_transfer *xfers[XFER_IN_FLIGHT] = {0};
	d.chosen = -1;

	/* ---- 1.  /  ---- */
	if (!s->usb_device[0]) {
		set_status(s, "USB");
		return false;
	}
	const int ndev = obs_android_usb_enum_devices(devs, 8);
	if (ndev < 0) {
		set_status(s, "USB  App  obs_android_set_usb_host");
		return false;
	}

	/*  vid:pidlabel  "2b89:5348"
	 *   */
	int sel = -1;
	for (int i = 0; i < ndev; i++) {
		if (strcmp(devs[i].name, s->usb_device) == 0) {
			sel = i;
			break;
		}
	}
	if (sel < 0 && s->usb_id[0]) {
		for (int i = 0; i < ndev; i++) {
			if (strncmp(devs[i].label, s->usb_id, strlen(s->usb_id)) == 0) {
				blog(LOG_INFO, "uvc:  '%s'%s'%s'",
				     s->usb_device, s->usb_id, devs[i].name);
				sel = i;
				break;
			}
		}
	}
	if (sel < 0) {
		set_status(s, " '%s'  USB （？）", s->usb_device);
		return false;
	}
	/*  vid:pidlabel  token */
	{
		const char *sp = strchr(devs[sel].label, ' ');
		const size_t idlen = sp ? (size_t) (sp - devs[sel].label) : strlen(devs[sel].label);
		if (idlen > 0 && idlen < sizeof(s->usb_id))
			snprintf(s->usb_id, sizeof(s->usb_id), "%.*s", (int) idlen, devs[sel].label);
	}
	const char *open_name = devs[sel].name;

	/* "English text"MJPEG 1080p60
	 *  YUYV 720p60 1080p60 YUYV
	 * 250MB/s  */
	d.quirks = quirks_for(s->usb_id);
	d.eff_fmt = s->prefer_fmt;
	d.eff_w = s->width;
	d.eff_h = s->height;
	d.eff_fps = s->fps;
	if ((d.quirks & QUIRK_PREFER_YUYV) && s->prefer_fmt == MODE_MJPEG && s->width == 1920 &&
	    s->height == 1080 && s->fps == 60) {
		d.eff_fmt = MODE_YUYV;
		d.eff_w = 1280;
		d.eff_h = 720;
		d.eff_fps = 60;
		blog(LOG_WARNING,
		     "uvc:  %s YUYV  YUYV %dx%d@%d",
		     s->usb_id, d.eff_w, d.eff_h, d.eff_fps);
	}
	if (!devs[sel].has_permission) {
		set_status(s, " '%s' ", open_name);
		if (!*perm_requested) {
			const int pr = obs_android_usb_request_permission(open_name);
			blog(LOG_INFO, "uvc:  %d%s", pr,
			     pr == 1 ? "English text" : pr == 0 ? "English text" : "English text");
			*perm_requested = true;
		}
		return false;
	}
	*perm_requested = false;

	/* ---- 2.  fd libusbnikon-source  ---- */
	d.bridge_fd = obs_android_usb_open(open_name);
	if (d.bridge_fd <= 0) {
		set_status(s, "fd=%d", d.bridge_fd);
		return false;
	}
	set_status(s, "USB/UVC");

	/*  NETLINK_KOBJECT_UEVENT socketAndroid  SELinux
	 * libusb_init  -1 libuvc  */
	const struct libusb_init_option opts[] = {{LIBUSB_OPTION_NO_DEVICE_DISCOVERY, {0}}};
	int r = libusb_init_context(&d.ctx, opts, 1);
	if (r != 0) {
		blog(LOG_ERROR, "uvc: libusb_init_context  %d", r);
		set_status(s, "libusb  %d", r);
		goto out;
	}
	r = libusb_wrap_sys_device(d.ctx, (intptr_t) d.bridge_fd, &d.h);
	if (r != 0 || !d.h) {
		blog(LOG_ERROR, "uvc: libusb_wrap_sys_device(fd=%d)  %d", d.bridge_fd, r);
		set_status(s, "USB fd %d", r);
		d.h = NULL;
		goto out;
	}
	{
		/* max_packet=1024  SS libusb  */
		libusb_device *ld = libusb_get_device(d.h);
		const int sp = ld ? libusb_get_device_speed(ld) : -1;
		blog(LOG_INFO, "uvc:  speed=%d%s", sp,
		     sp == LIBUSB_SPEED_SUPER	     ? "SuperSpeed 5Gbps"
		     : sp == LIBUSB_SPEED_SUPER_PLUS ? "SuperSpeed+ 10Gbps"
		     : sp == LIBUSB_SPEED_HIGH	     ? "HighSpeed 480Mbps SS"
		     : sp == LIBUSB_SPEED_FULL	     ? "FullSpeed 12Mbps"
		     : sp == LIBUSB_SPEED_LOW	     ? "LowSpeed 1.5Mbps"
						     : "English text");
	}

	/* ---- 3.  +  ---- */
	if (!uvc_scan_device(&d)) {
		set_status(s, "UVC  bulk");
		goto out;
	}
	d.chosen = choose_mode(&d, s);
	if (d.chosen < 0) {
		set_status(s, "English text");
		goto out;
	}
	{
		const struct uvc_mode *m = &d.modes[d.chosen];
		blog(LOG_INFO,
		     "uvc:  %s fmt=%u frame=%u %ux%u（：video_format='%s' %dx%d@%d，kind=%d）",
		     mode_kind_name(m->kind), (unsigned) m->fmt_index, (unsigned) m->frame_index,
		     (unsigned) m->w, (unsigned) m->h, s->fmt_setting, s->width, s->height, s->fps,
		     s->prefer_fmt);
	}

	/* ---- 4. detach  uvcvideo  claim VS  ----
	 *  uvcvideo/dev/videoN detach  claim  -6(BUSY)
	 *  ROM  USBDEVFS_DISCONNECT"+" */
	r = libusb_set_auto_detach_kernel_driver(d.h, 1);
	blog(LOG_INFO, "uvc: set_auto_detach_kernel_driver r=%d%s", r,
	     r == 0 ? "" : "/claim  libusb");
	if (d.vc_iface >= 0) {
		const int kd = libusb_kernel_driver_active(d.h, d.vc_iface);
		const int dr = libusb_detach_kernel_driver(d.h, d.vc_iface);
		blog(LOG_INFO, "uvc: VC  %d =%d detach r=%d", d.vc_iface, kd, dr);
	}
	{
		const int kd = libusb_kernel_driver_active(d.h, d.vs_iface);
		const int dr = libusb_detach_kernel_driver(d.h, d.vs_iface);
		blog(LOG_INFO, "uvc: VS  %d =%d detach r=%d", d.vs_iface, kd, dr);
	}

	r = libusb_claim_interface(d.h, d.vs_iface);
	if (r != 0) {
		blog(LOG_ERROR, "uvc: claim VS  %d  %d-6=BUSY uvcvideo"
				"-5=NOT_FOUND",
		     d.vs_iface, r);
		set_status(s, "USB %d  uvcvideo", r);
		goto out;
	}
	progress = true; /*  claim （ detach ） */

	/* ---- 4.5  SET_INTERFACE ERR
	 * Windows UVC  alt
	 *  GET_INTERFACE  alt SET  */
	{
		uint8_t cur_alt = 0xFF;
		const int gr = libusb_control_transfer(d.h, 0x81, LIBUSB_REQUEST_GET_INTERFACE, 0,
						       (uint16_t) d.vs_iface, &cur_alt, 1, 1000);
		blog(LOG_INFO, "uvc: GET_INTERFACE r=%d  alt=%u alt=%d", gr,
		     gr == 1 ? (unsigned) cur_alt : 0xFFU, d.vs_alt);
		const int si = libusb_set_interface_alt_setting(d.h, d.vs_iface, d.vs_alt);
		blog(LOG_INFO, "uvc:  SET_INTERFACE alt%d r=%d", d.vs_alt, si);
	}

	/* ---- 5. probe/commit  ---- */
	r = uvc_negotiate(&d, s);
	if (r == LIBUSB_ERROR_IO) {
		/* GET probe  -1 = IN OUT/
		 *  USBDEVFS_RESET ROM
		 * "English text" reset  */
		const int rr = libusb_reset_device(d.h);
		blog(LOG_WARNING, "uvc:  GET -1IN reset_device r=%d", rr);
		/* reset  uvcvideo  detach + claim claim
		 * reset  -6/BUSY */
		if (d.vc_iface >= 0)
			libusb_detach_kernel_driver(d.h, d.vc_iface);
		libusb_detach_kernel_driver(d.h, d.vs_iface);
		const int cr = libusb_claim_interface(d.h, d.vs_iface);
		if (cr != 0)
			blog(LOG_WARNING, "uvc: reset  claim VS  r=%d-6= claim", cr);
		r = uvc_negotiate(&d, s);
		blog(LOG_WARNING, "uvc: reset  %d", r);
	}
	if (r != 0) {
		set_status(s, "UVC %d", r);
		goto out;
	}

	/* ---- 6.  ---- */
	const struct uvc_mode *mode = &d.modes[d.chosen];
	size_t frame_cap;
	if (mode->kind == MODE_MJPEG) {
		/*  16384"/  / 1MB" */
		frame_cap = d.frame_buf_size;
		if (frame_cap < mode->max_frame_size)
			frame_cap = mode->max_frame_size;
		if (frame_cap < 1024 * 1024)
			frame_cap = 1024 * 1024;
		if (frame_cap > MAX_FRAME_BYTES)
			frame_cap = MAX_FRAME_BYTES;
	} else {
		frame_cap = raw_frame_bytes(mode); /*  */
	}
	st.frame_cap = frame_cap;
	st.frame_total = raw_frame_bytes(mode); /* MJPEG = 0 */
	st.frame_buf = bmalloc(st.frame_cap);

	st.sbuf_cap = SBUF_HIGH_WATER + BULK_CHUNK_SIZE + 64; /*  */
	st.sbuf = bmalloc(st.sbuf_cap);

	if (!st.frame_buf || !st.sbuf) {
		blog(LOG_ERROR, "uvc:  %zu /  %zu", st.frame_cap, st.sbuf_cap);
		set_status(s, "English text");
		goto out;
	}

	if (mode->kind == MODE_MJPEG) {
		tj = tjInitDecompress();
		if (!tj) {
			blog(LOG_ERROR, "uvc: tjInitDecompress %s", tjGetErrorStr());
			set_status(s, "JPEG");
			goto out;
		}
	}

	/* ---- 6.5 XFER_IN_FLIGHT  256KB
	 *  */
	for (int i = 0; i < XFER_IN_FLIGHT; i++) {
		xfers[i] = libusb_alloc_transfer(0);
		uint8_t *buf = xfers[i] ? bmalloc(BULK_CHUNK_SIZE) : NULL;
		if (!xfers[i] || !buf) {
			blog(LOG_ERROR, "uvc:  bulk  %d/%d", i, XFER_IN_FLIGHT);
			set_status(s, "USB");
			bfree(buf);
			if (xfers[i])
				libusb_free_transfer(xfers[i]);
			xfers[i] = NULL;
			goto out;
		}
		libusb_fill_bulk_transfer(xfers[i], d.h, d.ep_in, buf, BULK_CHUNK_SIZE, uvc_bulk_cb, &pipe,
					  0 /* ：， */);
		const int sr = libusb_submit_transfer(xfers[i]);
		if (sr != 0) {
			blog(LOG_ERROR, "uvc:  bulk  %d/%d  %d", i, XFER_IN_FLIGHT, sr);
			set_status(s, "USB %d", sr);
			goto out;
		}
	}

	streaming = true;
	set_status(s, "%s %ux%u", mode_kind_name(mode->kind), (unsigned) mode->w, (unsigned) mode->h);
	blog(LOG_INFO, "uvc:  bulk  0x%02X%d  %uKB  %zu", d.ep_in,
	     XFER_IN_FLIGHT, (unsigned) (BULK_CHUNK_SIZE / 1024), st.frame_cap);

	/* ---- 7. bulk      payload  ---- */
	uint64_t fps_window_start = os_gettime_ns();
	uint64_t fps_window_frames = 0;
	unsigned stall_reads = 0; /* （1  ≈ 1  bulk ） */
	bool first_read_logged = false;
	bool abort_stream = false;    /* BMH ERR  10 ：， */
	uint64_t last_frame_ns = 0;   /* （，0 = ） */
	unsigned freeze_retries = 0;  /*  */
	uint64_t black_win_start = 0; /* ：（0 = ） */
	unsigned black_checked = 0;   /*  */
	unsigned black_frames = 0;    /*  */
	bool yuyv_fallback_done = false; /* （"English text"） */

	while (!os_atomic_load_long(&s->shutting_down)) {
		/* -4/NO_DEVICE
		 *  */
		if (pipe.error) {
			blog(LOG_ERROR, "uvc: bulk  %d  %s", pipe.error,
			     pipe.error == LIBUSB_TRANSFER_NO_DEVICE ? "English text" : "IN");
			set_status(s, "English text");
			break;
		}

		/* Linux uvcvideo STALL  clear_halt
		 * / */
		while (pipe.err_head < pipe.err_tail) {
			struct libusb_transfer *e = pipe.err[pipe.err_head++ % XFER_IN_FLIGHT];
			const int es = e->status;
			if (es >= 0 && es < 8)
				pipe.err_kind[es]++;
			pipe.win_errs++;
			pipe.total_resub++;
			if (es == LIBUSB_TRANSFER_STALL)
				libusb_clear_halt(d.h, d.ep_in);
			const int rr = libusb_submit_transfer(e);
			if (rr != 0) {
				blog(LOG_ERROR, "uvc:  %d %d", rr, es);
				pipe.error = es > 0 ? es : LIBUSB_TRANSFER_ERROR;
				break;
			}
		}
		if (pipe.error)
			continue; /*  */
		if (pipe.err_head == pipe.err_tail)
			pipe.err_head = pipe.err_tail = 0; /* ， */

		/*  1  1/s
		 *  XFER_ERR_BAD_SECONDS  XFER_ERR_RATE_LIMIT  */
		{
			const uint64_t now_ns = os_gettime_ns();
			if (now_ns - pipe.win_start_ns >= 1000000000ULL) {
				if (pipe.win_errs > XFER_ERR_RATE_LIMIT) {
					pipe.bad_seconds++;
					if (pipe.bad_seconds >= XFER_ERR_BAD_SECONDS) {
						blog(LOG_ERROR,
						     "uvc:  %u  %u  > %u",
						     pipe.bad_seconds, pipe.win_errs, XFER_ERR_RATE_LIMIT);
						pipe.error = LIBUSB_TRANSFER_ERROR;
						continue;
					}
				} else {
					pipe.bad_seconds = 0;
				}
				if (pipe.win_errs > 0)
					blog(LOG_WARNING,
					     "uvc:  %u /IO=%llu TO=%llu STALL=%llu OVF=%llu %llu",
					     pipe.win_errs, (unsigned long long) pipe.err_kind[1],
					     (unsigned long long) pipe.err_kind[2],
					     (unsigned long long) pipe.err_kind[4],
					     (unsigned long long) pipe.err_kind[6],
					     (unsigned long long) pipe.total_resub);
				pipe.win_errs = 0;
				pipe.win_start_ns = now_ns;
			}
		}

		/*  FREEZE_WATCHDOG_NS
		 *   FREEZE_MAX_RETRY
		 * 1080p60 YUYV "English text""English text" */
		{
			const uint64_t fn = os_gettime_ns();
			if (!last_frame_ns) {
				last_frame_ns = fn; /* ： */
			} else if (fn - last_frame_ns >= FREEZE_WATCHDOG_NS) {
				if (freeze_retries >= FREEZE_MAX_RETRY) {
					blog(LOG_ERROR, "uvc:  %u",
					     FREEZE_MAX_RETRY);
					break;
				}
				freeze_retries++;
				blog(LOG_WARNING, "uvc: %u  %u/%u",
				     (unsigned) (FREEZE_WATCHDOG_NS / 1000000000ULL), freeze_retries,
				     FREEZE_MAX_RETRY);
				const int nr = uvc_negotiate(&d, s);
				blog(LOG_WARNING, "uvc:  %d", nr);
				stream_reset_parse(&st);
				last_frame_ns = fn; /*  */
			}
		}

		/*  1
		 * handle_events_timeout  */
		struct libusb_transfer *x = NULL;
		if (pipe.done_head < pipe.done_tail) {
			x = pipe.done[pipe.done_head++ % XFER_IN_FLIGHT];
		} else {
			pipe.done_head = pipe.done_tail = 0; /* ， */
			struct timeval tv = {BULK_TIMEOUT_MS / 1000, (BULK_TIMEOUT_MS % 1000) * 1000};
			libusb_handle_events_timeout(d.ctx, &tv);
			if (pipe.done_head < pipe.done_tail)
				continue; /* ， */
			/* 1  = /clear_halt
			 * reset_device   */
			if (++stall_reads == STALL_CLEAR_HALT) {
				blog(LOG_WARNING, "uvc:  %u clear_halt", (unsigned) STALL_CLEAR_HALT);
				libusb_clear_halt(d.h, d.ep_in);
			} else if (stall_reads == STALL_RENEGOTIATE) {
				blog(LOG_WARNING, "uvc:  %u", (unsigned) STALL_RENEGOTIATE);
				const int nr = uvc_negotiate(&d, s);
				blog(LOG_WARNING, "uvc:  %d", nr);
				stream_reset_parse(&st);
			} else if (stall_reads == STALL_RESET_DEVICE) {
				const int rr = libusb_reset_device(d.h);
				blog(LOG_WARNING, "uvc:  %u reset_device r=%d", (unsigned) STALL_RESET_DEVICE,
				     rr);
			} else if (stall_reads >= STALL_TEARDOWN) {
				blog(LOG_ERROR, "uvc:  %u  fd",
				     (unsigned) STALL_TEARDOWN);
				break;
			}
			continue;
		}

		if (!first_read_logged) {
			/*  = /"English text"
			 *  =  =  */
			first_read_logged = true;
			blog(LOG_INFO, "uvc:  actual=%d%d", x->actual_length,
			     XFER_IN_FLIGHT);
		}
		stall_reads = 0;

		/*  len  cap -
		 * FIFO  */
		const int got = x->actual_length;
		if (got > 0) {
			if (st.sbuf_len + (size_t) got > st.sbuf_cap) {
				blog(LOG_WARNING, "uvc: %zu + %d > %zu", st.sbuf_len,
				     got, st.sbuf_cap);
				sbuf_consume(&st, st.sbuf_len / 2);
				st.scan_off = 0;
				st.assembling = false;
				st.frame_len = 0;
			}
			memcpy(st.sbuf + st.sbuf_len, x->buffer, (size_t) got);
			st.sbuf_len += (size_t) got;
			st.sync_read += (uint64_t) got;
		}
		const int sr = libusb_submit_transfer(x);
		if (sr != 0) {
			blog(LOG_ERROR, "uvc:  bulk  %d", sr);
			break;
		}

		/* payload
		 *  EOF payload  EOF hex dump
		 *  =  FID  + PTS  PTS  2^-32 */
		if (st.sbuf_len >= SBUF_HIGH_WATER) {
			if (log_allow(&st.ll_highwater))
				blog(LOG_WARNING, "uvc: %zu",
				     st.sbuf_len);
			dump_diag(&st);
			sbuf_consume(&st, st.sbuf_len / 2);
			st.scan_off = 0;
			st.assembling = false;
			st.frame_len = 0;
		}

		for (;;) {
			const size_t H = scan_candidate(&st);
			if (H == SIZE_MAX) {
				/* assembling
				 *  1  */
				st.scan_off = st.sbuf_len > 0 ? st.sbuf_len - 1 : 0;
				break;
			}
			const uint8_t hle = st.hle ? st.hle : st.sbuf[H];
			if (H + hle > st.sbuf_len) {
				st.scan_off = H; /* ， */
				break;
			}

			const uint8_t bmh = st.sbuf[H + 1];
			const uint8_t fid = (uint8_t) (bmh & UVC_BMH_FID);
			const bool eof = (bmh & UVC_BMH_EOF) != 0;
			const bool err = (bmh & UVC_BMH_ERR) != 0;
			const bool has_pts_field = (bmh & 0x04) != 0 && hle >= 6;
			const uint32_t pts = has_pts_field ? get_u32le(st.sbuf + H + 2) : 0;

			if (!st.hle) {
				/* "English text" */
				st.hle = hle;
				blog(LOG_INFO,
				     "uvc:  %zuHLE=%u BMH=0x%02X %zu",
				     H, (unsigned) hle, (unsigned) bmh, H);
				st.sync_read = 0;
				sbuf_consume(&st, H);
				st.scan_off = 0;
				continue;
			}

			if (!st.assembling) {
				/* EOF
				 *  */
				sbuf_consume(&st, H + hle);
				st.scan_off = 0;
				if (eof)
					continue;
				if (err) {
					s->frames_dropped++;
					if (handle_err_header(s, &st)) {
						abort_stream = true;
						break;
					}
					continue;
				}
				st.assembling = true;
				st.frame_len = 0;
				st.last_fid = fid;
				st.has_pts = has_pts_field;
				st.frame_pts = pts;
				st.rejected = 0;
				st.err_first_ns = 0; /* ： ERR  */
				continue;
			}

			if (err) {
				s->frames_dropped++;
				st.assembling = false;
				st.frame_len = 0;
				sbuf_consume(&st, H + hle);
				st.scan_off = 0;
				if (handle_err_header(s, &st)) {
					abort_stream = true;
					break;
				}
				continue;
			}

			/* FID   PTS PTS  =  payload
			 * FID  / PTS  = "English text" EOF
			 *  EOF  */
			const bool same_frame =
				fid == st.last_fid && (!has_pts_field || !st.has_pts || pts == st.frame_pts);
			if (!same_frame) {
				if (++st.rejected >= REJECT_RESYNC) {
					stream_resync(&st, "EOF");
					continue;
				}
				st.scan_off = H + 1; /* ，， */
				continue;
			}
			st.rejected = 0;
			st.err_first_ns = 0; /* ： ERR  */
			if (has_pts_field && !st.has_pts) {
				st.has_pts = true;
				st.frame_pts = pts;
			}

			/* H  */
			if (st.frame_len + H > st.frame_cap) {
				if (log_allow(&st.ll_overflow))
					blog(LOG_WARNING, "uvc: %zu + %zu > %zu", st.frame_len, H,
					     st.frame_cap);
				s->frames_dropped++;
				st.assembling = false;
				st.frame_len = 0;
				sbuf_consume(&st, H + hle);
				st.scan_off = 0;
				continue;
			}
			/* MJPEG  FFD8  = /
			 *  */
			if (st.frame_len == 0 && H >= 2 && mode->kind == MODE_MJPEG &&
			    (st.sbuf[0] != 0xFF || st.sbuf[1] != 0xD8)) {
				st.assembling = false;
				sbuf_consume(&st, H + hle);
				st.scan_off = 0;
				continue;
			}
			memcpy(st.frame_buf + st.frame_len, st.sbuf, H);
			st.frame_len += H;
			sbuf_consume(&st, H + hle);
			st.scan_off = 0;

			if (!eof)
				continue;

			/* ---- EOF payload 0  ---- */
			st.assembling = false;
			uint32_t flen = (uint32_t) st.frame_len;
			st.frame_len = 0;

			st.frames_done++;
			if (st.frames_done <= 10 || st.frames_done % 300 == 0)
				blog(LOG_INFO, "uvc:  #%llu %u  2 =%02X %02X%s",
				     (unsigned long long) st.frames_done, (unsigned) flen,
				     flen > 0 ? (unsigned) st.frame_buf[0] : 0U,
				     flen > 1 ? (unsigned) st.frame_buf[1] : 0U,
				     mode->kind == MODE_MJPEG ? "MJPEG  FF D8" : "");

			/* stray EOF flen == 0 bad_streak */
			if (flen == 0) {
				s->frames_dropped++;
				if (log_allow(&st.ll_badframe))
					blog(LOG_INFO, "uvc: stray EOF");
				continue;
			}

			/* MJPEG  FFD8 FFD9
			 *  */
			if (mode->kind == MODE_MJPEG) {
				const size_t eoi = flen >= 4 && st.frame_buf[0] == 0xFF &&
								   st.frame_buf[1] == 0xD8
							   ? find_eoi_tail(st.frame_buf, flen)
							   : 0;
				if (eoi == 0) {
					s->frames_dropped++;
					if (log_allow(&st.ll_badframe))
						blog(LOG_WARNING, "uvc: %u %s", flen,
						     flen >= 2 && st.frame_buf[0] == 0xFF && st.frame_buf[1] == 0xD8
							     ? "FFD9"
							     : "FFD8");
					if (++st.bad_streak >= BADFRAME_RESYNC) {
						stream_resync(&st, "English text");
						st.bad_streak = 0;
					}
					continue;
				}
				flen = (uint32_t) eoi;
			} else {
				if (flen < st.frame_total) {
					s->frames_dropped++;
					if (log_allow(&st.ll_badframe))
						blog(LOG_WARNING, "uvc: %u  <  %u", flen,
						     (unsigned) st.frame_total);
					if (++st.bad_streak >= BADFRAME_RESYNC) {
						stream_resync(&st, "English text");
						st.bad_streak = 0;
					}
					continue;
				}
				flen = st.frame_total;
			}
			st.bad_streak = 0;
			st.resync_streak = 0; /* ： */

			if (mode->kind == MODE_MJPEG) {
				int jw = 0, jh = 0, jsub = 0, jcs = 0;
				if (tjDecompressHeader3(tj, st.frame_buf, flen, &jw, &jh, &jsub, &jcs) != 0 ||
				    jw <= 0 || jh <= 0) {
					s->frames_dropped++;
					if (s->frames_dropped <= 5 || s->frames_dropped % 300 == 0)
						blog(LOG_WARNING, "uvc: MJPEG %u %s",
						     (unsigned) flen, tjGetErrorStr());
					continue;
				}
				/*
				 *  */
				if (s->frames_out == 0)
					blog(LOG_INFO, "uvc: JPEG  %dx%d subsamp=%s(%d) colorspace=%s(%d) %u",
					     jw, jh, tj_subsamp_name(jsub), jsub, tj_cs_name(jcs), jcs,
					     (unsigned) flen);
				/* jw/jh  JPEG  65535x6553517 GB
				 *  tjDecompress2  NULL 1459  */
				const size_t need = (size_t) jw * (size_t) jh * 4;
				if (jw > 8192 || jh > 8192 || need > MAX_FRAME_BYTES * 4) {
					s->frames_dropped++;
					if (s->frames_dropped <= 5 || s->frames_dropped % 300 == 0)
						blog(LOG_WARNING, "uvc: MJPEG  %dx%d", jw, jh);
					continue;
				}
				if (need > bgra_size) {
					bfree(bgra);
					bgra = bmalloc(need);
					bgra_size = bgra ? need : 0;
				}
				if (!bgra) {
					s->frames_dropped++;
					blog(LOG_WARNING, "uvc: BGRA %zu", need);
					continue;
				}
				if (tjDecompress2(tj, st.frame_buf, flen, bgra, jw, jw * 4, jh, TJPF_BGRA,
						  0) != 0) {
					s->frames_dropped++;
					if (s->frames_dropped <= 5 || s->frames_dropped % 300 == 0)
						blog(LOG_WARNING, "uvc: MJPEG %s", tjGetErrorStr());
					continue;
				}
				if (s->frames_out == 0)
					blog(LOG_INFO, "uvc:  tjDecompress2  0%dx%d  BGRA %zu", jw,
					     jh, need);
				push_frame_bgra(s, bgra, jw, jh);
				s->cur_w = (uint32_t) jw;
				s->cur_h = (uint32_t) jh;
			} else {
				push_frame_yuv(s, mode, st.frame_buf, flen);
				s->cur_w = mode->w;
				s->cur_h = mode->h;
			}

			s->frames_out++;
			fps_window_frames++;
			last_frame_ns = os_gettime_ns();
			freeze_retries = 0;

			/*  3
			 * <30 YUYV   YUYV
			 *  /  */
			if (!yuyv_fallback_done && mode->kind != MODE_YUYV) {
				const uint8_t *fb = mode->kind == MODE_MJPEG ? bgra : st.frame_buf;
				const size_t fl = mode->kind == MODE_MJPEG ? (size_t) s->cur_w * s->cur_h * 4
					: mode->kind == MODE_NV12	   ? (size_t) mode->w * mode->h /*  Y  */
									   : (size_t) mode->w * mode->h * 2;
				if (!black_win_start)
					black_win_start = last_frame_ns;
				black_checked++;
				if (frame_is_black(fb, fl, mode->kind == MODE_MJPEG ? 4 : 1))
					black_frames++;
				if (last_frame_ns - black_win_start >= 3000000000ULL) {
					yuyv_fallback_done = true;
					if (black_frames == black_checked && black_checked >= 10) {
						int yi = -1;
						for (int i = 0; i < d.n_modes; i++) {
							if (d.modes[i].kind == MODE_YUYV &&
							    d.modes[i].w == mode->w && d.modes[i].h == mode->h) {
								yi = i;
								break;
							}
						}
						if (yi < 0) {
							blog(LOG_WARNING,
							     "uvc: 3  %u  YUYV",
							     black_checked);
						} else {
							blog(LOG_WARNING,
							     "uvc: 3  %u  %s  YUYV",
							     black_checked, mode_kind_name(mode->kind));
							d.chosen = yi;
							mode = &d.modes[yi];
							st.frame_total = raw_frame_bytes(mode);
							if (st.frame_total > st.frame_cap) {
								bfree(st.frame_buf);
								st.frame_cap = st.frame_total;
								st.frame_buf = bmalloc(st.frame_cap);
							}
							if (!st.frame_buf) {
								blog(LOG_ERROR, "uvc:  YUYV %zu",
								     st.frame_cap);
								abort_stream = true;
								break;
							}
							const int nr = uvc_negotiate(&d, s);
							blog(LOG_WARNING,
							     "uvc:  %d", nr);
							stream_reset_parse(&st);
							if (nr != 0) {
								abort_stream = true;
								break;
							}
							continue;
						}
					}
				}
			}

			const uint64_t now = os_gettime_ns();
			if (now - fps_window_start >= 1000000000ULL) {
				s->cur_fps_x100 = (uint32_t) (fps_window_frames * 100000000000ULL /
							      (now - fps_window_start));
				fps_window_start = now;
				fps_window_frames = 0;
				set_status(s, "%s %ux%u @ %.2f fps", mode_kind_name(mode->kind),
					   (unsigned) s->cur_w, (unsigned) s->cur_h, s->cur_fps_x100 / 100.0);
			}
			if (s->frames_out == 1 || s->frames_out % 300 == 0)
				blog(LOG_INFO, "uvc:  %llu  %ux%u %s %u  %llu",
				     (unsigned long long) s->frames_out, (unsigned) s->cur_w,
				     (unsigned) s->cur_h, mode_kind_name(mode->kind), (unsigned) flen,
				     (unsigned long long) s->frames_dropped);
		}
		if (abort_stream)
			break; /* BMH ERR  10 ： */
	}

out:
	/*  release/close */
	for (int i = 0; i < XFER_IN_FLIGHT; i++)
		if (xfers[i])
			libusb_cancel_transfer(xfers[i]); /*  NOT_FOUND， */
	if (xfers[0] && d.ctx) {
		/*  CANCELLED  */
		struct timeval tv = {0, 50000};
		for (int k = 0; k < 20; k++)
			libusb_handle_events_timeout(d.ctx, &tv);
	}
	for (int i = 0; i < XFER_IN_FLIGHT; i++) {
		if (xfers[i]) {
			bfree(xfers[i]->buffer);
			libusb_free_transfer(xfers[i]);
		}
	}
	if (tj)
		tjDestroy(tj);
	if (d.h) {
		if (streaming)
			blog(LOG_INFO, "uvc:  bulk");
		libusb_release_interface(d.h, d.vs_iface >= 0 ? d.vs_iface : 0);
		libusb_close(d.h); /* auto_detach  */
	}
	if (d.ctx)
		libusb_exit(d.ctx);
	if (d.bridge_fd > 0)
		obs_android_usb_close(d.bridge_fd); /* fd  Java， */
	if (st.sbuf)
		bfree(st.sbuf);
	if (st.frame_buf)
		bfree(st.frame_buf);
	if (bgra)
		bfree(bgra);

	blog(LOG_INFO, "uvc:  %llu  %llu", (unsigned long long) s->frames_out,
	     (unsigned long long) s->frames_dropped);
	return progress;
}

static void *uvc_thread_main(void *arg)
{
	struct uvc_source *s = arg;
	uint64_t retry_ms = 0;
	unsigned dead_rounds = 0;
	bool perm_requested = false;

	blog(LOG_INFO, "uvc: （ '%s'video_format='%s' %dx%d@%d）", s->usb_device,
	     s->fmt_setting, s->width, s->height, s->fps);

	while (!os_atomic_load_long(&s->shutting_down)) {
		/* "English text" progress claim/SET
		 * progress=true GET/bulk  -1 1617  */
		const uint64_t out_before = s->frames_out;
		const bool progress = uvc_run_once(s, &perm_requested);
		if (os_atomic_load_long(&s->shutting_down))
			break;
		if (s->frames_out > out_before) {
			dead_rounds = 0;
			retry_ms = RETRY_BACKOFF_MIN_MS;
		} else if (++dead_rounds >= DEAD_ROUND_LIMIT) {
			retry_ms = DEAD_ROUND_BACKOFF_MS;
			set_status(s, "%u", dead_rounds);
			blog(LOG_WARNING, "uvc:  %u  %llu ms",
			     dead_rounds, (unsigned long long) retry_ms);
		} else {
			/* claim / */
			retry_ms = progress ? RETRY_BACKOFF_MIN_MS
					    : retry_ms ? (retry_ms * 2 > RETRY_BACKOFF_MAX_MS ? RETRY_BACKOFF_MAX_MS
											      : retry_ms * 2)
						       : RETRY_BACKOFF_MIN_MS;
		}
		char prev[sizeof(s->status)];
		pthread_mutex_lock(&s->mtx);
		snprintf(prev, sizeof(prev), "%s", s->status);
		pthread_mutex_unlock(&s->mtx);
		blog(LOG_INFO, "uvc: %llu ms %s", (unsigned long long) retry_ms, prev);
		sleep_check(s, (uint32_t) retry_ms);
	}

	blog(LOG_INFO, "uvc:");
	return NULL;
}

/* ----------------  nikon-source ---------------- */

static void uvc_start_thread(struct uvc_source *s)
{
	if (os_atomic_load_long(&s->thread_started))
		return;
	os_atomic_set_long(&s->shutting_down, 0);
	if (pthread_create(&s->thread, NULL, uvc_thread_main, s) != 0) {
		blog(LOG_ERROR, "uvc:");
		return;
	}
	os_atomic_set_long(&s->thread_started, 1);
}

static void uvc_stop_thread(struct uvc_source *s)
{
	if (!os_atomic_load_long(&s->thread_started))
		return;
	os_atomic_set_long(&s->shutting_down, 1);
	/* join  bulk 1 s deactivate/destroyUI/
	 *  nikon-source "join  PTP" */
	pthread_join(s->thread, NULL);
	os_atomic_set_long(&s->thread_started, 0);
}

/* ----------------  ---------------- */

static const char *uvc_getname(void *unused)
{
	UNUSED_PARAMETER(unused);
	return "UVC Android USB";
}

static void uvc_get_defaults(obs_data_t *settings)
{
	obs_data_set_default_string(settings, "usb_device", "");
	obs_data_set_default_int(settings, "width", 1920);
	obs_data_set_default_int(settings, "height", 1080);
	obs_data_set_default_int(settings, "fps", 60);
	obs_data_set_default_string(settings, "video_format", "mjpeg");
}

static int fmt_string_to_kind(const char *fmt)
{
	if (fmt && strcmp(fmt, "mjpeg") == 0)
		return MODE_MJPEG;
	if (fmt && strcmp(fmt, "yuyv") == 0)
		return MODE_YUYV;
	if (fmt && strcmp(fmt, "nv12") == 0)
		return MODE_NV12;
	return -1; /*  */
}

static void uvc_settings_apply(struct uvc_source *s, obs_data_t *settings)
{
	const char *dev = obs_data_get_string(settings, "usb_device");
	snprintf(s->usb_device, sizeof(s->usb_device), "%s", dev ? dev : "");

	s->width = (int) obs_data_get_int(settings, "width");
	s->height = (int) obs_data_get_int(settings, "height");
	s->fps = (int) obs_data_get_int(settings, "fps");

	const char *fmt = obs_data_get_string(settings, "video_format");
	snprintf(s->fmt_setting, sizeof(s->fmt_setting), "%s", fmt ? fmt : "");
	s->prefer_fmt = fmt_string_to_kind(fmt);

	if (s->width < 16 || s->width > 7680 || s->height < 16 || s->height > 4320) {
		blog(LOG_WARNING, "uvc:  %dx%d  1920x1080", s->width, s->height);
		s->width = 1920;
		s->height = 1080;
	}
	/*  2  1920x1082 */
	if ((s->width & 1) || (s->height & 1)) {
		blog(LOG_WARNING, "uvc:  %dx%d  %dx%d", s->width, s->height, s->width & ~1,
		     s->height & ~1);
		s->width &= ~1;
		s->height &= ~1;
	}
	s->usb_id[0] = 0; /* ， vid:pid （） */
	if (s->fps < 1 || s->fps > 240) {
		blog(LOG_WARNING, "uvc:  %d  60", s->fps);
		s->fps = 60;
	}
}

static void *uvc_create(obs_data_t *settings, obs_source_t *source)
{
	struct uvc_source *s = bzalloc(sizeof(*s));
	s->source = source;
	pthread_mutex_init_value(&s->mtx);
	if (pthread_mutex_init(&s->mtx, NULL) != 0)
		blog(LOG_ERROR, "uvc:");
	uvc_settings_apply(s, settings);
	return s;
}

static void uvc_destroy(void *data)
{
	struct uvc_source *s = data;
	if (!s)
		return;
	uvc_stop_thread(s);
	pthread_mutex_destroy(&s->mtx);
	bfree(s);
}

static void uvc_activate(void *data)
{
	uvc_start_thread(data);
}

static void uvc_deactivate(void *data)
{
	uvc_stop_thread(data);
}

static void uvc_update(void *data, obs_data_t *settings)
{
	struct uvc_source *s = data;
	const char *dev = obs_data_get_string(settings, "usb_device");
	const int new_w = (int) obs_data_get_int(settings, "width");
	const int new_h = (int) obs_data_get_int(settings, "height");
	const int new_fps = (int) obs_data_get_int(settings, "fps");
	const int new_fmt = fmt_string_to_kind(obs_data_get_string(settings, "video_format"));

	/* "vs" nikon-source  */
	const bool changed = strcmp(dev ? dev : "", s->usb_device) != 0 || new_w != s->width ||
			     new_h != s->height || new_fps != s->fps || new_fmt != s->prefer_fmt;
	if (!changed)
		return;

	uvc_stop_thread(s);
	uvc_settings_apply(s, settings);
	if (obs_source_active(s->source))
		uvc_start_thread(s);
}

/*  USB  false  nikon-source */
static bool on_request_permission(obs_properties_t *props, obs_property_t *property, void *data)
{
	UNUSED_PARAMETER(props);
	UNUSED_PARAMETER(property);
	struct uvc_source *s = data;

	if (!s || !s->usb_device[0]) {
		blog(LOG_INFO, "uvc:");
		return false;
	}
	const int r = obs_android_usb_request_permission(s->usb_device);
	blog(LOG_INFO, "uvc:  '%s' ， %d（%s）", s->usb_device, r,
	     r == 1 ? "English text" : r == 0 ? "English text" : "English text");
	return false;
}

static obs_properties_t *uvc_properties(void *data)
{
	struct uvc_source *s = data;
	obs_properties_t *props = obs_properties_create();

	/*  */
	obs_property_t *dev_list = obs_properties_add_list(props, "usb_device", "USB", OBS_COMBO_TYPE_LIST,
							   OBS_COMBO_FORMAT_STRING);

	struct obs_android_usb_device devs[8];
	const int n = obs_android_usb_enum_devices(devs, 8);
	if (n < 0) {
		obs_property_list_add_string(dev_list, "USB  App  obs_android_set_usb_host", "");
		blog(LOG_WARNING, "uvc:   USB");
	} else if (n == 0) {
		obs_property_list_add_string(dev_list, "USB", "");
	} else {
		for (int i = 0; i < n; i++) {
			char text[OBS_ANDROID_USB_LABEL_LEN + OBS_ANDROID_USB_NAME_LEN + 16];
			snprintf(text, sizeof(text), "%s [%s]%s", devs[i].label, devs[i].name,
				 devs[i].has_permission ? "" : "English text");
			obs_property_list_add_string(dev_list, text, devs[i].name);
		}
		obs_property_list_add_string(dev_list, "USB", "");
		blog(LOG_INFO, "uvc:  %d  USB", n);
	}

	obs_properties_add_button2(props, "request_perm", "USB", on_request_permission, s);

	obs_properties_add_int(props, "width", "English text", 16, 7680, 2);
	obs_properties_add_int(props, "height", "English text", 16, 4320, 2);
	obs_properties_add_int(props, "fps", "English text", 1, 240, 1);

	obs_property_t *p = obs_properties_add_list(props, "video_format", "English text", OBS_COMBO_TYPE_LIST,
						    OBS_COMBO_FORMAT_STRING);
	obs_property_list_add_string(p, "MJPEG1080p", "mjpeg");
	obs_property_list_add_string(p, "YUYV USB", "yuyv");
	obs_property_list_add_string(p, "NV12", "nv12");
	obs_property_list_add_string(p, "MJPEG 1080p", "");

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

struct obs_source_info uvc_input_info = {
	.id = "android_video_input",
	.type = OBS_SOURCE_TYPE_INPUT,
	/*  obs_source_output_video  libobs  */
	.output_flags = OBS_SOURCE_ASYNC_VIDEO | OBS_SOURCE_DO_NOT_DUPLICATE,
	.get_name = uvc_getname,
	.create = uvc_create,
	.destroy = uvc_destroy,
	.activate = uvc_activate,
	.deactivate = uvc_deactivate,
	.update = uvc_update,
	.get_defaults = uvc_get_defaults,
	.get_properties = uvc_properties,
	.icon_type = OBS_ICON_TYPE_CAMERA,
};

OBS_DECLARE_MODULE()

bool obs_module_load(void)
{
	const struct libusb_version *uv = libusb_get_version();

	/* obs_register_source  void blog  */
	obs_register_source(&uvc_input_info);

	const uint32_t flags = obs_get_source_output_flags("android_video_input");
	if (!flags) {
		blog(LOG_ERROR, "android-capture: 'android_video_input' ， libobs ");
		return false;
	}

	blog(LOG_INFO, "android-capture:  'android_video_input'（flags=0x%x /  UVC-over-libusb / "
		       "libusb %u.%u.%u.%u api=0x%x）",
	     (unsigned) flags, (unsigned) uv->major, (unsigned) uv->minor, (unsigned) uv->micro,
	     (unsigned) uv->nano, (unsigned) LIBUSB_API_VERSION);
	return true;
}
