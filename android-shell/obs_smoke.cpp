// 1  liblibobs.so  Android
//

// 1)  libobs *.effect  CMake  :/obsdata
// 2)  obs-android.c  OBS_ROOT_PATH/{lib,share/libobs}
// 3)  blog  logcat libobs  stderr
// 4) obs_startup()  /  obs_shutdown()

#include "obs_smoke.h"
#include "obs_usb_host.h"   // A3Java  + libobs USB
#include "obs_audio_host.h" // A4Java  + libobs
#include "obs_display_host.h" // S1Java SurfaceView  ANativeWindow

#include <obs.h>
#include <graphics/vec4.h> // S1  draw  solid effect  vec4

#include <pthread.h> // S1 "=="

#include <android/log.h>

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QString>
#include <QStringList>
#include <QStandardPaths>
#include <QThread>

#ifdef Q_OS_ANDROID
#include <QJniObject> // A1  RECORD_AUDIO
#endif

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <fcntl.h> // A2  open("/dev/null") "usbfs" fd

#include <dlfcn.h>
#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>

#define SMK(...) __android_log_print(ANDROID_LOG_INFO, "OBS-SMOKE", __VA_ARGS__)

namespace {

// 2 libobsLog  "head & (N-1)"
constexpr int LOG_RING_N = 64;
char g_logRing[LOG_RING_N][512];
std::atomic<int> g_logRingHead{0};

struct Smoke {
    QStringList lines;
    bool ok = true;
    void add(const QString &s) { lines << s; }
    void fail(const QString &s)
    {
        lines << ("FAIL " + s);
        ok = false;
    }
};

void libobsLog(int lvl, const char *msg, va_list args, void *)
{
    char buf[2048];
    vsnprintf(buf, sizeof(buf), msg, args);
    const int prio = lvl <= LOG_ERROR ? ANDROID_LOG_ERROR : lvl <= LOG_WARNING ? ANDROID_LOG_WARN : ANDROID_LOG_INFO;
    __android_log_print(prio, "OBS-libobs", "%s", buf);

    // A2 "English text"
    // AudioProbe
    const int i = g_logRingHead.fetch_add(1, std::memory_order_relaxed) & (LOG_RING_N - 1);
    snprintf(g_logRing[i], sizeof(g_logRing[i]), "%s", buf);
}

void logRingReset()
{
    g_logRingHead.store(0, std::memory_order_relaxed);
}

bool logRingHas(const char *needle)
{
    const int head = g_logRingHead.load(std::memory_order_relaxed);
    for (int i = 0; i < (head < LOG_RING_N ? head : LOG_RING_N); i++) {
        if (strstr(g_logRing[i], needle))
            return true;
    }
    return false;
}

// :/obsdata/** ->  dstRoot/**
bool extractTree(const QString &resRoot, const QString &dstRoot, int *count)
{
    QDir(dstRoot).removeRecursively();
    if (!QDir().mkpath(dstRoot))
        return false;

    int n = 0;
    QDirIterator it(resRoot, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString src = it.next();
        const QString dst = dstRoot + src.mid(resRoot.length());
        QDir().mkpath(QFileInfo(dst).absolutePath());
        QFile::remove(dst);
        if (!QFile::copy(src, dst))
            return false;
        ++n;
    }
    *count = n;
    return true;
}

} // namespace

// + libobs  + OBS_ROOT_PATHM1/M2
static bool prepareRoot(Smoke &s, QString *root)
{
    const QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (appData.isEmpty()) {
        s.fail(QStringLiteral("AppDataLocation"));
        return false;
    }
    *root = appData + "/obsroot";
    s.add(QStringLiteral("OBS_ROOT_PATH = %1").arg(*root));

    if (!QDir().mkpath(*root + "/lib"))
        s.fail(QStringLiteral("%1").arg(*root + "/lib"));

    int files = 0;
    if (extractTree(QStringLiteral(":/obsdata"), *root + "/share/libobs", &files))
        s.add(QStringLiteral("libobs  %1   share/libobs").arg(files));
    else
        s.fail(QStringLiteral(":/obsdata  CMake  APK"));

    setenv("OBS_ROOT_PATH", root->toUtf8().constData(), 1);
    return true;
}

QString runObsSmoke()
{
    Smoke s;
    s.add(QStringLiteral("=== libobs obs_startup ==="));

    // --- 1.  ---------------------------------------------------
    QString root;
    if (!prepareRoot(s, &root))
        return s.lines.join('\n');

    // --- 2. blog → logcat --------------------------------------------------
    base_set_log_handler(libobsLog, nullptr);

    // --- 3. startup --------------------------------------------------------
    const bool started = obs_startup("en-US", nullptr, nullptr);
    if (!started) {
        s.add(QStringLiteral("logcat -s OBS-libobs"));
        s.fail(QStringLiteral("obs_startup  false"));
    } else {
        s.add(QStringLiteral("obs_startup libobs %1 (0x%2)")
                  .arg(obs_get_version_string())
                  .arg((quint32)obs_get_version(), 8, 16, QChar('0')));

        QStringList types;
        for (size_t i = 0;; i++) {
            const char *id = nullptr;
            if (!obs_enum_source_types(i, &id) || !id)
                break;
            types << QString::fromUtf8(id);
            if (types.size() > 64) // ： false
                break;
        }
        s.add(QStringLiteral("%1 : %2").arg(types.size()).arg(types.join(", ")));

        // OBS_ROOT_PATH/share/libobs  obs_find_data_file
        for (const char *fx : {"default.effect", "color.effect"}) {
            char *path = obs_find_data_file(fx);
            if (path) {
                s.add(QStringLiteral("find_data_file(%1) → %2").arg(fx).arg(QString::fromUtf8(path)));
                bfree(path);
            } else {
                s.fail(QStringLiteral("find_data_file(%1)   share/libobs  OBS_ROOT_PATH").arg(fx));
            }
        }

        obs_shutdown();
        s.add(QStringLiteral("obs_shutdown libobs"));
    }

    base_set_log_handler(nullptr, nullptr);

    s.add(s.ok ? QStringLiteral("=== libobs  Android  ===") : QStringLiteral("===  ==="));

    for (const QString &l : s.lines)
        SMK("%s", l.toUtf8().constData());
    return s.lines.join('\n');
}

// ---------------------------------------------------------------------------
// M2obs_reset_video  GS gl-android.c  1x1 pbuffer + GLES 3.1
// share/libobs  effect  +
// obs_reset_video obs.c  obs_init_graphics 12  effect
// default_rect.effect  GS_DEVICE_OPENGL
// gl-shaderparser  GLSL ES 3.1
// ---------------------------------------------------------------------------

static const char *videoErrName(int rc)
{
    switch (rc) {
    case OBS_VIDEO_SUCCESS:
        return "OBS_VIDEO_SUCCESS";
    case OBS_VIDEO_FAIL:
        return "OBS_VIDEO_FAIL";
    case OBS_VIDEO_NOT_SUPPORTED:
        return "OBS_VIDEO_NOT_SUPPORTED";
    case OBS_VIDEO_INVALID_PARAM:
        return "OBS_VIDEO_INVALID_PARAM";
    case OBS_VIDEO_CURRENTLY_ACTIVE:
        return "OBS_VIDEO_CURRENTLY_ACTIVE";
    case OBS_VIDEO_MODULE_NOT_FOUND:
        return "OBS_VIDEO_MODULE_NOT_FOUND";
    default:
        return "English text";
    }
}

QString runObsRenderSmoke()
{
    Smoke s;
    s.add(QStringLiteral("===  M2GS  + GLSL ES +  ==="));

    QString root;
    const bool prepared = prepareRoot(s, &root);
    bool started = false;

    if (prepared) {
        base_set_log_handler(libobsLog, nullptr);
        started = obs_startup("en-US", nullptr, nullptr);
        if (!started)
            s.fail(QStringLiteral("obs_startup  false logcat -s OBS-libobs"));
    }

    if (started) {
        struct obs_video_info ovi = {};
        ovi.graphics_module = "libobs-opengl";
        ovi.fps_num = 60;
        ovi.fps_den = 1;
        ovi.base_width = 640;
        ovi.base_height = 360;
        ovi.output_width = 640;
        ovi.output_height = 360;
        ovi.output_format = VIDEO_FORMAT_RGBA;
        ovi.colorspace = VIDEO_CS_DEFAULT;
        ovi.range = VIDEO_RANGE_DEFAULT;
        ovi.scale_type = OBS_SCALE_BILINEAR;
        ovi.gpu_conversion = false; //  YUV ，

        const int vrc = obs_reset_video(&ovi);
        s.add(QStringLiteral("obs_reset_video(libobs-opengl, 640x360@60 RGBA) → %1").arg(videoErrName(vrc)));
        if (vrc != OBS_VIDEO_SUCCESS)
            s.fail(QStringLiteral("obs_reset_video libobs  logcat -s OBS-libobs"));

        if (vrc == OBS_VIDEO_SUCCESS) {
            obs_enter_graphics();
            s.add(QStringLiteral("type=%1 name=%2  effect=%3")
                      .arg(gs_get_device_type())
                      .arg(QString::fromUtf8(gs_get_device_name()))
                      .arg(obs_get_base_effect(OBS_EFFECT_DEFAULT) ? "English text" : "English text"));
            obs_leave_graphics();

            // ---  effect  --------------------------------------
            int total = 0;
            int good = 0;
            QStringList bad;
            QDirIterator it(root + "/share/libobs", {"*.effect"}, QDir::Files, QDirIterator::Subdirectories);
            while (it.hasNext()) {
                const QString file = it.next();
                const QByteArray utf8 = file.toUtf8();
                ++total;
                obs_enter_graphics();
                gs_effect_t *eff = gs_effect_create_from_file(utf8.constData(), nullptr);
                if (eff) {
                    ++good;
                    gs_effect_destroy(eff);
                } else {
                    bad << QFileInfo(file).fileName();
                }
                obs_leave_graphics();
            }
            s.add(QStringLiteral("effect %1/%2 %3")
                      .arg(good)
                      .arg(total)
                      .arg(bad.isEmpty() ? QStringLiteral("English text") : bad.join(", ")));
            if (good != total)
                s.fail(QStringLiteral("effect"));

            // ---  +  -------------------------------------------
            const uint32_t W = 64;
            const uint32_t H = 64;
            struct vec4 red = {1.0f, 0.0f, 0.0f, 1.0f};
            struct vec4 black = {0.0f, 0.0f, 0.0f, 1.0f};
            uint8_t solid[4 * 4 * 4];
            for (int i = 0; i < 16; i++) {
                solid[i * 4 + 0] = 10;
                solid[i * 4 + 1] = 120;
                solid[i * 4 + 2] = 240;
                solid[i * 4 + 3] = 255;
            }

            obs_enter_graphics();
            gs_texrender_t *tr = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
            gs_stagesurf_t *stage = gs_stagesurface_create(W, H, GS_RGBA);
            const uint8_t *spr_data = solid;
            gs_texture_t *spr = gs_texture_create(4, 4, GS_RGBA, 1, &spr_data, 0);

            if (!tr || !stage || !spr) {
                s.fail(QStringLiteral("texrender=%1 stage=%2 tex=%3")
                           .arg((quintptr)tr != 0).arg((quintptr)stage != 0).arg((quintptr)spr != 0));
            }

            auto grab = [&](const char *tag) -> QString {
                gs_stage_texture(stage, gs_texrender_get_texture(tr));
                uint8_t *px = nullptr;
                uint32_t linesize = 0;
                if (!gs_stagesurface_map(stage, &px, &linesize))
                    return QStringLiteral("%1: gs_stagesurface_map").arg(tag);
                const QString line = QStringLiteral("%1: =(%2,%3,%4,%5) linesize=%6")
                                         .arg(tag)
                                         .arg(px[0])
                                         .arg(px[1])
                                         .arg(px[2])
                                         .arg(px[3])
                                         .arg(linesize);
                gs_stagesurface_unmap(stage);
                return line;
            };

            if (tr && stage && spr) {
                bool clear_ok = false;
                bool draw_ok = false;

                // A clear FBO + stage +
                if (gs_texrender_begin(tr, W, H)) {
                    gs_clear(GS_CLEAR_COLOR, &red, 1.0f, 0);
                    gs_texrender_end(tr);
                    const QString info = grab("clear");
                    s.add(info);
                    clear_ok = info.contains(QStringLiteral("(255,0,0,255)"));
                } else {
                    s.fail(QStringLiteral("gs_texrender_begin"));
                }

                // B obs-video.c:305-317  default.effect
                // B1  +
                // B2    B1  GL_EXT_sRGB_write_control
                // GL  device
                // gs_effect_set_texture  _srgb  GL
                // gl-subsystem.c  device_load_texture_internal
                // GL_TEXTURE_SRGB_DECODE_EXT = GL_SKIP_DECODE_EXT / GL_DECODE_EXT
                gs_effect_t *eff = obs_get_base_effect(OBS_EFFECT_DEFAULT);
                gs_technique_t *tech = eff ? gs_effect_get_technique(eff, "Draw") : nullptr;
                if (!tech) {
                    s.fail(QStringLiteral("B default.effect=%1 Draw technique=%2")
                               .arg(eff ? "English text" : "English text")
                               .arg(tech ? "English text" : "English text"));
                } else {
                    auto drawOnce = [&](bool encode_to_srgb) -> QString {
                        gs_texrender_reset(tr);
                        if (!gs_texrender_begin(tr, W, H))
                            return QStringLiteral("gs_texrender_begin");

                        gs_enable_blending(false);
                        gs_clear(GS_CLEAR_COLOR, &black, 0.0f, 0);
                        gs_ortho(0.0f, (float)W, 0.0f, (float)H, -100.0f, 100.0f);
                        gs_effect_set_texture_srgb(gs_effect_get_param_by_name(eff, "image"), spr);

                        gs_enable_framebuffer_srgb(encode_to_srgb);
                        const size_t passes = gs_technique_begin(tech);
                        for (size_t i = 0; i < passes; i++) {
                            gs_technique_begin_pass(tech, i);
                            gs_draw_sprite(spr, 0, W, H);
                            gs_technique_end_pass(tech);
                        }
                        gs_technique_end(tech);
                        gs_enable_framebuffer_srgb(false);

                        gs_enable_blending(true);
                        gs_texrender_end(tr);
                        return grab("draw");
                    };

                    const QString on = drawOnce(true);
                    const QString off = drawOnce(false);
                    s.add(QStringLiteral("default.effect/Draw %1").arg(on));
                    s.add(QStringLiteral("default.effect/Draw %1").arg(off));

                    draw_ok = on.contains(QStringLiteral("(10,120,240,255)"));
                    if (!draw_ok)
                        s.fail(QStringLiteral("+   GLSL ES  sRGB"));
                    if (on == off)
                        s.fail(QStringLiteral("/  GL_FRAMEBUFFER_SRGBGL_EXT_sRGB_write_control"
                                              "English text"));
                    else
                        s.add(QStringLiteral("GL_FRAMEBUFFER_SRGB"));
                }

                if (!clear_ok)
                    s.fail(QStringLiteral("clear   FBO/stagesurface"));
                if (clear_ok && draw_ok)
                    s.add(QStringLiteral("+ GLSL ES  +"));
            }

            // ---  CGS_BGRA    -------------------
            // Android  BGRA  GL_RGBA CPU
            // R/B gl-subsystem.h  convert_gs_upload_format GL_BGRA_EXT

            {
                uint8_t in_px[4 * 4 * 4];
                for (int i = 0; i < 16; i++) {
                    in_px[i * 4 + 0] = 240; // B
                    in_px[i * 4 + 1] = 120; // G
                    in_px[i * 4 + 2] = 10;  // R
                    in_px[i * 4 + 3] = 255; // A
                }

                gs_texture_t *dyn = gs_texture_create(4, 4, GS_BGRA, 1, nullptr, GS_DYNAMIC);
                gs_stagesurf_t *dyn_stage = gs_stagesurface_create(4, 4, GS_BGRA);
                QString res;
                bool rt_ok = false;

                if (!dyn || !dyn_stage) {
                    res = QStringLiteral("tex=%1 stage=%2")
                              .arg((quintptr)dyn != 0)
                              .arg((quintptr)dyn_stage != 0);
                } else {
                    uint8_t *lp = nullptr;
                    uint32_t ls = 0;
                    const bool mapped = gs_texture_map(dyn, &lp, &ls);
                    if (mapped) {
                        for (size_t b = 0; b < sizeof(in_px); b++)
                            lp[b] = in_px[b];
                        gs_texture_unmap(dyn);
                        gs_stage_texture(dyn_stage, dyn);

                        uint8_t *px = nullptr;
                        uint32_t linesize = 0;
                        if (gs_stagesurface_map(dyn_stage, &px, &linesize)) {
                            QString bytes;
                            for (int i = 0; i < 4; i++)
                                bytes += QStringLiteral("%1,").arg(px[i]);
                            rt_ok = px[0] == 240 && px[1] == 120 && px[2] == 10 && px[3] == 255;
                            res = QStringLiteral("(240,120,10,255)   [%1] linesize=%2  %3")
                                      .arg(bytes.left(bytes.size() - 1))
                                      .arg(linesize)
                                      .arg(rt_ok ? QStringLiteral("English text") : QStringLiteral("English text"));
                            gs_stagesurface_unmap(dyn_stage);
                        } else {
                            res = QStringLiteral("map  gs_stagesurface_map");
                        }
                    } else {
                        res = QStringLiteral("gs_texture_map GS_DYNAMIC  unpack buffer");
                    }
                }

                s.add(QStringLiteral("GS_BGRA %1").arg(res));
                if (!rt_ok)
                    s.fail(QStringLiteral("GS_BGRA   convert_gs_upload_format / gl_swap_rb_bgra /"
                                          "English text"));

                if (dyn)
                    gs_texture_destroy(dyn);
                if (dyn_stage)
                    gs_stagesurface_destroy(dyn_stage);
            }

            if (spr)
                gs_texture_destroy(spr);
            if (stage)
                gs_stagesurface_destroy(stage);
            if (tr)
                gs_texrender_destroy(tr);
            obs_leave_graphics();
        }

        obs_shutdown();
        s.add(QStringLiteral("obs_shutdown graphics"));
        base_set_log_handler(nullptr, nullptr);
    }

    s.add(s.ok ? QStringLiteral("=== M2   GLES  effect ===")
               : QStringLiteral("=== M2  ==="));

    for (const QString &l : s.lines)
        SMK("%s", l.toUtf8().constData());
    return s.lines.join('\n');
}

// ---------------------------------------------------------------------------
// M3
// 1) obs_load_all_modules()  Android  .so dlopen
// obs-android.c  OBS_ROOT_PATH/lib + share/obs/obs-plugins/%module%
// 2) color source / obs_x264 / encode_sink
// 3)  RGBA  x264  H.264
// ---------------------------------------------------------------------------

// APK  lib<name>.soandroiddeployqt  EXTRA_LIBS
// "lib"  "must begin with \"lib\"" libobs
// make_data_directory()obs-module.c:630 "lib"  %module%
static const char *const kObsPlugins[] = {"image-source", "obs-x264", "obs-encode-sink", "android-audio",
                                          "android-capture"};
constexpr int kObsPluginCount = int(sizeof(kObsPlugins) / sizeof(kObsPlugins[0]));

// Qt6/AGP  native    lib/x86_64/ dladdr
// ".../base.apk!/lib/x86_64/liblibobs.so"  "!/"  access  symlink
// .so  Qt :/obspluginlibs
// $OBS_ROOT_PATH/lib/  libobs  glob**Android 15  dlopen
// **   M3  os_dlopen  dlerror
// logcat extractNativeLibs(legacy packaging)
static void stagePlugins(Smoke &s, const QString &root)
{
    Dl_info di = {};
    if (dladdr((const void *) obs_startup, &di) && di.dli_fname)
        s.add(QStringLiteral("dladdr(obs_startup) = %1").arg(QString::fromUtf8(di.dli_fname)));
    else
        s.add(QStringLiteral("dladdr(obs_startup)"));

    int files = 0;
    if (!extractTree(QStringLiteral(":/obspluginlibs"), root + "/lib", &files))
        s.fail(QStringLiteral(":/obspluginlibs  CMake  APK"));

    for (const char *name : kObsPlugins) {
        const QString so = root + "/lib/lib" + QString::fromUtf8(name) + ".so";
        QFileInfo fi(so);
        if (!fi.exists()) {
            s.fail(QStringLiteral("%1").arg(so));
            continue;
        }
        // 0644 exec/other-write
        if (chmod(so.toUtf8().constData(), 0644) != 0) {
            const int err = errno;
            s.add(QStringLiteral("chmod(0644, %1) %2").arg(so).arg(QString::fromUtf8(strerror(err))));
        }
        s.add(QStringLiteral("dlopen%1  %2   perms=%3")
                  .arg(so)
                  .arg(fi.size())
                  .arg(fi.permissions() & QFile::WriteOwner ? "owner-writable" : "ro"));
    }
    s.add(QStringLiteral(".so  %1/%2   %3/lib").arg(files).arg(kObsPluginCount).arg(root));
    if (files != kObsPluginCount)
        s.fail(QStringLiteral("obs_load_all_modules"));
}

static QStringList enumTypeIds(bool (*enum_fn)(size_t, const char **))
{
    QStringList out;
    for (size_t i = 0;; i++) {
        const char *id = nullptr;
        if (!enum_fn(i, &id) || !id)
            break;
        out << QString::fromUtf8(id);
        if (out.size() > 256)
            break;
    }
    return out;
}

struct NalStats {
    int sps = 0;
    int pps = 0;
    int idr = 0;
    int other = 0;

    int total() const { return sps + pps + idr + other; }
};

// Annex-B  NAL  H.264
static NalStats scanNals(const QByteArray &buf)
{
    NalStats st;
    for (int i = 0; i + 3 < buf.size();) {
        int sc = 0;
        const auto b = [&buf](int k) { return (unsigned char) buf[k]; };
        if (b(i) == 0 && b(i + 1) == 0 && b(i + 2) == 0 && b(i + 3) == 1)
            sc = 4;
        else if (b(i) == 0 && b(i + 1) == 0 && b(i + 2) == 1)
            sc = 3;
        if (!sc) {
            i++;
            continue;
        }
        switch (b(i + sc) & 0x1F) {
        case 7:
            st.sps++;
            break;
        case 8:
            st.pps++;
            break;
        case 5:
            st.idr++;
            break;
        default:
            st.other++;
            break;
        }
        i += sc + 1;
    }
    return st;
}

QString runObsModuleSmoke()
{
    Smoke s;
    s.add(QStringLiteral("===  M3 + color source + x264  ==="));

    QString root;
    const bool prepared = prepareRoot(s, &root);
    bool started = false;

    if (prepared) {
        int pluginDataFiles = 0;
        if (extractTree(QStringLiteral(":/obsplugindata"), root + "/share/obs/obs-plugins", &pluginDataFiles))
            s.add(QStringLiteral("%1   share/obs/obs-plugins").arg(pluginDataFiles));
        else
            s.fail(QStringLiteral(":/obsplugindata  CMake  APK"));

        stagePlugins(s, root);

        base_set_log_handler(libobsLog, nullptr);
        started = obs_startup("en-US", nullptr, nullptr);
        if (!started)
            s.fail(QStringLiteral("obs_startup  false logcat -s OBS-libobs"));
    }

    if (!started) {
        s.add(s.ok ? QStringLiteral("=== M3 startup ===") : QStringLiteral("=== M3  ==="));
        for (const QString &l : s.lines)
            SMK("%s", l.toUtf8().constData());
        return s.lines.join('\n');
    }

    // --- 1.  ------------------------------------------------------
    obs_load_all_modules();
    obs_post_load_modules();

    const QStringList srcTypes = enumTypeIds(obs_enum_source_types);
    const QStringList encTypes = enumTypeIds(obs_enum_encoder_types);
    const QStringList outTypes = enumTypeIds(obs_enum_output_types);
    s.add(QStringLiteral("%1 %2").arg(srcTypes.size()).arg(srcTypes.join(", ")));
    s.add(QStringLiteral("%1").arg(encTypes.join(", ")));
    s.add(QStringLiteral("%1").arg(outTypes.join(", ")));

    for (const char *want : {"color_source", "image_source"}) {
        if (!srcTypes.contains(QString::fromUtf8(want)))
            s.fail(QStringLiteral("image-source  %1").arg(want));
    }
    if (!encTypes.contains("obs_x264"))
        s.fail(QStringLiteral("obs-x264  obs_x264"));
    if (!outTypes.contains("encode_sink"))
        s.fail(QStringLiteral("obs-encode-sink  encode_sink"));

    const bool chain_ok = s.ok;

    // --- 2.  +  -----------------------------------------------
    struct obs_video_info ovi = {};
    ovi.graphics_module = "libobs-opengl";
    ovi.fps_num = 30;
    ovi.fps_den = 1;
    ovi.base_width = 320;
    ovi.base_height = 180;
    ovi.output_width = 320;
    ovi.output_height = 180;
    // BGRA  RGBA CPU  GS_BGRA  (B,G,R,A)
    // obs.c:358/396/425  GS_BGRAobs-video.c:758  copy_rgbx_frame  memcpy
    // video-io.c:346  video->info.format  "from"  swscale
    // video-scaler-ffmpeg.c:46: VIDEO_FORMAT_RGBA  AV_PIX_FMT_RGBA
    // RGBA 0xFFE04828  (224,72,41)  R/B
    ovi.output_format = VIDEO_FORMAT_BGRA;
    ovi.colorspace = VIDEO_CS_DEFAULT;
    ovi.range = VIDEO_RANGE_DEFAULT;
    ovi.scale_type = OBS_SCALE_BICUBIC;
    ovi.gpu_conversion = false;

    const int vrc = obs_reset_video(&ovi);
    const QString fmtName =
        ovi.output_format == VIDEO_FORMAT_BGRA ? QStringLiteral("BGRA") : QStringLiteral("RGBA");
    s.add(QStringLiteral("obs_reset_video(320x180@30, output_format=%1) → %2")
              .arg(fmtName)
              .arg(videoErrName(vrc)));
    if (vrc != OBS_VIDEO_SUCCESS)
        s.fail(QStringLiteral("English text"));

    obs_source_t *src = nullptr;
    const uint64_t framesBefore = (vrc == OBS_VIDEO_SUCCESS) ? video_output_get_total_frames(obs_get_video()) : 0;

    if (vrc == OBS_VIDEO_SUCCESS && chain_ok) {
        // vec4_from_rgba  memcpy  u[4] u[0]=R  u[3]=A
        // 0xAABBGGRR R=0x28 G=0x48 B=0xE0 A=0xFF
        obs_data_t *cs = obs_data_create();
        obs_data_set_int(cs, "color", 0xFFE04828LL);
        obs_data_set_int(cs, "width", 320);
        obs_data_set_int(cs, "height", 180);
        src = obs_source_create("color_source", "m3-color", cs, nullptr);
        obs_data_release(cs);

        if (!src) {
            s.fail(QStringLiteral("obs_source_create(color_source)"));
        } else {
            obs_set_output_source(0, src);
            s.add(QStringLiteral("color_source  0R=0x28 G=0x48 B=0xE0 A=0xFF, 320x180"));
            // "320x180"
            // "English text""English text"
            const uint32_t sw = obs_source_get_width(src);
            const uint32_t sh = obs_source_get_height(src);
            s.add(QStringLiteral("obs_source_get_size → %1x%2；active=%3 showing=%4 enabled=%5")
                      .arg(sw)
                      .arg(sh)
                      .arg(obs_source_active(src) ? "true" : "false")
                      .arg(obs_source_showing(src) ? "true" : "false")
                      .arg(obs_source_enabled(src) ? "true" : "false"));
            if (sw != 320 || sh != 180)
                s.fail(QStringLiteral("color source  320x180  settings"));
        }
    }

    // --- 3. x264  -----------------------------------------------------
    obs_encoder_t *enc = nullptr;
    obs_output_t *out = nullptr;
    const QString streamPath = root + "/m3-encode.h264";

    if (src) {
        QFile::remove(streamPath);

        obs_data_t *es = obs_data_create();
        obs_data_set_string(es, "rate_control", "CBR");
        obs_data_set_int(es, "bitrate", 1500);
        obs_data_set_int(es, "keyint_sec", 1);
        obs_data_set_string(es, "preset", "ultrafast");
        obs_data_set_string(es, "tune", "zerolatency");
        obs_data_set_string(es, "profile", "baseline");

        enc = obs_video_encoder_create("obs_x264", "m3-x264", es, nullptr);
        if (!enc) {
            s.fail(QStringLiteral("obs_video_encoder_create(obs_x264)"));
        } else {
            // obs_encoder_update()  create() x264
            // create()  video_output_get_info(obs_encoder_video(encoder))

            obs_encoder_set_video(enc, obs_get_video());
            obs_encoder_update(enc, es);
        }
        obs_data_release(es);
    }

    if (enc) {
        obs_data_t *os = obs_data_create();
        obs_data_set_string(os, "path", streamPath.toUtf8().constData());
        out = obs_output_create("encode_sink", "m3-sink", os, nullptr);
        obs_data_release(os);

        if (!out) {
            s.fail(QStringLiteral("obs_output_create(encode_sink)"));
        } else {
            obs_output_set_video_encoder(out, enc);
            const bool outStarted = obs_output_start(out);
            s.add(QStringLiteral("obs_output_start(encode_sink) → %1").arg(outStarted ? "true" : "false"));
            if (!outStarted)
                s.fail(QStringLiteral("%1")
                           .arg(QString::fromUtf8(obs_output_get_last_error(out) ? obs_output_get_last_error(out) : "English text")));

            int waited = 0;
            while (waited < 3000 && obs_encoder_get_encoded_frames(enc) < 10) {
                QThread::msleep(50);
                waited += 50;
            }

            const uint32_t encFrames = obs_encoder_get_encoded_frames(enc);
            const uint64_t framesAfter = video_output_get_total_frames(obs_get_video());
            s.add(QStringLiteral("= %1%2  %3")
                      .arg(framesAfter - framesBefore)
                      .arg(framesBefore)
                      .arg(framesAfter));
            s.add(QStringLiteral("x264  %1  %2 ms=%3")
                      .arg(encFrames)
                      .arg(waited)
                      .arg(QString::fromUtf8(obs_encoder_get_last_error(enc) ? obs_encoder_get_last_error(enc) : "English text")));
            if (framesAfter <= framesBefore)
                s.fail(QStringLiteral("color source  tick"));
            if (encFrames == 0)
                s.fail(QStringLiteral("x264   video_output"));

            uint8_t *extra = nullptr;
            size_t extraSize = 0;
            if (obs_encoder_get_extra_data(enc, &extra, &extraSize))
                s.add(QStringLiteral("obs_encoder_get_extra_data%1 SPS/PPS in-band").arg(extraSize));
            else
                s.add(QStringLiteral("obs_encoder_get_extra_datax264  Annex-B"));

            obs_output_stop(out);
            for (int i = 0; i < 60 && obs_output_active(out); i++)
                QThread::msleep(50);
        }
    }

    // --- 4.  color source ----------------------
    if (src) {
        obs_enter_graphics();
        // obs_get_main_texture() render_texture
        // texture_rendered
        gs_texture_t *mainTex = obs_get_main_texture();
        QString line;
        bool nonBlack = false;
        if (!mainTex) {
            line = QStringLiteral("obs_get_main_texture texture_rendered");
        } else {
            const uint32_t tw = gs_texture_get_width(mainTex);
            const uint32_t th = gs_texture_get_height(mainTex);
            // GS_BGRAobs.c:358/425 ovi.output_format
            // stagesurface gl-stagesurf.c:97  return false
            // gs_stage_texture()  void map  0  "English text"
            const enum gs_color_format fmt = gs_texture_get_color_format(mainTex);
            gs_stagesurf_t *stage = gs_stagesurface_create(tw, th, fmt);
            gs_stage_texture(stage, mainTex);
            uint8_t *px = nullptr;
            uint32_t linesize = 0;
            if (stage && gs_stagesurface_map(stage, &px, &linesize)) {
                const uint8_t *cp = px + (th / 2) * linesize + (tw / 2) * 4;
                // color=0xFFE04828  R=0x28(40) G=0x48(72) B=0xE0(224) A=0xFF(255)
                // stagesurface GS_BGRA  (B,G,R,A)GS_RGBA  (R,G,B,A)
                // shader/sRGB "English text"
                const bool bgra = (fmt == GS_BGRA);
                const int want0 = bgra ? 224 : 40;
                const int want2 = bgra ? 40 : 224;
                const bool matches = std::abs(int(cp[0]) - want0) <= 8 && std::abs(int(cp[1]) - 72) <= 8 &&
                                     std::abs(int(cp[2]) - want2) <= 8 && std::abs(int(cp[3]) - 255) <= 8;
                line = QStringLiteral("%1x%2 format=%3(%4) =(%5,%6,%7,%8) (%9,%10,%11,255)  %12  linesize=%13")
                           .arg(tw)
                           .arg(th)
                           .arg((int) fmt)
                           .arg(bgra ? QStringLiteral("GS_BGRA") : QStringLiteral("GS_RGBA"))
                           .arg(cp[0])
                           .arg(cp[1])
                           .arg(cp[2])
                           .arg(cp[3])
                           .arg(want0)
                           .arg(72)
                           .arg(want2)
                           .arg(matches ? QStringLiteral("English text") : QStringLiteral("English text"))
                           .arg(linesize);
                nonBlack = cp[0] || cp[1] || cp[2];
                gs_stagesurface_unmap(stage);
            } else {
                line = QStringLiteral("stagesurface(%1x%2 format=%3)  map").arg(tw).arg(th).arg((int) fmt);
            }
            if (stage)
                gs_stagesurface_destroy(stage);
        }
        obs_leave_graphics();
        s.add(QStringLiteral("obs_get_main_texture %1").arg(line));
        if (!nonBlack)
            s.fail(QStringLiteral("color source"));
    }

    // --- 5.  +  --------------------------------------------------
    if (out) {
        obs_output_release(out);

        QFile f(streamPath);
        if (!f.open(QIODevice::ReadOnly)) {
            s.fail(QStringLiteral("%1").arg(streamPath));
        } else {
            const QByteArray buf = f.readAll();
            const NalStats st = scanNals(buf);
            s.add(QStringLiteral("%1 NALSPS=%2 PPS=%3 IDR=%4 =%5")
                      .arg(buf.size())
                      .arg(st.sps)
                      .arg(st.pps)
                      .arg(st.idr)
                      .arg(st.other));
            if (buf.size() < 64 || st.total() == 0)
                s.fail(QStringLiteral("NAL  x264  H.264 Annex-B"));
            if (!st.sps || !st.pps || !st.idr)
                s.fail(QStringLiteral("SPS/PPS/IDR sps=%1 pps=%2 idr=%3").arg(st.sps).arg(st.pps).arg(st.idr));
        }
    }

    if (src) {
        obs_set_output_source(0, nullptr);
        obs_source_release(src);
    }
    if (enc)
        obs_encoder_release(enc);

    obs_shutdown();
    s.add(QStringLiteral("obs_shutdown  +"));
    base_set_log_handler(nullptr, nullptr);

    s.add(s.ok ? QStringLiteral("=== M3   x264  ===")
               : QStringLiteral("=== M3  ==="));

    for (const QString &l : s.lines)
        SMK("%s", l.toUtf8().constData());
    return s.lines.join('\n');
}

// ---------------------------------------------------------------------------
// 2  A1AAudio "  AAudio  obs_source_output_audio
// libobs "
//
// /
// 1) libobs media-io/audio-io.c:353-390
// audio_output_open()  +  + pthread_create(audio_thread)
// AAudio "English text" 5
// 2)  activate ****obs-source.c  obs_source_video_tick()
// (:1394 )  activate_refs  activate_source() (:1444)
// obs_source_active() (:4809)  activate_refs != 0
// obs_reset_video  activate
// "active=true"
// ---------------------------------------------------------------------------

namespace {
struct AudioProbe {
    int callbacks = 0;
    quint64 frames = 0;
    int planes = 0;
    float peak = 0.0f;
    quint64 first_ts = 0;
    quint64 last_ts = 0;
};


AudioProbe g_ap;

void audioProbeCb(void *, obs_source_t *, const struct audio_data *audio, bool)
{
    if (!audio || !audio->frames)
        return;

    g_ap.callbacks++;
    g_ap.frames += audio->frames;
    if (!g_ap.first_ts)
        g_ap.first_ts = audio->timestamp;
    g_ap.last_ts = audio->timestamp;

    int planes = 0;
    for (int p = 0; p < MAX_AV_PLANES; p++) {
        if (!audio->data[p])
            continue;
        planes++;
        // AUDIO_FORMAT_FLOAT_PLANARobs.c:1630 plane  float
        const float *f = reinterpret_cast<const float *>(audio->data[p]);
        for (uint32_t i = 0; i < audio->frames; i++) {
            const float v = f[i] < 0.0f ? -f[i] : f[i];
            if (v > g_ap.peak)
                g_ap.peak = v;
        }
    }
    if (planes > g_ap.planes)
        g_ap.planes = planes;
}
} // namespace

QString runObsAudioSmoke()
{
    Smoke s;
    s.add(QStringLiteral("===  A1AAudio   libobs  ==="));

    QString root;
    const bool prepared = prepareRoot(s, &root);
    bool started = false;

    if (prepared) {
        stagePlugins(s, root);
        base_set_log_handler(libobsLog, nullptr);
        started = obs_startup("en-US", nullptr, nullptr);
        if (!started)
            s.fail(QStringLiteral("obs_startup  false logcat -s OBS-libobs"));
    }

    if (!started) {
        s.add(QStringLiteral("=== A1 startup ==="));
        for (const QString &l : s.lines)
            SMK("%s", l.toUtf8().constData());
        return s.lines.join('\n');
    }

    // --- 1.  ---
    obs_load_all_modules();
    obs_post_load_modules();

    const QStringList srcTypes = enumTypeIds(obs_enum_source_types);
    const bool registered = srcTypes.contains("android_audio_input");
    s.add(QStringLiteral("%1 android_audio_input  = %2")
              .arg(srcTypes.size())
              .arg(registered ? "true" : "false"));
    if (!registered)
        s.fail(QStringLiteral("android-audio  android_audio_input"));

    // --- 2. RECORD_AUDIO "English text""English text"---
#ifdef Q_OS_ANDROID
    {
        bool granted = false;
        // Qt 6.9.3 javap org.qtproject.qt.android.QtNative
        // static Context getContext() / static Activity activity()   Kotlin  context()
        QJniObject ctx;
        const char *const getters[] = {"getContext", "activity"};
        for (const char *g : getters) {
            ctx = QJniObject::callStaticObjectMethod("org/qtproject/qt/android/QtNative", g,
                                                     "()Landroid/content/Context;");
            if (ctx.isValid())
                break;
        }
        if (!ctx.isValid()) {
            s.add(QStringLiteral("RECORD_AUDIO QtNative.getContext()/activity()  Context"));
        } else {
            QJniObject perm = QJniObject::fromString(QStringLiteral("android.permission.RECORD_AUDIO"));
            const jint st = ctx.callMethod<jint>("checkSelfPermission", "(Ljava/lang/String;)I", perm.object<jstring>());
            granted = (st == 0);
            s.add(QStringLiteral("RECORD_AUDIO  = %1PackageManager  0=GRANTED / -1=DENIED")
                      .arg(granted ? QStringLiteral("GRANTED") : QStringLiteral("DENIED")));
        }
    }
#else
    s.add(QStringLiteral("RECORD_AUDIO  Android"));
#endif

    // --- 3. libobs ---
    struct obs_audio_info ai = {};
    ai.samples_per_sec = 48000;
    ai.speakers = SPEAKERS_STEREO;

    const bool audio_ok = obs_reset_audio(&ai);
    s.add(QStringLiteral("obs_reset_audio(48000, SPEAKERS_STEREO) → %1").arg(audio_ok ? "true" : "false"));
    if (!audio_ok)
        s.fail(QStringLiteral("libobs"));

    // --- 3b.  activate ---
    struct obs_video_info ovi = {};
    ovi.graphics_module = "libobs-opengl";
    ovi.fps_num = 30;
    ovi.fps_den = 1;
    ovi.base_width = 320;
    ovi.base_height = 180;
    ovi.output_width = 320;
    ovi.output_height = 180;
    ovi.output_format = VIDEO_FORMAT_BGRA;
    ovi.colorspace = VIDEO_CS_DEFAULT;
    ovi.range = VIDEO_RANGE_DEFAULT;
    ovi.scale_type = OBS_SCALE_BICUBIC;
    ovi.gpu_conversion = false;

    const int vrc = obs_reset_video(&ovi);
    s.add(QStringLiteral("obs_reset_video(320x180@30) → %1").arg(videoErrName(vrc)));
    if (vrc != OBS_VIDEO_SUCCESS)
        s.fail(QStringLiteral("tick activate"));

    // --- 4.  +  +  ---
    obs_source_t *src = obs_source_create("android_audio_input", "aaudio-probe", nullptr, nullptr);
    if (!src) {
        s.fail(QStringLiteral("obs_source_create(android_audio_input)"));
    } else {
        g_ap = AudioProbe();
        obs_source_add_audio_capture_callback(src, audioProbeCb, nullptr);
        obs_set_output_source(0, src);

        // activate  tick  obs_set_output_source
        QThread::msleep(400);
        s.add(QStringLiteral("tick active=%1 showing=%2 enabled=%3")
                  .arg(obs_source_active(src) ? "true" : "false")
                  .arg(obs_source_showing(src) ? "true" : "false")
                  .arg(obs_source_enabled(src) ? "true" : "false"));

        // 4  500 ms
        for (int i = 0; i < 40 && g_ap.frames == 0; i++)
            QThread::msleep(100);
        QThread::msleep(500);

        const double seconds = (double) g_ap.frames / 48000.0;
        const double ts_span_ms = (g_ap.last_ts > g_ap.first_ts) ? (double) (g_ap.last_ts - g_ap.first_ts) / 1e6 : 0.0;
        s.add(QStringLiteral("AAudio %1  / %2   %3 ms / plane=%4 /  %5 /  %6 ms")
                  .arg(g_ap.callbacks)
                  .arg(g_ap.frames)
                  .arg(seconds * 1000.0, 0, 'f', 1)
                  .arg(g_ap.planes)
                  .arg((double) g_ap.peak, 0, 'f', 5)
                  .arg(ts_span_ms, 0, 'f', 1));

        if (g_ap.frames == 0) {
            s.fail(QStringLiteral("AAudio  logcat -s OBS-libobs"
                                  "\"aaaudio:\"= / ="));
        } else if (g_ap.peak <= 0.0001f) {
            // Android
            s.add(QStringLiteral("0   DENIED"
                                 "GRANTED"));
        }

        // deactivate
        obs_set_output_source(0, nullptr);
        obs_source_remove_audio_capture_callback(src, audioProbeCb, nullptr);
        obs_source_release(src);
        s.add(QStringLiteral("deactivate  +  + release"));
    }

    obs_shutdown();
    s.add(QStringLiteral("obs_shutdown"));
    base_set_log_handler(nullptr, nullptr);

    s.add(s.ok ? QStringLiteral("=== A1   AAudio  libobs  ===")
               : QStringLiteral("=== A1  ==="));

    for (const QString &l : s.lines)
        SMK("%s", l.toUtf8().constData());
    return s.lines.join('\n');
}

// ---------------------------------------------------------------------------
// 2  A2USB fd
//
// 2  1 USB  2 USB Webcam
// Java  UsbManager  openDevice()  UsbDeviceConnection.getFileDescriptor()
// int fd  native  libusb_wrap_sys_device()libusb  Android  root
// libuvc 0.0.7  uvc_wrap() usb_fd
//
// OTG  MuMu ****
// a)  libusb/libuvc/libjpeg  .so  Android 15  dlopen
// b) Java  UsbManager  0
// c)  fd
// fd = 0     "Java"
// fd = -1    Java  getFileDescriptor() /
// libusb
// -1  libusb  NOT_SUPPORTED
// "English text""fd" bug
// fd =  usbfs  fd   libusb
// "libusb"
// d)
// "uvc: uvc_init  -1 (I/O error)" libusb
// usbfs  uvc_wrap
// ---------------------------------------------------------------------------

namespace {
struct UsbCase {
    bool created = false;
    int w = 0, h = 0;
    bool sawIdle = false;
    bool sawBadFd = false;
    bool sawWrap = false;
    bool sawInitFail = false;
};

// android_video_input  activate
// obs API  logRingHas
UsbCase runUsbFdCase(Smoke &s, const char *tag, qint64 fd)
{
    UsbCase r;

    obs_data_t *st = obs_data_create();
    obs_data_set_int(st, "usb_fd", fd);
    obs_data_set_int(st, "width", 640);
    obs_data_set_int(st, "height", 480);
    obs_data_set_int(st, "fps", 30);
    obs_data_set_string(st, "video_format", "yuyv");

    logRingReset();

    obs_source_t *src = obs_source_create("android_video_input", tag, st, nullptr);
    obs_data_release(st);
    if (!src) {
        s.fail(QStringLiteral("%1: obs_source_create fd=%2").arg(tag).arg(fd));
        return r;
    }
    r.created = true;

    obs_set_output_source(0, src);
    QThread::msleep(700); // activate  tick ， set_output_source

    r.w = obs_source_get_width(src);
    r.h = obs_source_get_height(src);
    r.sawIdle = logRingHas("USB fd");
    r.sawBadFd = logRingHas("fd"); // 2-3 ，
    r.sawWrap = logRingHas("uvc_wrap(");
    r.sawInitFail = logRingHas("uvc_init");

    obs_set_output_source(0, nullptr);
    obs_source_release(src);
    QThread::msleep(150);
    return r;
}

void reportUsbCase(Smoke &s, const char *tag, qint64 fd, const UsbCase &r)
{
    s.add(QStringLiteral("%1fd=%2=%3 =%4x%5 =%6 fd=%7  uvc_wrap=%8 uvc_init =%9")
              .arg(tag)
              .arg(fd)
              .arg(r.created ? "ok" : "NULL")
              .arg(r.w)
              .arg(r.h)
              .arg(r.sawIdle ? "English text" : "English text")
              .arg(r.sawBadFd ? "English text" : "English text")
              .arg(r.sawWrap ? "English text" : "English text")
              .arg(r.sawInitFail ? "English text" : "English text"));
}

/* A3 fd libobs
 * "English text" obs API  */
struct UsbBridgeCase {
    bool created = false;
    int w = 0, h = 0;
    bool sawNoBus = false;    // "USB"
    bool sawNotListed = false; // "USB"
    bool sawBusFd = false;    // "English text"
    bool sawIdle = false;
    bool sawBadFd = false;
    bool sawWrap = false;
};

UsbBridgeCase runUsbDeviceCase(Smoke &s, const char *tag, const QString &device)
{
    UsbBridgeCase r;

    obs_data_t *st = obs_data_create();
    obs_data_set_string(st, "usb_device", device.toUtf8().constData());
    obs_data_set_int(st, "width", 640);
    obs_data_set_int(st, "height", 480);
    obs_data_set_int(st, "fps", 30);
    obs_data_set_string(st, "video_format", "yuyv");

    logRingReset();

    obs_source_t *src = obs_source_create("android_video_input", tag, st, nullptr);
    obs_data_release(st);
    if (!src) {
        s.fail(QStringLiteral("%1: obs_source_create usb_device=%2").arg(tag).arg(device));
        return r;
    }
    r.created = true;

    obs_set_output_source(0, src);
    QThread::msleep(700); // activate  tick

    r.w = obs_source_get_width(src);
    r.h = obs_source_get_height(src);
    r.sawNoBus = logRingHas("USB");
    r.sawNotListed = logRingHas("USB");
    r.sawBusFd = logRingHas("English text");
    r.sawIdle = logRingHas("USB fd");
    r.sawBadFd = logRingHas("fd");
    r.sawWrap = logRingHas("uvc_wrap(");

    obs_set_output_source(0, nullptr);
    obs_source_release(src);
    QThread::msleep(150);
    return r;
}
} // namespace

QString runObsUsbSmoke()
{
    Smoke s;
    s.add(QStringLiteral("=== USB  A2fd  + android-capture  ==="));

    QString root;
    const bool prepared = prepareRoot(s, &root);
    bool started = false;

    if (prepared) {
        stagePlugins(s, root);
        base_set_log_handler(libobsLog, nullptr);
        started = obs_startup("en-US", nullptr, nullptr);
        if (!started)
            s.fail(QStringLiteral("obs_startup  false logcat -s OBS-libobs"));
    }

    if (!started) {
        s.add(QStringLiteral("=== A2 startup ==="));
        for (const QString &l : s.lines)
            SMK("%s", l.toUtf8().constData());
        return s.lines.join('\n');
    }

    // --- 1.  ---
    obs_load_all_modules();
    obs_post_load_modules();

    const QStringList srcTypes = enumTypeIds(obs_enum_source_types);
    const bool registered = srcTypes.contains("android_video_input");
    s.add(QStringLiteral("%1 android_video_input  = %2")
              .arg(srcTypes.size())
              .arg(registered ? "true" : "false"));
    if (!registered)
        s.fail(QStringLiteral("android-capture  android_video_input   dlopen"
                              "obs_module_load  libusb/libuvc/libjpeg"));

    // --- 2. Java  UsbManager fd ---
    int usbDevices = -1;
#ifdef Q_OS_ANDROID
    {
        // Qt 6.9.3 A1  javap QtNative.getContext() / activity()
        QJniObject ctx;
        const char *const getters[] = {"getContext", "activity"};
        for (const char *g : getters) {
            ctx = QJniObject::callStaticObjectMethod("org/qtproject/qt/android/QtNative", g,
                                                     "()Landroid/content/Context;");
            if (ctx.isValid())
                break;
        }
        if (!ctx.isValid()) {
            s.fail(QStringLiteral("ContextUsbManager"));
        } else {
            QJniObject pkgMgr = ctx.callObjectMethod("getPackageManager",
                                                     "()Landroid/content/pm/PackageManager;");
            if (pkgMgr.isValid()) {
                QJniObject feat = QJniObject::fromString(QStringLiteral("android.hardware.usb.host"));
                const jboolean has = pkgMgr.callMethod<jboolean>("hasSystemFeature", "(Ljava/lang/String;)Z",
                                                              feat.object<jstring>());
                s.add(QStringLiteral("hasSystemFeature(android.hardware.usb.host) = %1").arg(has ? "true" : "false"));
            }

            QJniObject svcName = QJniObject::fromString(QStringLiteral("usb"));
            QJniObject usbMgr = ctx.callObjectMethod("getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;",
                                                     svcName.object<jstring>());
            if (!usbMgr.isValid()) {
                s.fail(QStringLiteral("getSystemService(USB_SERVICE)"));
            } else {
                QJniObject list = usbMgr.callObjectMethod("getDeviceList", "()Ljava/util/HashMap;");
                if (!list.isValid()) {
                    s.fail(QStringLiteral("getDeviceList()"));
                } else {
                    usbDevices = list.callMethod<jint>("size", "()I");
                    s.add(QStringLiteral("UsbManager  USB  = %1").arg(usbDevices));

                    if (usbDevices > 0) {
                        // +  2  3  +
                        // Iterator  toArrayQt 6.9
                        // QJniObject  getObjectElement QJniArray
                        QJniObject keys = list.callObjectMethod("keySet", "()Ljava/util/Set;");
                        QJniObject it = keys.callObjectMethod("iterator", "()Ljava/util/Iterator;");
                        if (!it.isValid()) {
                            s.add(QStringLiteral("keySet()/iterator()"));
                        } else {
                            for (int i = 0; i < 8 && it.callMethod<jboolean>("hasNext", "()Z"); i++) {
                                QJniObject name = it.callObjectMethod("next", "()Ljava/lang/Object;");
                                const QString devName = name.toString();
                                QJniObject dev = list.callObjectMethod(
                                    "get", "(Ljava/lang/Object;)Ljava/lang/Object;", name.object<jobject>());
                                if (!dev.isValid()) {
                                    s.add(QStringLiteral("[%1] = %2get() vid/pid")
                                              .arg(i)
                                              .arg(devName));
                                    continue;
                                }
                                const jint vid = dev.callMethod<jint>("getVendorId", "()I");
                                const jint pid = dev.callMethod<jint>("getProductId", "()I");
                                const jboolean perm = usbMgr.callMethod<jboolean>(
                                    "hasPermission", "(Landroid/hardware/usb/UsbDevice;)Z", dev.object<jobject>());
                                s.add(QStringLiteral("[%1] = %2  vid:pid=%3:%4  hasPermission=%5")
                                          .arg(i)
                                          .arg(devName)
                                          .arg(vid, 4, 16, QLatin1Char('0'))
                                          .arg(pid, 4, 16, QLatin1Char('0'))
                                          .arg(perm ? "true" : "false"));
                            }
                        }
                    }
                }
            }
        }
    }
#else
    s.add(QStringLiteral("UsbManager  Android"));
#endif

    if (usbDevices == 0)
        s.add(QStringLiteral("USB   2-1b USB  / 2-2"
                             "OTG  plan.md 8.8  10"));

    // --- 3.  tick  activateA1 ---
    struct obs_video_info ovi = {};
    ovi.graphics_module = "libobs-opengl";
    ovi.fps_num = 30;
    ovi.fps_den = 1;
    ovi.base_width = 320;
    ovi.base_height = 180;
    ovi.output_width = 320;
    ovi.output_height = 180;
    ovi.output_format = VIDEO_FORMAT_BGRA;
    ovi.colorspace = VIDEO_CS_DEFAULT;
    ovi.range = VIDEO_RANGE_DEFAULT;
    ovi.scale_type = OBS_SCALE_BICUBIC;
    ovi.gpu_conversion = false;

    const int vrc = obs_reset_video(&ovi);
    s.add(QStringLiteral("obs_reset_video(320x180@30) → %1").arg(videoErrName(vrc)));
    if (vrc != OBS_VIDEO_SUCCESS)
        s.fail(QStringLiteral("tick activate  fd"));

    if (vrc == OBS_VIDEO_SUCCESS) {
        // usbfs  fd libusb
        // ioctl "English text""English text"
        const int bogus = ::open("/dev/null", O_RDONLY);
        s.add(QStringLiteral("logcat -s OBS-libobs"));

        const UsbCase idle = runUsbFdCase(s, "usb-idle", 0);
        reportUsbCase(s, "English text", 0, idle);

        const UsbCase neg = runUsbFdCase(s, "usb-negfd", -1);
        reportUsbCase(s, "fd=-1 ", -1, neg);

        const UsbCase junk = runUsbFdCase(s, "usb-junkfd", bogus);
        reportUsbCase(s, "/dev/null", bogus, junk);

        if (bogus >= 0)
            ::close(bogus);

        // fd=0 libusb
        if (!idle.created || !idle.sawIdle)
            s.fail(QStringLiteral("fd=0 =%1 =%2 activate")
                       .arg(idle.created ? "ok" : "NULL")
                       .arg(idle.sawIdle ? "English text" : "English text"));
        if (idle.sawBadFd || idle.sawInitFail)
            s.fail(QStringLiteral("fd=0  fd / libusb"));
        if (idle.w != 0 || idle.h != 0)
            s.fail(QStringLiteral("fd=0  %1x%2").arg(idle.w).arg(idle.h));

        // fd=-1"English text" libusb
        if (!neg.created || !neg.sawBadFd)
            s.fail(QStringLiteral("fd=-1  fd （=%1 =%2）—— Java ' fd'")
                       .arg(neg.created ? "ok" : "NULL")
                       .arg(neg.sawBadFd ? "English text" : "English text"));
        if (neg.sawIdle || neg.sawWrap || neg.sawInitFail)
            s.fail(QStringLiteral("fd=-1  libusb"));
        if (neg.w != 0)
            s.fail(QStringLiteral("fd=-1"));

        // fd=/dev/null usbfs "
        // libusb "uvc_wrap  uvc_init
        if (!junk.sawWrap && !junk.sawInitFail)
            s.fail(QStringLiteral("fd=/dev/null  uvc    libusb/uvc"));
        if (junk.w != 0)
            s.fail(QStringLiteral("fd=/dev/null"));

        if (junk.sawInitFail && !junk.sawWrap)
            s.add(QStringLiteral("libusb_init  usbfs"
                                 "uvc_wrap ****"));
    }

    obs_shutdown();
    s.add(QStringLiteral("obs_shutdown  deactivate"));
    base_set_log_handler(nullptr, nullptr);

    s.add(s.ok ? QStringLiteral("=== A2    USB fd  ===")
               : QStringLiteral("=== A2  ==="));

    for (const QString &l : s.lines)
        SMK("%s", l.toUtf8().constData());
    return s.lines.join('\n');
}

// ---------------------------------------------------------------------------
// 2  A3USB  +  +
//
// A2 "fd"A3 "fd  Java"
//   Java ObsUsbHost（UsbManager / BroadcastReceiver）
// obs_usb_host.cppQJniObject
// libobs obs_android_usb_*
// android-capture  fd
// plan.md 8.8  10 "
// "English text""
// JavarequestPermission()/openFd()  -1
// libobsobs-android.c
// uvc-input.c  uvc_bridge_acquire
// ---------------------------------------------------------------------------

QString runObsUsbHostSmoke()
{
    Smoke s;
    QString detail;
    s.add(QStringLiteral("=== USB  A3Java  + libobs  +  +  fd ==="));

    const char *const bogus = "/dev/bus/usb/999/999"; // ，

    // --- 0.  Android  looper
    // ---
    bool onMainLooper = false;
#ifdef Q_OS_ANDROID
    {
        const QJniObject mainL = QJniObject::callStaticObjectMethod("android/os/Looper", "getMainLooper",
                                                                    "()Landroid/os/Looper;");
        const QJniObject myL = QJniObject::callStaticObjectMethod("android/os/Looper", "myLooper",
                                                                  "()Landroid/os/Looper;");
        onMainLooper = mainL.isValid() && myL.isValid() && myL.object<jobject>() == mainL.object<jobject>();
    }
#endif
    s.add(QStringLiteral("Looper.myLooper() %1 getMainLooper()  %2")
              .arg(onMainLooper ? "==" : "!=")
              .arg(onMainLooper ? "looper" : "English text"));

    // --- 1. "English text""English text" ---
    struct obs_android_usb_device devs[8];
    const bool readyBefore = obs_android_usb_ready();
    const int enumBefore = obs_android_usb_enum_devices(devs, 8);
    const int openBefore = obs_android_usb_open(bogus);
    const int permBefore = obs_android_usb_request_permission(bogus);
    obs_android_usb_close(-1); //  no-op
    obs_android_usb_close(0);
    s.add(QStringLiteral("ready=%1 enum=%2 open=%3 requestPermission=%4 false / -1 / -1 / -1")
              .arg(readyBefore ? "true" : "false")
              .arg(enumBefore)
              .arg(openBefore)
              .arg(permBefore));
    if (readyBefore || enumBefore != -1 || openBefore != -1 || permBefore != -1)
        s.fail(QStringLiteral("English text"));

    // --- 2.  ---
    const bool installed = obsUsbHostInstall(&detail);
    const bool readyAfter = obs_android_usb_ready();
    s.add(QStringLiteral("obsUsbHostInstall  %1%2 ready=%3")
              .arg(installed ? "true" : "false")
              .arg(detail)
              .arg(readyAfter ? "true" : "false"));
    if (installed != readyAfter)
        s.fail(QStringLiteral("install=%1  obs_android_usb_ready=%2")
                   .arg(installed ? "true" : "false")
                   .arg(readyAfter ? "true" : "false"));

    // --- 3. libobs  +  ---
    QString root;
    bool started = false;
    if (prepareRoot(s, &root)) {
        stagePlugins(s, root);
        base_set_log_handler(libobsLog, nullptr);
        started = obs_startup("en-US", nullptr, nullptr);
        if (!started)
            s.fail(QStringLiteral("obs_startup  false logcat -s OBS-libobs"));
    }
    if (!started) {
        s.add(QStringLiteral("=== A3 startup ==="));
        for (const QString &l : s.lines)
            SMK("%s", l.toUtf8().constData());
        return s.lines.join('\n');
    }

    obs_load_all_modules();
    obs_post_load_modules();

    const bool registered = enumTypeIds(obs_enum_source_types).contains("android_video_input");
    s.add(QStringLiteral("android_video_input  = %1").arg(registered ? "true" : "false"));
    if (!registered)
        s.fail(QStringLiteral("fd"));

    struct obs_video_info ovi = {};
    ovi.graphics_module = "libobs-opengl";
    ovi.fps_num = 30;
    ovi.fps_den = 1;
    ovi.base_width = 320;
    ovi.base_height = 180;
    ovi.output_width = 320;
    ovi.output_height = 180;
    ovi.output_format = VIDEO_FORMAT_BGRA;
    ovi.colorspace = VIDEO_CS_DEFAULT;
    ovi.range = VIDEO_RANGE_DEFAULT;
    ovi.scale_type = OBS_SCALE_BICUBIC;
    ovi.gpu_conversion = false;

    const int vrc = obs_reset_video(&ovi);
    s.add(QStringLiteral("obs_reset_video(320x180@30) → %1").arg(videoErrName(vrc)));
    if (vrc != OBS_VIDEO_SUCCESS)
        s.fail(QStringLiteral("activate fd"));

    // --- 4. Java receiver  ---
    ObsUsbHostStatus hs;
    const bool q = obsUsbHostQuery(&hs, &detail);
    s.add(QStringLiteral("obsUsbHostQuery  %1Java installed=%2 =%3 =%4 =%5"
                         "lastAction=%6 lastPermission=%7（%8）")
              .arg(q ? "ok" : "FAIL")
              .arg(hs.javaInstalled ? "true" : "false")
              .arg(hs.devices)
              .arg(hs.connections)
              .arg(hs.hotplugEvents)
              .arg(hs.lastAction.isEmpty() ? QStringLiteral("<>") : hs.lastAction)
              .arg(hs.lastPermissionResult.isEmpty() ? QStringLiteral("<>") : hs.lastPermissionResult)
              .arg(detail));
    if (!q)
        s.fail(QStringLiteral("Java   ObsUsbHost  install"));

    const int n = obs_android_usb_enum_devices(devs, 8);
    s.add(QStringLiteral("obs_android_usb_enum_devices  %1").arg(n));
    for (int i = 0; i < n; i++)
        s.add(QStringLiteral("  [%1] '%2' / '%3' / =%4")
                  .arg(i)
                  .arg(QString::fromUtf8(devs[i].name))
                  .arg(QString::fromUtf8(devs[i].label))
                  .arg(devs[i].has_permission ? QStringLiteral("English text") : QStringLiteral("English text")));
    if (n != hs.devices)
        s.fail(QStringLiteral("Java %1 vs %2").arg(n).arg(hs.devices));

    // --- 5. UI  obs_get_source_properties ---
    auto dumpProps = [&s](const char *when, QString *firstValue) -> size_t {
        obs_properties_t *props = obs_get_source_properties("android_video_input");
        obs_property_t *dp = props ? obs_properties_get(props, "usb_device") : nullptr;
        if (!dp) {
            s.fail(QStringLiteral("%1 usb_device get_properties").arg(when));
            if (props)
                obs_properties_destroy(props);
            return 0;
        }
        const size_t cnt = obs_property_list_item_count(dp);
        s.add(QStringLiteral("%1usb_device  %2").arg(when).arg(cnt));
        for (size_t i = 0; i < cnt; i++)
            s.add(QStringLiteral("    [%1] ='%2'='%3'")
                      .arg(i)
                      .arg(QString::fromUtf8(obs_property_list_item_string(dp, i)))
                      .arg(QString::fromUtf8(obs_property_list_item_name(dp, i))));
        if (firstValue && cnt > 0)
            *firstValue = QString::fromUtf8(obs_property_list_item_string(dp, 0));
        obs_properties_destroy(props);
        return cnt;
    };

    QString firstValue;
    const size_t itemsOn = dumpProps("English text", &firstValue);
    const size_t wantItems = (n > 0) ? (size_t) n + 1 : 1; // “”
    if (itemsOn != wantItems)
        s.fail(QStringLiteral("%1   %2 %3")
                   .arg(itemsOn)
                   .arg(wantItems)
                   .arg(n));
    if (n > 0 && firstValue != QString::fromUtf8(devs[0].name))
        s.fail(QStringLiteral(" '%1'English text'%2' —— ")
                   .arg(firstValue)
                   .arg(QString::fromUtf8(devs[0].name)));

    // --- 6.  onReceive ---
    {
        const int ev0 = hs.hotplugEvents;
        const bool sent = obsUsbHostSendTestHotplug(&detail);
        s.add(QStringLiteral("sendTestHotplug → %1：%2").arg(sent ? "true" : "false").arg(detail));
        ObsUsbHostStatus hs2;
        QThread::msleep(600); //
        const bool q2 = obsUsbHostQuery(&hs2, &detail);
        s.add(QStringLiteral("%1  %2lastAction=%3query=%4 %5")
                  .arg(ev0)
                  .arg(q2 ? hs2.hotplugEvents : -1)
                  .arg(q2 ? (hs2.lastAction.isEmpty() ? QStringLiteral("<>") : hs2.lastAction)
                          : QStringLiteral("<>"))
                  .arg(q2 ? "ok" : "FAIL")
                  .arg(detail));
        if (!sent)
            s.fail(QStringLiteral("install  Context"));
        else if (q2 && hs2.hotplugEvents > ev0)
            s.add(QStringLiteral("receiver onReceive  dropDisconnected"));
        else if (onMainLooper)
            s.add(QStringLiteral("looper"
                                 "plan.md 3"));
        else
            s.fail(QStringLiteral("registerReceiver/IntentFilter/ action"));
    }

    // --- 7.  fd ---
    if (vrc == OBS_VIDEO_SUCCESS) {
        if (n > 0) {
            for (int i = 0; i < n; i++) {
                const UsbBridgeCase c = runUsbDeviceCase(s, "usb-real", QString::fromUtf8(devs[i].name));
                s.add(QStringLiteral("  [%1] '%2'： fd=%3 ()=%4 =%5 =%6x%7  uvc_wrap=%8")
                          .arg(i)
                          .arg(QString::fromUtf8(devs[i].name))
                          .arg(c.sawBusFd ? "English text" : "English text")
                          .arg(c.sawIdle ? "English text" : "English text")
                          .arg(c.sawNotListed ? "English text" : "English text")
                          .arg(c.w)
                          .arg(c.h)
                          .arg(c.sawWrap ? "English text" : "English text"));
                if (!c.sawBusFd && !c.sawIdle)
                    s.fail(QStringLiteral(" '%1'  fd “” —— ").arg(QString::fromUtf8(devs[i].name)));
                if (devs[i].has_permission && !c.sawBusFd)
                    s.fail(QStringLiteral("fd  openFd"));
            }
        } else {
            s.add(QStringLiteral("0  USB   fd  OTG"));
        }

        const UsbBridgeCase gone = runUsbDeviceCase(s, "usb-gone", QString::fromLatin1(bogus));
        s.add(QStringLiteral("=%1 =%2 fd=%3  uvc_wrap=%4 =%5x%6")
                  .arg(gone.sawNotListed ? "English text" : "English text")
                  .arg(gone.sawIdle ? "English text" : "English text")
                  .arg(gone.sawBadFd ? "English text" : "English text")
                  .arg(gone.sawWrap ? "English text" : "English text")
                  .arg(gone.w)
                  .arg(gone.h));
        if (!gone.sawNotListed)
            s.fail(QStringLiteral("USB"));
        if (!gone.sawIdle)
            s.fail(QStringLiteral("English text"));
        if (gone.sawWrap || gone.w != 0)
            s.fail(QStringLiteral("libusb    fd"));


        obsUsbHostUninstall();
        const UsbBridgeCase nobus = runUsbDeviceCase(s, "usb-nobus", QString::fromLatin1(bogus));
        const size_t itemsOff = dumpProps("English text", nullptr);
        s.add(QStringLiteral("=%1 =%2 =%3")
                  .arg(nobus.sawNoBus ? "English text" : "English text")
                  .arg(nobus.sawNotListed ? "English text" : "English text")
                  .arg(itemsOff));
        if (!nobus.sawNoBus)
            s.fail(QStringLiteral("USB"));
        if (nobus.sawNotListed || nobus.sawWrap || nobus.w != 0)
            s.fail(QStringLiteral("/libusb"));
        if (itemsOff != 1)
            s.fail(QStringLiteral("1  %1").arg(itemsOff));
    }

    obs_shutdown();
    obsUsbHostUninstall(); // ： libobs
    s.add(QStringLiteral("obs_shutdown +"));
    base_set_log_handler(nullptr, nullptr);

    s.add(s.ok ? QStringLiteral("=== A3   Java /libobs // fd  ===")
               : QStringLiteral("=== A3  ==="));

    for (const QString &l : s.lines)
        SMK("%s", l.toUtf8().constData());
    return s.lines.join('\n');
}

// ---------------------------------------------------------------------------
// 2  A4 +  + /MMAP
//
// A3 Java   libobs

// 1) A3  0  USB "
// setDeviceId  AAudio  id  "****

// 2)  fd AAudio  device_id
// device_id=0 AAudio  id
// Java Java  /  / AAudio
// id
//
// MMAP  API 36  API 35 dlsym

// ---------------------------------------------------------------------------

namespace {

// "="  AAudio  obs API
// A4 "id""id"
bool logRingInt(const char *prefix, long long *out)
{
    const int head = g_logRingHead.load(std::memory_order_relaxed);
    for (int i = 0; i < (head < LOG_RING_N ? head : LOG_RING_N); i++) {
        const char *p = strstr(g_logRing[i], prefix);
        if (!p)
            continue;
        p += strlen(prefix);
        char *end = nullptr;
        const long long v = strtoll(p, &end, 10);
        if (end != p) {
            *out = v;
            return true;
        }
    }
    return false;
}

// needle "vs"
// sharing/perf/mmap
QString logRingLine(const char *needle)
{
    const int head = g_logRingHead.load(std::memory_order_relaxed);
    for (int i = 0; i < (head < LOG_RING_N ? head : LOG_RING_N); i++) {
        if (strstr(g_logRing[i], needle))
            return QString::fromUtf8(g_logRing[i]);
    }
    return QString();
}

struct AudioCase {
    bool created = false;
    int callbacks = 0;
    quint64 frames = 0;
    float peak = 0.0f;
    bool sawOpened = false;
    bool sawDefault = false;    // "="
    bool sawConfirmed = false;  // "English text"
    bool sawNoBus = false;      // "English text"
    bool sawNotListed = false;  // "English text"
    long long actualId = -1;    // AAudio  device_id
    long long xrun = -1;
    QString openLine;
    QString failLine;
    QString mmapTry; //  AAudio_setMMapPolicy ：，"English text"
    QString mmapProbe; //  pthread_once ；（5  / 2 ，），
};

// android_audio_input  libobs
// A4  ""
AudioCase runAudioDeviceCase(Smoke &s, const char *tag, qint64 device_id, const char *sharing, const char *perf,
                             const char *mmap)
{
    AudioCase r;

    obs_data_t *st = obs_data_create();
    obs_data_set_int(st, "device_id", device_id);
    obs_data_set_int(st, "sample_rate", 48000);
    obs_data_set_int(st, "channels", 2);
    obs_data_set_string(st, "input_preset", "generic");
    if (sharing && *sharing)
        obs_data_set_string(st, "sharing_mode", sharing);
    if (perf && *perf)
        obs_data_set_string(st, "performance_mode", perf);
    if (mmap && *mmap)
        obs_data_set_string(st, "mmap_policy", mmap);

    logRingReset();

    obs_source_t *src = obs_source_create("android_audio_input", tag, st, nullptr);
    obs_data_release(st);
    if (!src) {
        s.fail(QStringLiteral("%1: obs_source_create device_id=%2").arg(tag).arg(device_id));
        return r;
    }
    r.created = true;

    g_ap = AudioProbe();
    obs_source_add_audio_capture_callback(src, audioProbeCb, nullptr);
    obs_set_output_source(0, src);

    // activate  tick  2.5  300 ms
    for (int i = 0; i < 25 && g_ap.frames == 0; i++)
        QThread::msleep(100);
    QThread::msleep(300);

    r.callbacks = g_ap.callbacks;
    r.frames = g_ap.frames;
    r.peak = g_ap.peak;
    r.sawOpened = logRingHas("English text");
    r.sawDefault = logRingHas("=");
    r.sawConfirmed = logRingHas("English text");
    r.sawNoBus = logRingHas("English text");
    r.sawNotListed = logRingHas("English text");
    logRingInt("device_id=", &r.actualId);
    logRingInt("xrun=", &r.xrun);
    r.openLine = logRingLine("English text");
    r.failLine = logRingLine("English text");
    r.mmapTry = logRingLine("AAudio_setMMapPolicy");
    r.mmapProbe = logRingLine("MMAP");

    obs_set_output_source(0, nullptr);
    obs_source_remove_audio_capture_callback(src, audioProbeCb, nullptr);
    obs_source_release(src);
    // EXCLUSIVE
    // "English text"
    QThread::msleep(400);
    return r;
}

void reportAudioCase(Smoke &s, const char *tag, const AudioCase &r)
{
    s.add(QStringLiteral("%1=%2 =%3 =%4 =%5 =%6 device_id=%7 xrun=%8"
                        "[=%9 =%10 =%11 =%12]")
              .arg(tag)
              .arg(r.created ? "ok" : "NULL")
              .arg(r.sawOpened ? "English text" : "English text")
              .arg(r.callbacks)
              .arg(r.frames)
              .arg((double) r.peak, 0, 'f', 5)
              .arg(r.actualId)
              .arg(r.xrun)
              .arg(r.sawDefault ? "English text" : "English text")
              .arg(r.sawConfirmed ? "English text" : "English text")
              .arg(r.sawNoBus ? "English text" : "English text")
              .arg(r.sawNotListed ? "English text" : "English text"));
    if (!r.openLine.isEmpty())
        s.add(QStringLiteral("%1").arg(r.openLine));
    if (!r.failLine.isEmpty())
        s.add(QStringLiteral("%1").arg(r.failLine));
    if (!r.mmapTry.isEmpty())
        s.add(QStringLiteral("MMAP %1").arg(r.mmapTry));
}

} // namespace

QString runObsAudioHostSmoke()
{
    Smoke s;
    QString detail;
    s.add(QStringLiteral("===  A4Java  + libobs  +  +  + /MMAP ==="));

    constexpr int MAXD = 16; //  ObsAudioHost.MAX_ENTRIES AUDIO_DEV_MAX

    // --- 0. AudioDeviceCallback  Handler

    // A3 ---
    bool onMainLooper = false;
#ifdef Q_OS_ANDROID
    {
        const QJniObject mainL = QJniObject::callStaticObjectMethod("android/os/Looper", "getMainLooper",
                                                                    "()Landroid/os/Looper;");
        const QJniObject myL = QJniObject::callStaticObjectMethod("android/os/Looper", "myLooper",
                                                                  "()Landroid/os/Looper;");
        onMainLooper = mainL.isValid() && myL.isValid() && myL.object<jobject>() == mainL.object<jobject>();
    }
#endif
    s.add(QStringLiteral("Looper.myLooper() %1 getMainLooper()  %2")
              .arg(onMainLooper ? "==" : "!=")
              .arg(onMainLooper ? "/ looper" : "English text"));

    // --- 1. "English text" ---
    struct obs_android_audio_device devs[MAXD];
    const bool readyBefore = obs_android_audio_ready();
    const int enumBefore = obs_android_audio_enum_devices(devs, MAXD);
    const bool permBefore = obs_android_audio_has_permission();
    const int enumNull = obs_android_audio_enum_devices(nullptr, MAXD);
    const int enumZero = obs_android_audio_enum_devices(devs, 0);
    s.add(QStringLiteral("ready=%1 enum=%2 has_permission=%3 enum(NULL)=%4 enum(max=0)=%5"
                         "false / -1 / false / -1 / -1")
              .arg(readyBefore ? "true" : "false")
              .arg(enumBefore)
              .arg(permBefore ? "true" : "false")
              .arg(enumNull)
              .arg(enumZero));
    if (readyBefore || enumBefore != -1 || permBefore || enumNull != -1 || enumZero != -1)
        s.fail(QStringLiteral("\"\"\"\""));

    // --- 2.  install  ready  ---
    const bool installed = obsAudioHostInstall(&detail);
    const bool readyAfter = obs_android_audio_ready();
    s.add(QStringLiteral("obsAudioHostInstall  %1%2 ready=%3")
              .arg(installed ? "true" : "false")
              .arg(detail)
              .arg(readyAfter ? "true" : "false"));
    if (installed != readyAfter)
        s.fail(QStringLiteral("install=%1  obs_android_audio_ready=%2")
                   .arg(installed ? "true" : "false")
                   .arg(readyAfter ? "true" : "false"));

    // --- 3. libobs  +  ---
    QString root;
    bool started = false;
    if (prepareRoot(s, &root)) {
        stagePlugins(s, root);
        base_set_log_handler(libobsLog, nullptr);
        started = obs_startup("en-US", nullptr, nullptr);
        if (!started)
            s.fail(QStringLiteral("obs_startup  false logcat -s OBS-libobs"));
    }
    if (!started) {
        s.add(QStringLiteral("=== A4 startup ==="));
        for (const QString &l : s.lines)
            SMK("%s", l.toUtf8().constData());
        return s.lines.join('\n');
    }

    obs_load_all_modules();
    obs_post_load_modules();

    const bool registered = enumTypeIds(obs_enum_source_types).contains("android_audio_input");
    s.add(QStringLiteral("android_audio_input  = %1").arg(registered ? "true" : "false"));
    if (!registered)
        s.fail(QStringLiteral("English text"));

    struct obs_audio_info ai = {};
    ai.samples_per_sec = 48000;
    ai.speakers = SPEAKERS_STEREO;
    const bool audio_ok = obs_reset_audio(&ai);
    s.add(QStringLiteral("obs_reset_audio(48000, STEREO) → %1").arg(audio_ok ? "true" : "false"));
    if (!audio_ok)
        s.fail(QStringLiteral("libobs"));

    struct obs_video_info ovi = {};
    ovi.graphics_module = "libobs-opengl";
    ovi.fps_num = 30;
    ovi.fps_den = 1;
    ovi.base_width = 320;
    ovi.base_height = 180;
    ovi.output_width = 320;
    ovi.output_height = 180;
    ovi.output_format = VIDEO_FORMAT_BGRA;
    ovi.colorspace = VIDEO_CS_DEFAULT;
    ovi.range = VIDEO_RANGE_DEFAULT;
    ovi.scale_type = OBS_SCALE_BICUBIC;
    ovi.gpu_conversion = false;

    const int vrc = obs_reset_video(&ovi);
    s.add(QStringLiteral("obs_reset_video(320x180@30) → %1").arg(videoErrName(vrc)));
    if (vrc != OBS_VIDEO_SUCCESS)
        s.fail(QStringLiteral("tickactivate"));

    // --- 4. Java    ---
    ObsAudioHostStatus hs;
    const bool q = obsAudioHostQuery(&hs, &detail);
    s.add(QStringLiteral("obsAudioHostQuery  %1Java installed=%2 RECORD_AUDIO=%3 Java =%4 =%5"
                         "=%6 =%7 =%8 lastAction=%9%10")
              .arg(q ? "ok" : "FAIL")
              .arg(hs.javaInstalled ? "true" : "false")
              .arg(hs.hasPermission ? "true" : "false")
              .arg(hs.devices)
              .arg(hs.busDevices)
              .arg(hs.deviceCallbacks)
              .arg(hs.hotplugEvents)
              .arg(hs.lastCallbackOnMain == 1 ? "English text" : hs.lastCallbackOnMain == 0 ? "English text" : "English text")
              .arg(hs.lastAction.isEmpty() ? QStringLiteral("<>") : hs.lastAction)
              .arg(detail));
    if (!q)
        s.fail(QStringLiteral("Java   ObsAudioHost  install"));

    const int n = obs_android_audio_enum_devices(devs, MAXD);
    s.add(QStringLiteral("obs_android_audio_enum_devices  %1").arg(n));
    for (int i = 0; i < n; i++)
        s.add(QStringLiteral("  [%1] id=%2 type=%3 is_source=%4 product='%5' label='%6'")
                  .arg(i)
                  .arg(devs[i].id)
                  .arg(devs[i].type)
                  .arg(devs[i].is_source ? "true" : "false")
                  .arg(QString::fromUtf8(devs[i].product))
                  .arg(QString::fromUtf8(devs[i].label)));
    if (q && n != hs.devices)
        s.fail(QStringLiteral("Java  %1 vs Java %2").arg(n).arg(hs.devices));
    if (n == 0)
        s.add(QStringLiteral("0  RECORD_AUDIO"));

    // List  JNI  libobs
    {
        QStringList lst;
        int cnt = 0;
        const bool lq = obsAudioHostList(&lst, &cnt, &detail);
        s.add(QStringLiteral("obsAudioHostList  %1cnt=%2 =%3 %4")
                  .arg(lq ? "ok" : "FAIL")
                  .arg(cnt)
                  .arg(lst.size())
                  .arg(detail));
        if (lq && cnt != n)
            s.fail(QStringLiteral("List  %1 libobs  %2").arg(cnt).arg(n));
    }

    // --- 5.  ---
    // obs_properties_destroy  property  props
    // checkDeviceList"dump"
    auto checkDeviceList = [&s, &devs, n](obs_properties_t *props) -> size_t {
        obs_property_t *dp = props ? obs_properties_get(props, "device_id") : nullptr;
        if (!dp) {
            s.fail(QStringLiteral("device_id   A4"));
            return 0;
        }
        const size_t cnt = obs_property_list_item_count(dp);
        s.add(QStringLiteral("device_id  %1").arg(cnt));
        for (size_t i = 0; i < cnt; i++)
            s.add(QStringLiteral("    [%1] =%2 ='%3'")
                      .arg(i)
                      .arg(obs_property_list_item_int(dp, i))
                      .arg(QString::fromUtf8(obs_property_list_item_name(dp, i))));

        if (cnt < 1) {
            s.fail(QStringLiteral("UI"));
            return cnt;
        }
        if (obs_property_list_item_int(dp, 0) != 0)
            s.fail(QStringLiteral("0  %1 00 =")
                       .arg(obs_property_list_item_int(dp, 0)));

        // id>0  is_source  1
        int visible = 0;
        for (int i = 0; i < n; i++) {
            if (devs[i].id <= 0 || !devs[i].is_source)
                continue;
            if ((size_t)(visible + 1) >= cnt) {
                s.fail(QStringLiteral("%1 id=%2 %3").arg(i).arg(devs[i].id).arg(cnt));
                break;
            }
            const long long got = obs_property_list_item_int(dp, visible + 1);
            const QString gotName = QString::fromUtf8(obs_property_list_item_name(dp, visible + 1));
            if (got != devs[i].id)
                s.fail(QStringLiteral("%1  %2 %3  id=%4")
                           .arg(visible + 1)
                           .arg(got)
                           .arg(i)
                           .arg(devs[i].id));
            if (gotName != QString::fromUtf8(devs[i].label))
                s.fail(QStringLiteral(" %1  label ：'%2' vs '%3'")
                           .arg(visible + 1)
                           .arg(gotName)
                           .arg(QString::fromUtf8(devs[i].label)));
            visible++;
        }
        if (cnt != (size_t) visible + 1)
            s.fail(QStringLiteral("%1    %2 +  1").arg(cnt).arg(visible));
        return cnt;
    };

    size_t itemsOn = 0;
    {
        obs_properties_t *props = obs_get_source_properties("android_audio_input");
        itemsOn = checkDeviceList(props);

        struct { const char *name; size_t want; const char *firstVal; } lists[] = {
            {"sharing_mode", 2, "shared"},
            {"performance_mode", 3, "none"},
            {"mmap_policy", 4, "unspecified"},
        };
        for (auto &L : lists) {
            obs_property_t *pp = props ? obs_properties_get(props, L.name) : nullptr;
            if (!pp) {
                s.fail(QStringLiteral("%1  A4").arg(L.name));
                continue;
            }
            const size_t c = obs_property_list_item_count(pp);
            QStringList vals;
            for (size_t i = 0; i < c; i++)
                vals << QString::fromUtf8(obs_property_list_item_string(pp, i));
            s.add(QStringLiteral("%1  %2  %3").arg(L.name).arg(c).arg(vals.join(" / ")));
            if (c != L.want)
                s.fail(QStringLiteral("%1  %2   %3").arg(L.name).arg(c).arg(L.want));
            if (c > 0 && vals[0] != QLatin1String(L.firstVal))
                s.fail(QStringLiteral("%1  '%2'English text'%3' —— ")
                           .arg(L.name)
                           .arg(vals[0])
                           .arg(L.firstVal));
        }
        obs_properties_destroy(props);
    }

    // --- 6.  receiver  ---
    {
        const int ev0 = hs.hotplugEvents;
        const bool sent = obsAudioHostSendTestUpdate(&detail);
        s.add(QStringLiteral("sendTestUpdate → %1：%2").arg(sent ? "true" : "false").arg(detail));
        ObsAudioHostStatus hs2;
        QThread::msleep(600); //
        const bool q2 = obsAudioHostQuery(&hs2, &detail);
        s.add(QStringLiteral("%1  %2lastAction=%3query=%4 %5")
                  .arg(ev0)
                  .arg(q2 ? hs2.hotplugEvents : -1)
                  .arg(q2 ? (hs2.lastAction.isEmpty() ? QStringLiteral("<>") : hs2.lastAction)
                          : QStringLiteral("<>"))
                  .arg(q2 ? "ok" : "FAIL")
                  .arg(detail));
        if (!sent)
            s.fail(QStringLiteral("install  Context"));
        else if (q2 && hs2.hotplugEvents > ev0)
            s.add(QStringLiteral("receiver onReceive"));
        else if (onMainLooper)
            s.add(QStringLiteral("looper"
                                 "plan.md 3"));
        else
            s.fail(QStringLiteral("registerReceiver/IntentFilter/ action"));
    }

    if (vrc != OBS_VIDEO_SUCCESS || !registered) {
        s.add(QStringLiteral("=== A4 ==="));
        obs_shutdown();
        obsAudioHostUninstall();
        base_set_log_handler(nullptr, nullptr);
        for (const QString &l : s.lines)
            SMK("%s", l.toUtf8().constData());
        return s.lines.join('\n');
    }

    // --- 7a.  ---
    const AudioCase dflt = runAudioDeviceCase(s, "a4-default", 0, "", "", "");
    reportAudioCase(s, "device_id=0", dflt);
    if (!dflt.sawDefault)
        s.fail(QStringLiteral("device_id=0 \"\"English text"));
    if (dflt.frames == 0)
        s.fail(QStringLiteral("A1"));
    // AAudio  Java
    if (dflt.actualId > 0) {
        bool inList = false;
        for (int i = 0; i < n; i++) {
            if (devs[i].id == (int32_t) dflt.actualId)
                inList = true;
        }
        s.add(QStringLiteral("AAudio  device_id=%1%2").arg(dflt.actualId).arg(inList ? "English text" : "English text"));
        if (!inList)
            s.fail(QStringLiteral("AAudio  id=%1  Java  %2"
                                  "English text")
                       .arg(dflt.actualId)
                       .arg(n));
    } else {
        s.add(QStringLiteral("AAudio  device_id=%1").arg(dflt.actualId));
    }

    int namedOk = 0;
    for (int i = 0; i < n && i < 4; i++) {
        if (devs[i].id <= 0)
            continue;
        char tag[32];
        snprintf(tag, sizeof(tag), "a4-dev-%d", i);
        const AudioCase c = runAudioDeviceCase(s, tag, devs[i].id, "", "", "");
        reportAudioCase(s, QStringLiteral(" id=%1 '%2'").arg(devs[i].id).arg(QString::fromUtf8(devs[i].label)).toUtf8().constData(),
                        c);
        if (!c.sawConfirmed)
            s.fail(QStringLiteral("id=%1").arg(devs[i].id));
        if (c.sawDefault)
            s.fail(QStringLiteral("id=%1 \"\"English text").arg(devs[i].id));
        if (c.frames > 0)
            namedOk++;
        if (c.actualId >= 0 && c.actualId != devs[i].id)
            s.add(QStringLiteral("id=%1AAudio  id=%2  \"\"，"
                                 "English text")
                      .arg(devs[i].id)
                      .arg(c.actualId));
    }
    if (n == 0)
        s.add(QStringLiteral("0  \"\"English text"));
    else if (namedOk == 0)
        s.add(QStringLiteral("English text"
                             "plan.md A4"));

    // --- 7b.  id"English text" ---
    {
        const AudioCase gone = runAudioDeviceCase(s, "a4-gone", 987654, "", "", "");
        reportAudioCase(s, "id=987654", gone);
        if (!gone.sawNotListed)
            s.fail(QStringLiteral("id \"\"\"\"English text"));
        if (gone.sawConfirmed)
            s.fail(QStringLiteral("id"));
        if (gone.frames == 0)
            s.fail(QStringLiteral("id"));
    }

    // --- 7c.  id"English text""English text"---
    {
        obsAudioHostUninstall();
        const AudioCase nobus = runAudioDeviceCase(s, "a4-nobus", (n > 0) ? devs[0].id : 7, "", "", "");
        reportAudioCase(s, "English text", nobus);
        if (!nobus.sawNoBus)
            s.fail(QStringLiteral("\"\"English text"));
        if (nobus.sawConfirmed || nobus.sawNotListed)
            s.fail(QStringLiteral("\"/\"English text"));

        obs_properties_t *props = obs_get_source_properties("android_audio_input");
        obs_property_t *dp = props ? obs_properties_get(props, "device_id") : nullptr;
        // destroy A4  use-after-free
        const size_t itemsOff = dp ? obs_property_list_item_count(dp) : 0;
        const QString offFirstName = dp ? QString::fromUtf8(obs_property_list_item_name(dp, 0)) : QString();
        if (props)
            obs_properties_destroy(props);

        s.add(QStringLiteral("device_id  %1    %2 %3")
                  .arg(itemsOn)
                  .arg(itemsOff)
                  .arg(offFirstName.isEmpty() ? QStringLiteral("device_id")
                                              : QStringLiteral("，='%1'").arg(offFirstName)));
        if (itemsOff != 1)
            s.fail(QStringLiteral("1  %1").arg(itemsOff));
        else if (!offFirstName.contains("English text"))
            s.fail(QStringLiteral("\"\"：'%1' —— \"\"English text").arg(offFirstName));

        if (!obsAudioHostInstall(&detail))
            s.fail(QStringLiteral("%1").arg(detail));
    }

    // --- 8. //MMAP"English text" ---
    {
        s.add(QStringLiteral("MMAP dlopen+dlsym %1")
                  .arg(dflt.mmapProbe.isEmpty() ? QStringLiteral("<>") : dflt.mmapProbe));

        const AudioCase ex = runAudioDeviceCase(s, "a4-exclusive", 0, "exclusive", "low_latency", "");
        reportAudioCase(s, "exclusive + low_latency", ex);
        if (ex.sawOpened)
            s.add(QStringLiteral("A1 \"EXCLUSIVE \"，"
                                 "\"，\"）"));
        else
            s.add(QStringLiteral("A1"));

        const AudioCase ll = runAudioDeviceCase(s, "a4-lowlatency", 0, "shared", "low_latency", "");
        reportAudioCase(s, "shared + low_latency", ll);

        const AudioCase mm = runAudioDeviceCase(s, "a4-mmap", 0, "shared", "none", "auto");
        reportAudioCase(s, "mmap_policy=auto", mm);
        s.add(QStringLiteral("MMAP %1")
                  .arg(mm.mmapTry.isEmpty() ? QStringLiteral("< AAudio_setMMapPolicy mmapResolve >")
                                            : mm.mmapTry));

        if (mm.sawOpened && mm.frames == 0)
            s.fail(QStringLiteral("mmap_policy=auto"));
    }

    obs_shutdown();
    obsAudioHostUninstall(); // ： libobs
    const int enumAfter = obs_android_audio_enum_devices(devs, MAXD);
    s.add(QStringLiteral("obs_shutdown +  enum=%1ready=%2")
              .arg(enumAfter)
              .arg(obs_android_audio_ready() ? "true" : "false"));
    if (enumAfter != -1 || obs_android_audio_ready())
        s.fail(QStringLiteral("\"\"JNI"));
    base_set_log_handler(nullptr, nullptr);

    s.add(s.ok ? QStringLiteral("=== A4   Java /libobs ///MMAP  ===")
               : QStringLiteral("=== A4  ==="));

    for (const QString &l : s.lines)
        SMK("%s", l.toUtf8().constData());
    return s.lines.join('\n');
}

/* ---------------------------------------------------------------------------
 *  3   S1swapchain
 *
 *  M2 gs_swapchain_create  ANativeWindow
 * eglCreateWindowSurface  gs_load_swapchain + eglSwapBuffers
 *  SurfaceView M2/A1~A4  cur_swap==NULL 1x1 pbuffer
 *
 * plan.md 8.8  11
 *   a) display /obs_display_create
 *      gs_enter_context/gs_leave_context obs_enter_graphics gl-android
 *      device_leave_context EGL_NO_SURFACE + EGL_NO_CONTEXT
 *       EGL currentobs_queue_task(OBS_TASK_GRAPHICS, ..., wait)
 *      obs.c  video->tasksobs-video.c:1165
 *       is_graphics_thread execute_graphics_tasks  render_displays
 *       pthread_self "=="
 *   b) device_load_swapchain  cur_swap device_enter_context
 *       cur_swap  NULL  gs_is_present_ready
 *       false draw  true
 * ------------------------------------------------------------------------- */
namespace {

std::atomic<uint32_t> g_scFrames{0};
std::atomic<uint32_t> g_scCbW{0};
std::atomic<uint32_t> g_scCbH{0};
std::atomic<uint32_t> g_scQuad{0};
std::atomic<uint32_t> g_scNoEffect{0};
std::atomic<int> g_scPresentInCb{-1};
std::atomic<long long> g_scCbTid{0};
std::atomic<long long> g_scTaskTid{0};

// display  background color  render_display_begin
// 1/4   viewport  Y device_set_viewport
// gl_getclientsize
void swapchainDrawCb(void *, uint32_t cx, uint32_t cy)
{
    g_scFrames.fetch_add(1, std::memory_order_relaxed);
    g_scCbW.store(cx, std::memory_order_relaxed);
    g_scCbH.store(cy, std::memory_order_relaxed);
    g_scCbTid.store((long long) pthread_self(), std::memory_order_relaxed);
    g_scPresentInCb.store(gs_is_present_ready() ? 1 : 0, std::memory_order_relaxed);

    gs_effect_t *eff = obs_get_base_effect(OBS_EFFECT_SOLID);
    gs_eparam_t *color = eff ? gs_effect_get_param_by_name(eff, "color") : nullptr;
    if (!eff || !color) {
        g_scNoEffect.fetch_add(1, std::memory_order_relaxed);
        return;
    }

    const struct vec4 red = {0.92f, 0.06f, 0.10f, 1.0f};
    gs_effect_set_vec4(color, &red);
    gs_set_viewport((int) (cx / 8), (int) (cy / 8), (int) (cx / 4), (int) (cy / 4));
    while (gs_effect_loop(eff, "Solid"))
        gs_draw_sprite(nullptr, 0, cx, cy);
    gs_set_viewport(0, 0, (int) cx, (int) cy);
    g_scQuad.fetch_add(1, std::memory_order_relaxed);
}

struct DisplaySetup {
    const ObsDisplaySurface *surf;
    uint32_t background;
    obs_display_t *display;
    /*  obs_enter_graphics gs_is_present_ready
     * thread_graphicsgraphics.c:1972 false
     * "called while not in a graphics context"  "English text"
     *  OBS-libobs
     *
     *  falsedevice_swapchain_creategl-subsystem.c:362
     *  swap  return device_load_swapchain cur_swap
     *  render_display_beginobs-display.c:174 gs_load_swapchain"display"
     * "present" true*/
    int readyAfterCreate; // -1 =
    uint32_t readbackW;
    uint32_t readbackH;
};

void createDisplayTask(void *param)
{
    DisplaySetup *d = (DisplaySetup *) param;
    struct gs_init_data gid = {};

    gid.window.surface = d->surf->window;
    gid.cx = d->surf->javaW ? d->surf->javaW : d->surf->windowW;
    gid.cy = d->surf->javaH ? d->surf->javaH : d->surf->windowH;
    gid.num_backbuffers = 1;
    gid.format = GS_RGBA;
    gid.zsformat = GS_ZS_NONE;

    g_scTaskTid.store((long long) pthread_self(), std::memory_order_relaxed);

    d->display = obs_display_create(&gid, d->background);
    if (d->display) {
        obs_display_add_draw_callback(d->display, swapchainDrawCb, nullptr);

        obs_enter_graphics();
        d->readyAfterCreate = gs_is_present_ready() ? 1 : 0;
        obs_leave_graphics();

        obs_display_size(d->display, &d->readbackW, &d->readbackH);
    }
}

void destroyDisplayTask(void *param)
{
    obs_display_destroy(*(obs_display_t **) param);
}

// aboutToQuit  sleep
bool smkSleep(int ms)
{
    QThread *t = QThread::currentThread();
    for (int elapsed = 0; elapsed < ms; elapsed += 100) {
        if (t && t->isInterruptionRequested())
            return false;
        QThread::msleep(100);
    }
    return true;
}

bool waitForFrames(uint32_t from, uint32_t need, int timeoutMs)
{
    QThread *t = QThread::currentThread();
    for (int elapsed = 0; elapsed < timeoutMs; elapsed += 100) {
        if (t && t->isInterruptionRequested())
            return false;
        if (g_scFrames.load(std::memory_order_relaxed) >= from + need)
            return true;
        QThread::msleep(100);
    }
    return false;
}

/* "display" false  s
 * **** Smokes.ok teardown
 * false  teardown "English text"
 * S1-RECT2  */
bool runSwapchainRound(Smoke &s, const char *tag, uint32_t background, ObsDisplaySurface *surf,
                       obs_display_t **display)
{
    bool clean = true;
    auto rfail = [&s, &clean](const QString &msg) {
        clean = false;
        s.fail(msg);
    };

    QString detail;
    if (!obsDisplayHostAttach(360, 200, &detail)) {
        rfail(QStringLiteral("%1: attach   %2").arg(tag, detail));
        return false;
    }
    s.add(QStringLiteral("%1: %2").arg(tag, detail));

    if (!obsDisplayHostAcquire(surf, &detail)) {
        rfail(QStringLiteral("%1:  ANativeWindow   %2").arg(tag, detail));
        return false;
    }
    s.add(QStringLiteral("%1:   %2").arg(tag, detail));
    if (surf->javaW == 0 || surf->javaH == 0 || surf->javaW != surf->windowW || surf->javaH != surf->windowH)
        rfail(QStringLiteral("%1: Java  ANativeWindow  0").arg(tag));

    const uint32_t before = g_scFrames.load(std::memory_order_relaxed);
    DisplaySetup setup = {surf, background, nullptr, -1, 0, 0};
    obs_queue_task(OBS_TASK_GRAPHICS, createDisplayTask, &setup, true);
    if (!setup.display) {
        rfail(QStringLiteral("%1: obs_display_create  nulllibobs  OBS-libobs").arg(tag));
        return false;
    }
    *display = setup.display;
    s.add(QStringLiteral("%1: obs_display_create gs_is_present_ready=%2"
                         "false   device_swapchain_create  cur_swap"
                         "obs_display_size =%3x%4gid  %5x%6")
              .arg(tag)
              .arg(setup.readyAfterCreate == 1 ? "true" : (setup.readyAfterCreate == 0 ? "false" : "<>"))
              .arg((int) setup.readbackW)
              .arg((int) setup.readbackH)
              .arg((int) surf->javaW)
              .arg((int) surf->javaH));
    if (setup.readyAfterCreate == 1)
        rfail(QStringLiteral("%1:  display  present-ready  true"
                             "gs_load_swapchain true \"\"English text"
                             "English text")
                  .arg(tag));

    const bool framed = waitForFrames(before, 30, 10000);
    s.add(QStringLiteral("%1: draw  %2  %3 cxcy=%4x%5"
                         "gs_is_present_ready=%6effect =%7")
              .arg(tag)
              .arg((int) g_scFrames.load(std::memory_order_relaxed))
              .arg((int) before)
              .arg((int) g_scCbW.load(std::memory_order_relaxed))
              .arg((int) g_scCbH.load(std::memory_order_relaxed))
              .arg(g_scPresentInCb.load() == 1 ? "true" : (g_scPresentInCb.load() == 0 ? "false" : "<>"))
              .arg((int) g_scNoEffect.load(std::memory_order_relaxed)));
    if (!framed) {
        rfail(QStringLiteral("%1: 10  30").arg(tag));
        return false;
    }
    if (g_scPresentInCb.load() != 1)
        rfail(QStringLiteral("%1:  draw  gs_is_present_ready  true  load/present")
                  .arg(tag));
    if ((uint32_t) g_scCbW.load() != surf->javaW || (uint32_t) g_scCbH.load() != surf->javaH)
        rfail(QStringLiteral("%1:  ANativeWindow").arg(tag));

    s.add(QStringLiteral("%1:   tid=%2  draw  tid=%3   tid=%4")
              .arg(tag)
              .arg((long long) g_scTaskTid.load())
              .arg((long long) g_scCbTid.load())
              .arg((long long) pthread_self()));
    if (g_scTaskTid.load() != g_scCbTid.load())
        rfail(QStringLiteral("%1:   EGL current").arg(tag));

    return clean;
}

} // namespace

QString runObsSwapchainSmoke()
{
    Smoke s;
    s.add(QStringLiteral("===  S1SurfaceView  ANativeWindow  gs_swapchain_create  eglSwapBuffers ==="));

    QString root;
    QString detail;
    bool started = false;

    if (prepareRoot(s, &root)) {
        base_set_log_handler(libobsLog, nullptr);
        started = obs_startup("en-US", nullptr, nullptr);
        if (!started)
            s.fail(QStringLiteral("obs_startup  false logcat -s OBS-libobs"));
    }
    if (!started) {
        s.add(QStringLiteral("=== S1 libobs ==="));
        for (const QString &l : s.lines)
            SMK("%s", l.toUtf8().constData());
        return s.lines.join('\n');
    }

    struct obs_video_info ovi = {};
    ovi.graphics_module = "libobs-opengl";
    ovi.fps_num = 60;
    ovi.fps_den = 1;
    ovi.base_width = 640;
    ovi.base_height = 360;
    ovi.output_width = 640;
    ovi.output_height = 360;
    ovi.output_format = VIDEO_FORMAT_RGBA;
    ovi.colorspace = VIDEO_CS_DEFAULT;
    ovi.range = VIDEO_RANGE_DEFAULT;
    ovi.scale_type = OBS_SCALE_BILINEAR;
    ovi.gpu_conversion = false;

    const int vrc = obs_reset_video(&ovi);
    s.add(QStringLiteral("obs_reset_video(libobs-opengl, 640x360@60 RGBA) → %1").arg(videoErrName(vrc)));
    if (vrc != OBS_VIDEO_SUCCESS) {
        s.fail(QStringLiteral("obs_reset_video"));
        obs_shutdown();
        s.add(QStringLiteral("=== S1 ==="));
        for (const QString &l : s.lines)
            SMK("%s", l.toUtf8().constData());
        return s.lines.join('\n');
    }

    /*  vec4_from_rgba  memcpy  u[4]  x=u[0]
     * "uint32  = R" 0xFFE02010  (R,G,B)=(0x10,0x20,0xE0)
     *  */
    const uint32_t BG = 0xFFE02010u;

    ObsDisplaySurface surf = {};
    obs_display_t *display = nullptr;
    if (!runSwapchainRound(s, "S1-", BG, &surf, &display)) {
        obs_shutdown();
        s.add(QStringLiteral("=== S1 ==="));
        for (const QString &l : s.lines)
            SMK("%s", l.toUtf8().constData());
        return s.lines.join('\n');
    }

    // 60fps"present"
    const uint32_t t0 = g_scFrames.load(std::memory_order_relaxed);
    const bool held = smkSleep(2000);
    const uint32_t t1 = g_scFrames.load(std::memory_order_relaxed);
    s.add(QStringLiteral("2  draw =%160fps 120=%2")
              .arg((int) (t1 - t0))
              .arg((int) g_scQuad.load(std::memory_order_relaxed)));
    if (held && (t1 - t0) < 40)
        s.fail(QStringLiteral("English text"));

    s.add(QStringLiteral("S1-RECT %1").arg(surf.rect));
    s.add(QStringLiteral("rect rect  WH"
                         "=(W/4,H/4) (235,15,26)"
                         "Y =(W/4,3H/4)  =(7W/8,7H/8)  (16,32,224)"));

    /* ---  display    attach  ---
     *  obs_queue_task(wait=true)
     * execute_graphics_tasks()  render_displays()   "English text"
     * "English text"=1
     *  display obs_display_destroy  displays_mutex
     *  render_displays  */
    const uint32_t beforeDestroy = g_scFrames.load(std::memory_order_relaxed);
    obs_queue_task(OBS_TASK_GRAPHICS, destroyDisplayTask, &display, true);
    display = nullptr;
    const uint32_t landedDestroy = g_scFrames.load(std::memory_order_relaxed);
    smkSleep(1000);
    const uint32_t afterTeardown = g_scFrames.load(std::memory_order_relaxed);
    s.add(QStringLiteral("teardown: obs_display_destroy  gl_platform_cleanup_swapchain +"
                         "gl_windowinfo_destroy %1"
                         "1 =%2 0 0  display"
                         "obs->data.first_display")
              .arg((int) (landedDestroy - beforeDestroy))
              .arg((int) (afterTeardown - landedDestroy)));
    if (afterTeardown != landedDestroy)
        s.fail(QStringLiteral("display"));

    if (obsDisplayHostDetach(&detail))
        s.add(QStringLiteral("teardown: %1Java %2").arg(detail, obsDisplayHostStatus()));
    else
        s.fail(QStringLiteral("teardown: %1Java %2").arg(detail, obsDisplayHostStatus()));

    obsDisplayHostRelease(surf.window);
    surf = ObsDisplaySurface{};

    ObsDisplaySurface surf2 = {};
    obs_display_t *display2 = nullptr;
    const bool second = runSwapchainRound(s, "S1-()", BG, &surf2, &display2);
    if (second) {
        s.add(QStringLiteral("S1-RECT2 %1").arg(surf2.rect));
        s.add(QStringLiteral("destroyed =%1   3  Activity /")
                  .arg(obsDisplayHostStatus()));
    }

    // shutdown display
    s.add(s.ok && second ? QStringLiteral("=== S1   / present//"
                                          "OBS  ===")
                         : QStringLiteral("=== S1  ==="));

    for (const QString &l : s.lines)
        SMK("%s", l.toUtf8().constData());
    return s.lines.join('\n');
}
