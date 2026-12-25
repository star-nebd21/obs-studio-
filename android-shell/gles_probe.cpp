// 1 GLES 3.x
//
// A libobs-opengl  GLES EGL/GLES
// Qt   libobs  eglMakeCurrentQt
// EGL //pbuffer  GLES 3.1   #version 310 es
// FBO    glReadPixels

#include "gles_probe.h"

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl31.h>
#include <android/log.h>

#include <QStringList>

#define GLLOG(...) __android_log_print(ANDROID_LOG_INFO, "M0-GLES", __VA_ARGS__)

namespace {

const char *kVertexSrc =
    "#version 310 es\n"
    "in vec2 a_pos;\n"
    "out vec2 v_uv;\n"
    "void main() {\n"
    "    v_uv = a_pos * 0.5 + 0.5;\n"
    "    gl_Position = vec4(a_pos, 0.0, 1.0);\n"
    "}\n";

// ES precision  gl_FragColorin/out  attribute/varying
const char *kFragmentSrc =
    "#version 310 es\n"
    "precision mediump float;\n"
    "in vec2 v_uv;\n"
    "out vec4 frag_color;\n"
    "void main() {\n"
    "    frag_color = vec4(v_uv.x, v_uv.y, 0.5, 1.0);\n"
    "}\n";

const int kSide = 64;

struct GlReport {
    QStringList lines;
    bool ok = true;
    void add(const QString &s) { lines << s; }
    void fail(const QString &s)
    {
        lines << ("FAIL " + s);
        ok = false;
    }
};

bool compileStage(GLenum type, const char *src, GLuint *out, QString *err)
{
    GLuint sh = glCreateShader(type);
    glShaderSource(sh, 1, &src, nullptr);
    glCompileShader(sh);
    GLint status = GL_FALSE;
    glGetShaderiv(sh, GL_COMPILE_STATUS, &status);
    if (status == GL_FALSE) {
        GLint len = 0;
        glGetShaderiv(sh, GL_INFO_LOG_LENGTH, &len);
        QByteArray buf(len > 1 ? len : 1, '\0');
        glGetShaderInfoLog(sh, buf.size(), nullptr, buf.data());
        *err = QString::fromUtf8(buf.constData()).trimmed();
        glDeleteShader(sh);
        return false;
    }
    *out = sh;
    return true;
}

} // namespace

QString runGlesProbe()
{
    GlReport r;

    r.add(QStringLiteral("=== GLES 3.x  ==="));

    // --- 1. EGL display +  -------------------------------------------
    EGLDisplay dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (dpy == EGL_NO_DISPLAY) {
        r.fail(QStringLiteral("eglGetDisplay(EGL_DEFAULT_DISPLAY) : 0x%x").arg((unsigned)eglGetError(), 0, 16));
        return r.lines.join('\n');
    }
    EGLint major = 0, minor = 0;
    if (eglInitialize(dpy, &major, &minor) != EGL_TRUE) {
        r.fail(QStringLiteral("eglInitialize : 0x%x").arg((unsigned)eglGetError(), 0, 16));
        return r.lines.join('\n');
    }
    r.add(QStringLiteral("EGL %1.%2  client=%3").arg(major).arg(minor).arg(eglQueryString(dpy, EGL_VERSION)));

    // --- 2.  ES3.1  ---------------------------------
    const EGLint cfgAttribs[] = {
        EGL_SURFACE_TYPE, EGL_PBUFFER_BIT,
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT_KHR,
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
        EGL_DEPTH_SIZE, 24, EGL_STENCIL_SIZE, 8,
        EGL_NONE
    };
    EGLConfig cfg = nullptr;
    EGLint ncfg = 0;
    if (eglChooseConfig(dpy, cfgAttribs, &cfg, 1, &ncfg) != EGL_TRUE || ncfg < 1) {
        r.fail(QStringLiteral("ES3 + 8888 + PBUFFER  (err=0x%1, n=%2)")
                   .arg((unsigned)eglGetError(), 0, 16).arg(ncfg));
        eglTerminate(dpy);
        return r.lines.join('\n');
    }
    r.add(QStringLiteral("config OK: ES3 + RGBA8 + depth24 + stencil8"));

    EGLint winAttribs[] = { EGL_WIDTH, kSide, EGL_HEIGHT, kSide, EGL_NONE };
    EGLSurface surf = eglCreatePbufferSurface(dpy, cfg, winAttribs);
    if (surf == EGL_NO_SURFACE) {
        r.fail(QStringLiteral("eglCreatePbufferSurface : 0x%x").arg((unsigned)eglGetError(), 0, 16));
        eglTerminate(dpy);
        return r.lines.join('\n');
    }

    // --- 3. GLES 3.1  3.0 ------------------
    EGLContext ctx = EGL_NO_CONTEXT;
    const EGLint ctx31[] = { EGL_CONTEXT_CLIENT_VERSION, 3, EGL_CONTEXT_MINOR_VERSION_KHR, 1, EGL_NONE };
    ctx = eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, ctx31);
    int wantMinor = 1;
    if (ctx == EGL_NO_CONTEXT) {
        eglGetError();
        const EGLint ctx30[] = { EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE };
        ctx = eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, ctx30);
        wantMinor = 0;
        r.add(QStringLiteral(": 3.1  3.0"));
    }
    if (ctx == EGL_NO_CONTEXT) {
        r.fail(QStringLiteral("GLES3 : 0x%x").arg((unsigned)eglGetError(), 0, 16));
        eglDestroySurface(dpy, surf);
        eglTerminate(dpy);
        return r.lines.join('\n');
    }
    if (eglMakeCurrent(dpy, surf, surf, ctx) != EGL_TRUE) {
        r.fail(QStringLiteral("eglMakeCurrent : 0x%x").arg((unsigned)eglGetError(), 0, 16));
        eglDestroyContext(dpy, ctx);
        eglDestroySurface(dpy, surf);
        eglTerminate(dpy);
        return r.lines.join('\n');
    }
    r.add(QStringLiteral("context OK ( 3.%1): %2").arg(wantMinor).arg((const char *)glGetString(GL_VERSION)));
    r.add(QStringLiteral("GLSL: %1").arg((const char *)glGetString(GL_SHADING_LANGUAGE_VERSION)));
    r.add(QStringLiteral("renderer: %1 / %2").arg((const char *)glGetString(GL_VENDOR)).arg((const char *)glGetString(GL_RENDERER)));

    GLint maj = 0, min = 0;
    glGetIntegerv(GL_MAJOR_VERSION, &maj);
    glGetIntegerv(GL_MINOR_VERSION, &min);
    if (maj < 3 || (maj == 3 && min < 1))
        r.fail(QStringLiteral("GLES  %1.%2 < 3.1 A  3.1  UBO/VAO").arg(maj).arg(min));
    else
        r.add(QStringLiteral("GLES %1.%2  3.1").arg(maj).arg(min));

    GLint maxTex = 0, maxCb = 0, maxVi = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTex);
    glGetIntegerv(GL_MAX_COLOR_ATTACHMENTS, &maxCb);
    glGetIntegerv(GL_MAX_VERTEX_ATTRIBS, &maxVi);
    r.add(QStringLiteral("limits: maxTex=%1 colorAttach=%2 vertexAttribs=%3").arg(maxTex).arg(maxCb).arg(maxVi));

    // --- 4. #version 310 es  ---------------------------------------
    GLuint vs = 0, fs = 0;
    QString err;
    if (!compileStage(GL_VERTEX_SHADER, kVertexSrc, &vs, &err))
        r.fail(QStringLiteral(": %1").arg(err));
    if (!compileStage(GL_FRAGMENT_SHADER, kFragmentSrc, &fs, &err))
        r.fail(QStringLiteral(": %1").arg(err));

    GLuint prog = 0;
    if (vs && fs) {
        prog = glCreateProgram();
        glAttachShader(prog, vs);
        glAttachShader(prog, fs);
        glBindAttribLocation(prog, 0, "a_pos");
        glLinkProgram(prog);
        GLint linked = GL_FALSE;
        glGetProgramiv(prog, GL_LINK_STATUS, &linked);
        if (linked == GL_FALSE) {
            GLint len = 0;
            glGetProgramiv(prog, GL_INFO_LOG_LENGTH, &len);
            QByteArray buf(len > 1 ? len : 1, '\0');
            glGetProgramInfoLog(prog, buf.size(), nullptr, buf.data());
            r.fail(QStringLiteral(": %1").arg(QString::fromUtf8(buf.constData()).trimmed()));
            glDeleteProgram(prog);
            prog = 0;
        } else {
            r.add(QStringLiteral("#version 310 es +"));
        }
    }
    if (vs)
        glDeleteShader(vs);
    if (fs)
        glDeleteShader(fs);

    // --- 5.  FBO +  +  ---------------------------------------
    if (prog) {
        GLuint tex = 0, fbo = 0, vao = 0, vbo = 0;
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kSide, kSide, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        GLenum st = glCheckFramebufferStatus(GL_FRAMEBUFFER);
        if (st != GL_FRAMEBUFFER_COMPLETE) {
            r.fail(QStringLiteral("FBO : 0x%x").arg((unsigned)st, 0, 16));
        } else {
            static const GLfloat quad[] = { -1, -1, 3, -1, -1, 3 }; //
            glGenVertexArrays(1, &vao);
            glBindVertexArray(vao);
            glGenBuffers(1, &vbo);
            glBindBuffer(GL_ARRAY_BUFFER, vbo);
            glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
            glEnableVertexAttribArray(0);
            glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);

            glViewport(0, 0, kSide, kSide);
            glUseProgram(prog);
            glClearColor(0, 0, 0, 1);
            glClear(GL_COLOR_BUFFER_BIT);
            glDrawArrays(GL_TRIANGLES, 0, 3);
            glFinish();

            unsigned char px[4] = { 0, 0, 0, 0 };
            glBindFramebuffer(GL_FRAMEBUFFER, fbo);
            glReadPixels(kSide / 2, kSide / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);

            // v_uv(0.5,0.5)  (127,127,128)
            const bool pass = px[0] > 110 && px[0] < 145 && px[1] > 110 && px[1] < 145 && px[2] > 110 && px[2] < 145 && px[3] > 240;
            if (pass)
                r.add(QStringLiteral("FBO +glReadPixels :  RGBA(%1,%2,%3,%4)")
                          .arg(px[0]).arg(px[1]).arg(px[2]).arg(px[3]));
            else
                r.fail(QStringLiteral(": RGBA(%1,%2,%3,%4) (127,127,128,255)")
                           .arg(px[0]).arg(px[1]).arg(px[2]).arg(px[3]));
        }

        GLenum glerr = GL_NO_ERROR;
        int shown = 0;
        while ((glerr = glGetError()) != GL_NO_ERROR && shown++ < 4)
            r.add(QStringLiteral("glGetError: 0x%1").arg((unsigned)glerr, 0, 16));

        if (vbo)
            glDeleteBuffers(1, &vbo);
        if (vao)
            glDeleteVertexArrays(1, &vao);
        if (fbo)
            glDeleteFramebuffers(1, &fbo);
        if (tex)
            glDeleteTextures(1, &tex);
        if (prog)
            glDeleteProgram(prog);
    }

    // --- 6.  A  --------------------------------------------
    {
        QByteArray exts((const char *)glGetString(GL_EXTENSIONS));
        static const char *wanted[] = {
            "GL_EXT_color_buffer_float",       // 16F/32F （/）
            "GL_EXT_color_buffer_half_float",  //
            "GL_OES_EGL_image_external",       // /
            "GL_EXT_texture_format_BGRA8888",  // OBS  BGRA
            "GL_NV_fence",
            "GL_EXT_discard_framebuffer"
        };
        QStringList have, missing;
        for (const char *w : wanted)
            (exts.contains(w) ? have : missing) << w;
        r.add(QStringLiteral(": %1").arg(have.isEmpty() ? QStringLiteral("()") : have.join(' ')));
        if (!missing.isEmpty())
            r.add(QStringLiteral(": %1").arg(missing.join(' ')));
    }
    {
        QByteArray eext = eglQueryString(dpy, EGL_EXTENSIONS) ? eglQueryString(dpy, EGL_EXTENSIONS) : "";
        const bool imgBase = eext.contains("EGL_KHR_image_base") || eext.contains("EGL_KHR_image");
        r.add(QStringLiteral("EGL image : %1").arg(imgBase ? QStringLiteral("English text") : QStringLiteral("English text")));
    }

    eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglDestroyContext(dpy, ctx);
    eglDestroySurface(dpy, surf);
    eglTerminate(dpy);

    r.add(r.ok ? QStringLiteral("===  libobs-opengl  GLES  ===")
               : QStringLiteral("===  FAIL ==="));

    const QString out = r.lines.join('\n');
    for (const QString &l : r.lines)
        GLLOG("%s", l.toUtf8().constData());
    return out;
}
