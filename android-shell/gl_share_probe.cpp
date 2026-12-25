/*  3-2 W / Q / S gl_share_probe.h  */

#include "gl_share_probe.h"

#include <EGL/egl.h>
#include <EGL/eglext.h>
/* gl2ext.h  GLenum/GL_APIENTRY  gl2.h
 *  gl31.h gl3.h  gl2.h typedef  */
#include <GLES3/gl31.h>
#include <GLES2/gl2ext.h>
#include <android/log.h>

#include <QApplication>
#include <QColor>
#include <QCoreApplication>
#include <QEventLoop>
#include <QImage>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLWidget>
#include <QSurfaceFormat>
#include <QTimer>
#include <QWidget>
#include <QWindow>

#include <QStringList>

#include <dlfcn.h>

#include <cstring>
#include <functional>

#define PPLOG(...) __android_log_print(ANDROID_LOG_INFO, "32-PROBE", "%s", __VA_ARGS__)

namespace {

constexpr int kSide = 64;

struct Color {
	uint8_t r, g, b, a;
	const char *name;
};

/*  */
const Color kC1{200, 30, 40, 255, "C1"};  /*  A ：share group  */
const Color kC2{30, 200, 90, 255, "C2"};  /* A ： EGLImage  */
const Color kC4{220, 180, 20, 255, "C4"}; /*  Qt ： OBS  */
const Color kC5{70, 210, 210, 255, "C5"}; /* Qt ：（OBS  Qt） */

struct Rep {
	QStringList lines;
	bool ok = true;
	void add(const QString &s) { lines << s; }
	void fail(const QString &s)
	{
		lines << ("FAIL " + s);
		ok = false;
	}
	void note(const QString &s) { lines << ("English text" + s); }
};

QString eglErrStr()
{
	return QStringLiteral("0x%1").arg((unsigned)eglGetError(), 0, 16);
}

QString px(const uint8_t *p)
{
	return QStringLiteral("%1,%2,%3,%4").arg(p[0]).arg(p[1]).arg(p[2]).arg(p[3]);
}

QString want(const Color &c)
{
	return QStringLiteral("%1=%2,%3,%4,%5").arg(c.name).arg(c.r).arg(c.g).arg(c.b).arg(c.a);
}

bool closeTo(const uint8_t *p, const Color &c, int tol = 4)
{
	return qAbs(int(p[0]) - int(c.r)) <= tol && qAbs(int(p[1]) - int(c.g)) <= tol &&
	       qAbs(int(p[2]) - int(c.b)) <= tol && qAbs(int(p[3]) - int(c.a)) <= tol;
}

const char *kVS = "#version 310 es\n"
		  "in vec2 a_pos;\n"
		  "out vec2 v_uv;\n"
		  "void main(){ v_uv = a_pos*0.5+0.5; gl_Position = vec4(a_pos,0.0,1.0); }\n";

const char *kFS = "#version 310 es\n"
		  "precision mediump float;\n"
		  "in vec2 v_uv;\n"
		  "uniform sampler2D u_tex;\n"
		  "out vec4 frag_color;\n"
		  "void main(){ frag_color = texture(u_tex, v_uv); }\n";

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

/* **** */
GLuint makeSamplerProgram(Rep &r, const char *who)
{
	GLuint vs = 0, fs = 0, prog = 0;
	QString err;
	if (!compileStage(GL_VERTEX_SHADER, kVS, &vs, &err)) {
		r.fail(QStringLiteral("%1 : %2").arg(who, err));
		return 0;
	}
	if (!compileStage(GL_FRAGMENT_SHADER, kFS, &fs, &err)) {
		r.fail(QStringLiteral("%1 : %2").arg(who, err));
		glDeleteShader(vs);
		return 0;
	}
	prog = glCreateProgram();
	glAttachShader(prog, vs);
	glAttachShader(prog, fs);
	glBindAttribLocation(prog, 0, "a_pos");
	glLinkProgram(prog);
	glDeleteShader(vs);
	glDeleteShader(fs);
	GLint linked = GL_FALSE;
	glGetProgramiv(prog, GL_LINK_STATUS, &linked);
	if (linked == GL_FALSE) {
		r.fail(QStringLiteral("%1").arg(who));
		glDeleteProgram(prog);
		return 0;
	}
	glUniform1i(glGetUniformLocation(prog, "u_tex"), 0);
	return prog;
}

GLuint makeRgba8Texture()
{
	GLuint tex = 0;
	glGenTextures(1, &tex);
	glBindTexture(GL_TEXTURE_2D, tex);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kSide, kSide, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	return tex;
}

bool fillTexture(GLuint tex, const Color &c, QString *err)
{
	GLuint fbo = 0;
	glGenFramebuffers(1, &fbo);
	glBindFramebuffer(GL_FRAMEBUFFER, fbo);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
	bool ok = true;
	if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
		*err = QStringLiteral("FBO  0x%1").arg((unsigned)glCheckFramebufferStatus(GL_FRAMEBUFFER), 0, 16);
		ok = false;
	} else {
		glViewport(0, 0, kSide, kSide);
		glClearColor(c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, c.a / 255.0f);
		glClear(GL_COLOR_BUFFER_BIT);
		glFinish();
	}
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	glDeleteFramebuffers(1, &fbo);
	return ok;
}

/*  sampler  srcTex  FBO
 * "attach" */
bool sampleTexture(GLuint srcTex, GLuint prog, uint8_t out[4], GLenum *bindErr, QString *err)
{
	static const GLfloat quad[] = {-1, -1, 3, -1, -1, 3};
	GLuint fbo = 0, dst = 0, vao = 0, vbo = 0;

	glBindTexture(GL_TEXTURE_2D, srcTex);
	*bindErr = glGetError();

	glGenTextures(1, &dst);
	glBindTexture(GL_TEXTURE_2D, dst);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kSide, kSide, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
	glGenFramebuffers(1, &fbo);
	glBindFramebuffer(GL_FRAMEBUFFER, fbo);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, dst, 0);

	bool ok = true;
	if (prog == 0) {
		*err = QStringLiteral("sampler");
		ok = false;
	} else if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
		*err = QStringLiteral("FBO");
		ok = false;
	} else {
		glViewport(0, 0, kSide, kSide);
		glUseProgram(prog);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, srcTex);
		glUniform1i(glGetUniformLocation(prog, "u_tex"), 0);
		glGenVertexArrays(1, &vao);
		glBindVertexArray(vao);
		glGenBuffers(1, &vbo);
		glBindBuffer(GL_ARRAY_BUFFER, vbo);
		glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
		glClearColor(0, 0, 0, 1);
		glClear(GL_COLOR_BUFFER_BIT);
		glDrawArrays(GL_TRIANGLES, 0, 3);
		glFinish();
		glReadPixels(kSide / 2, kSide / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, out);
	}

	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	if (vbo)
		glDeleteBuffers(1, &vbo);
	if (vao)
		glDeleteVertexArrays(1, &vao);
	if (fbo)
		glDeleteFramebuffers(1, &fbo);
	if (dst)
		glDeleteTextures(1, &dst);
	glUseProgram(0);
	return ok;
}

const EGLint kConfigAttribs[] = {
    EGL_SURFACE_TYPE, EGL_PBUFFER_BIT | EGL_WINDOW_BIT,
    EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT_KHR,
    EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
    EGL_DEPTH_SIZE, 24, EGL_STENCIL_SIZE, 8,
    EGL_NONE};

EGLConfig chooseConfig(EGLDisplay dpy, Rep &r, const char *who)
{
	EGLConfig cfg = nullptr;
	EGLint n = 0;
	if (eglChooseConfig(dpy, kConfigAttribs, &cfg, 1, &n) != EGL_TRUE || n < 1) {
		r.fail(QStringLiteral("%1: eglChooseConfig  err=%2 n=%3").arg(who, eglErrStr()).arg(n));
		return nullptr;
	}
	return cfg;
}

EGLContext createCtx(EGLDisplay dpy, EGLConfig cfg, EGLContext share, Rep &r, const char *who)
{
	const EGLint attribs[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_CONTEXT_MINOR_VERSION_KHR, 1, EGL_NONE};
	EGLContext ctx = eglCreateContext(dpy, cfg, share, attribs);
	if (ctx == EGL_NO_CONTEXT) {
		const EGLint fallback[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
		ctx = eglCreateContext(dpy, cfg, share, fallback);
		if (ctx != EGL_NO_CONTEXT)
			r.note(QStringLiteral("%1: 3.1  3.0").arg(who));
	}
	if (ctx == EGL_NO_CONTEXT)
		r.fail(QStringLiteral("%1: eglCreateContext  err=%2").arg(who, eglErrStr()));
	return ctx;
}

bool makeCurrent(EGLDisplay dpy, EGLSurface surf, EGLContext ctx, Rep &r, const char *who)
{
	if (eglMakeCurrent(dpy, surf, surf, ctx) != EGL_TRUE) {
		r.fail(QStringLiteral("%1: eglMakeCurrent  err=%2").arg(who, eglErrStr()));
		return false;
	}
	return true;
}

bool makeCurrentTwo(EGLDisplay dpy, EGLSurface draw, EGLSurface read, EGLContext ctx, Rep &r, const char *who)
{
	if (eglMakeCurrent(dpy, draw, read, ctx) != EGL_TRUE) {
		r.fail(QStringLiteral("%1: eglMakeCurrent(draw,read)  err=%2").arg(who, eglErrStr()));
		return false;
	}
	return true;
}

EGLSurface makePbuffer(EGLDisplay dpy, EGLConfig cfg, Rep &r, const char *who)
{
	const EGLint attribs[] = {EGL_WIDTH, kSide, EGL_HEIGHT, kSide, EGL_NONE};
	EGLSurface s = eglCreatePbufferSurface(dpy, cfg, attribs);
	if (s == EGL_NO_SURFACE)
		r.fail(QStringLiteral("%1: eglCreatePbufferSurface  err=%2").arg(who, eglErrStr()));
	return s;
}

QSurfaceFormat es3Format()
{
	QSurfaceFormat f;
	f.setRenderableType(QSurfaceFormat::OpenGLES);
	f.setVersion(3, 1);
	f.setDepthBufferSize(24);
	f.setStencilBufferSize(8);
	f.setSamples(0);
	return f;
}

void dumpExtensions(Rep &r, EGLDisplay dpy)
{
	const char *glx = (const char *)glGetString(GL_EXTENSIONS);
	const QByteArray gle = glx ? QByteArray(glx) : QByteArray();
	const char *eglsRaw = eglQueryString(dpy, EGL_EXTENSIONS);
	const QByteArray egls = eglsRaw ? QByteArray(eglsRaw) : QByteArray();

	static const char *wantedGl[] = {"GL_OES_EGL_image", "GL_OES_EGL_image_external"};
	static const char *wantedEgl[] = {"EGL_KHR_image_base", "EGL_KHR_image", "EGL_KHR_gl_texture_2D_image",
					  "EGL_KHR_create_context"};
	QStringList glHave, glMissing, eglHave, eglMissing;
	for (const char *w : wantedGl)
		(gle.contains(w) ? glHave : glMissing) << w;
	for (const char *w : wantedEgl)
		(egls.contains(w) ? eglHave : eglMissing) << w;
	r.add(QStringLiteral("GL : %1").arg(glHave.isEmpty() ? QStringLiteral("()") : glHave.join(' ')));
	if (!glMissing.isEmpty())
		r.add(QStringLiteral("GL : %1").arg(glMissing.join(' ')));
	r.add(QStringLiteral("EGL : %1").arg(eglHave.isEmpty() ? QStringLiteral("()") : eglHave.join(' ')));
	if (!eglMissing.isEmpty())
		r.add(QStringLiteral("EGL : %1").arg(eglMissing.join(' ')));
}

/* NDK  eglext.h  eglCreateImageKHR/eglDestroyImageKHR  EGL_EGLEXT_PROTOTYPES
 * "undeclared identifierdid you mean eglCreateImage"
 *    libobs-opengl/gl-android.c  get_proc_address
 *  eglGetProcAddress dlsym(RTLD_DEFAULT) .so  libEGL */
void *resolveEglExt(const char *name)
{
	void *addr = (void *)(intptr_t)eglGetProcAddress(name);
	if (!addr)
		addr = dlsym(RTLD_DEFAULT, name);
	return addr;
}

struct EglImageApi {
	PFNEGLCREATEIMAGEKHRPROC create = nullptr;
	PFNEGLDESTROYIMAGEKHRPROC destroy = nullptr;
	bool ok() const { return create && destroy; }
};

EglImageApi loadEglImageApi(Rep &r)
{
	EglImageApi api;
	api.create = (PFNEGLCREATEIMAGEKHRPROC)resolveEglExt("eglCreateImageKHR");
	api.destroy = (PFNEGLDESTROYIMAGEKHRPROC)resolveEglExt("eglDestroyImageKHR");
	r.add(QStringLiteral("EGLImage create=%1 destroy=%2")
		      .arg(api.create ? QStringLiteral("English text") : QStringLiteral("English text"),
			   api.destroy ? QStringLiteral("English text") : QStringLiteral("English text")));
	return api;
}

/* ==========================================================================
   Q ：，，paintGL
   ========================================================================== */
class ShareProbeWidget : public QOpenGLWidget {
public:
	ShareProbeWidget(QWidget *host, const char *tagName) : QOpenGLWidget(host), tag(tagName)
	{
		setFormat(es3Format());
	}

	const char *tag;
	bool painted = false;
	GLuint fbo = 0;
	GLint fboBound = -1;
	WId wid = 0;
	QOpenGLContext *ctx = nullptr;
	EGLContext eglCtx = EGL_NO_CONTEXT;
	EGLDisplay eglDpy = EGL_NO_DISPLAY;
	EGLSurface eglDraw = EGL_NO_SURFACE;
	EGLSurface eglRead = EGL_NO_SURFACE;
	QString glVersion;
	bool glValid = false;

	/* paintGL  DRAW  eglQuerySurface   "English text"
	 * /"widget"0  */
	GLint drawW = -1;
	GLint drawH = -1;
	GLint drawType = -1;
	EGLint drawQueryErr = EGL_SUCCESS;
	QString drawQueryNote;

	std::function<void(ShareProbeWidget &)> onFirstPaint;
	std::function<void()> afterPaint;

protected:
	void initializeGL() override {}

	void paintGL() override
	{
		if (!painted) {
			painted = true;
			collectFacts();
			if (onFirstPaint)
				onFirstPaint(*this);
		}
		glClearColor(0.05f, 0.6f, 0.35f, 1.0f);
		glClear(GL_COLOR_BUFFER_BIT);
		if (afterPaint)
			afterPaint();
	}

private:
	void collectFacts()
	{
		ctx = QOpenGLContext::currentContext();
		fbo = defaultFramebufferObject();
		glValid = QOpenGLWidget::isValid();
		wid = winId();
		eglCtx = eglGetCurrentContext();
		eglDpy = eglGetCurrentDisplay();
		eglDraw = eglGetCurrentSurface(EGL_DRAW);
		eglRead = eglGetCurrentSurface(EGL_READ);

		/*
		 *  */
		eglGetError();
		if (eglDraw != EGL_NO_SURFACE) {
			const bool okW = eglQuerySurface(eglDpy, eglDraw, EGL_WIDTH, &drawW) == EGL_TRUE;
			const bool okH = eglQuerySurface(eglDpy, eglDraw, EGL_HEIGHT, &drawH) == EGL_TRUE;
			const bool okT = eglQuerySurface(eglDpy, eglDraw, EGL_SURFACE_TYPE, &drawType) == EGL_TRUE;
			drawQueryErr = eglGetError();
			if (!(okW && okH && okT))
				drawQueryNote = QStringLiteral("W=%1 H=%2 T=%3").arg(okW).arg(okH).arg(okT);
		} else {
			drawQueryNote = QStringLiteral("DRAW EGL_NO_SURFACE");
		}

		const char *v = (const char *)glGetString(GL_VERSION);
		glVersion = v ? QString::fromUtf8(v) : QStringLiteral("(NULL)");
		/* paintGL  Qt  FBO  */
		GLint b = -1;
		glGetIntegerv(GL_FRAMEBUFFER_BINDING, &b);
		fboBound = b;
	}
};

/* Qt "create  QOpenGLContext" widget  share group */
void runQtUserContextTest(ShareProbeWidget &w, Rep &r)
{
	QOffscreenSurface oss;
	oss.setFormat(es3Format());
	oss.create();
	if (!oss.isValid()) {
		r.note(QStringLiteral("Q2 QOffscreenSurface  Qt/Android"));
		return;
	}
	QOpenGLContext user;
	user.setFormat(es3Format());
	if (!user.create()) {
		r.note(QStringLiteral("Q2  QOpenGLContext::create()"));
		return;
	}
	if (!user.makeCurrent(&oss)) {
		r.note(QStringLiteral("Q2  makeCurrent  err=%1").arg(eglErrStr()));
		return;
	}
	EGLContext userEgl = eglGetCurrentContext();
	r.add(QStringLiteral("Q2 QOpenGLContext  EGLContext=%1widget =%2  %3")
		      .arg((quintptr)userEgl, 0, 16)
		      .arg((quintptr)w.eglCtx, 0, 16)
		      .arg(userEgl == w.eglCtx
				   ? QStringLiteral("Qt  GL  A")
				   : QStringLiteral("share Q3")));
	r.add(QStringLiteral("Q2：user.shareContext=%1，widget.context()->shareContext=%2")
		      .arg((quintptr)user.shareContext(), 0, 16)
		      .arg((quintptr)(w.ctx ? w.ctx->shareContext() : nullptr), 0, 16));
	user.doneCurrent();
	if (w.ctx)
		w.ctx->makeCurrent(w.windowHandle()); /* ：paintGL  widget  */
	oss.destroy();
}

/*  Qt "English text"  Qt    A  */
void runQtShareExperiment(ShareProbeWidget &w, Rep &r)
{
	EGLDisplay dpy = eglGetCurrentDisplay();
	EGLContext qtCtx = eglGetCurrentContext();
	EGLSurface draw = eglGetCurrentSurface(EGL_DRAW);
	EGLSurface read = eglGetCurrentSurface(EGL_READ);
	if (dpy == EGL_NO_DISPLAY || qtCtx == EGL_NO_CONTEXT) {
		r.fail(QStringLiteral("Q3 paintGL  eglGetCurrentDisplay/Context"));
		return;
	}
	r.add(QStringLiteral("Q3 paintGL  Qt  current  display/contextDRAW=%1 READ=%2")
		      .arg((quintptr)draw, 0, 16)
		      .arg((quintptr)read, 0, 16));

	EGLConfig cfg = chooseConfig(dpy, r, "Q3");
	if (!cfg)
		return;
	EGLSurface pb = makePbuffer(dpy, cfg, r, "Q3");
	EGLContext raw = createCtx(dpy, cfg, qtCtx, r, "Q3( Qt  context  share )");
	if (raw == EGL_NO_CONTEXT || pb == EGL_NO_SURFACE) {
		r.fail(QStringLiteral("Q3  Qt  EGLContext  share"
				       " A 'OBS  Qt '， EGLImage  B"));
		return;
	}
	r.add(QStringLiteral("Q3  Qt  EGLContext  share ****"
			    "OBS  gl-android.c:116  EGL_NO_CONTEXT"));

	GLuint progQt = 0, progRaw = 0;
	QString err;
	GLuint texRaw = 0, texQt = 0;

	if (!makeCurrent(dpy, pb, raw, r, "Q3(raw)"))
		goto out;
	progRaw = makeSamplerProgram(r, "Q3-raw");
	texRaw = makeRgba8Texture();
	if (!fillTexture(texRaw, kC4, &err)) {
		r.fail(QStringLiteral("Q3  %1").arg(err));
		goto out;
	}
	if (!makeCurrentTwo(dpy, draw, read, qtCtx, r, "Q3( Qt)"))
		goto out;
	progQt = makeSamplerProgram(r, "Q3-qt");
	{
		uint8_t out1[4] = {0, 0, 0, 0};
		GLenum bindErr = GL_NO_ERROR;
		QString serr;
		if (progQt && sampleTexture(texRaw, progQt, out1, &bindErr, &serr)) {
			if (closeTo(out1, kC4))
				r.add(QStringLiteral("Q3a PASS Qt Qt  %1"
						     "= OBS  / Qt")
					      .arg(px(out1)));
			else
				r.fail(QStringLiteral("Q3a FAILQt  %1 %2bindErr=0x%3")
					       .arg(px(out1), want(kC4)).arg((unsigned)bindErr, 0, 16));
		} else
			r.fail(QStringLiteral("Q3a %1").arg(serr));
	}

	texQt = makeRgba8Texture();
	if (fillTexture(texQt, kC5, &err)) {
		if (makeCurrent(dpy, pb, raw, r, "Q3(raw )")) {
			uint8_t out2[4] = {0, 0, 0, 0};
			GLenum b2 = GL_NO_ERROR;
			QString s2;
			if (progRaw && sampleTexture(texQt, progRaw, out2, &b2, &s2)) {
				if (closeTo(out2, kC5))
					r.add(QStringLiteral("Q3b PASSQt  %1"
							     "= Qt  / OBS")
						  .arg(px(out2)));
				else
					r.fail(QStringLiteral("Q3b FAIL %1 %2bindErr=0x%3")
						   .arg(px(out2), want(kC5)).arg((unsigned)b2, 0, 16));
			} else
				r.fail(QStringLiteral("Q3b %1").arg(s2));
			makeCurrentTwo(dpy, draw, read, qtCtx, r, "Q3( Qt)");
		}
	} else
		r.fail(QStringLiteral("Q3b Qt  %1").arg(err));

out:
	/* / share group
	 *  Qt  current  */
	eglMakeCurrent(dpy, pb, pb, EGL_NO_CONTEXT);
	eglDestroyContext(dpy, raw);
	eglDestroySurface(dpy, pb);
	makeCurrentTwo(dpy, draw, read, qtCtx, r, "Q3( Qt)");
	(void)progQt;
	(void)progRaw;
	(void)texRaw;
	(void)texQt;
	(void)w;
}

} // namespace

/* ==========================================================================
   W： EGL， GUI
   ========================================================================== */
QString runGlShareProbe()
{
	Rep r;
	r.add(QStringLiteral("=== 3-2  W EGL  EGL Qt==="));

	EGLDisplay dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
	if (dpy == EGL_NO_DISPLAY) {
		r.fail(QStringLiteral("eglGetDisplay  err=%1").arg(eglErrStr()));
		return r.lines.join('\n');
	}
	EGLint major = 0, minor = 0;
	/*  Qtlibobs  EGL_DEFAULT_DISPLAY** eglTerminate**
	 * terminate  display OBS  */
	if (eglInitialize(dpy, &major, &minor) != EGL_TRUE) {
		r.fail(QStringLiteral("eglInitialize  err=%1").arg(eglErrStr()));
		return r.lines.join('\n');
	}
	r.add(QStringLiteral("EGL %1.%2  Qt/libobs  default display").arg(major).arg(minor));

	EGLConfig cfg = chooseConfig(dpy, r, "W");
	if (!cfg)
		goto out_lines;

	{
		EGLContext ctxA = createCtx(dpy, cfg, EGL_NO_CONTEXT, r, "A()");
		EGLSurface pbA = makePbuffer(dpy, cfg, r, "A");
		EGLContext ctxB = EGL_NO_CONTEXT, ctxC = EGL_NO_CONTEXT;
		EGLSurface pbB = EGL_NO_SURFACE, pbC = EGL_NO_SURFACE;
		GLuint progA = 0, progB = 0, progC = 0;
		GLuint texA = 0, texImg = 0, texConsumer = 0;
		EGLImageKHR image = EGL_NO_IMAGE_KHR;
		EglImageApi eglImage = loadEglImageApi(r);
		QString err;

		do {
			if (ctxA == EGL_NO_CONTEXT || pbA == EGL_NO_SURFACE)
				break;
			if (!makeCurrent(dpy, pbA, ctxA, r, "A"))
				break;
			progA = makeSamplerProgram(r, "A");
			dumpExtensions(r, dpy);

			texA = makeRgba8Texture();
			if (!fillTexture(texA, kC1, &err)) {
				r.fail(QStringLiteral("A : %1").arg(err));
				break;
			}
			texImg = makeRgba8Texture();
			if (!fillTexture(texImg, kC1, &err)) {
				r.fail(QStringLiteral("A ( EGLImage): %1").arg(err));
				break;
			}
			r.add(QStringLiteral("A()  name=%1 / %2 %3")
				      .arg(texA).arg(texImg).arg(want(kC1)));

			/* --- W1B  A  A  --- */
			ctxB = createCtx(dpy, cfg, ctxA, r, "B(A)");
			pbB = makePbuffer(dpy, cfg, r, "B");
			if (ctxB != EGL_NO_CONTEXT && pbB != EGL_NO_SURFACE && makeCurrent(dpy, pbB, ctxB, r, "B")) {
				progB = makeSamplerProgram(r, "B");
				uint8_t out[4] = {0, 0, 0, 0};
				GLenum bindErr = GL_NO_ERROR;
				QString serr;
				if (progB && sampleTexture(texA, progB, out, &bindErr, &serr)) {
					if (closeTo(out, kC1))
						r.add(QStringLiteral("W1  PASS B  A  = %1bindErr=0x%2")
								  .arg(px(out)).arg((unsigned)bindErr, 0, 16));
					else
						r.fail(QStringLiteral("W1  FAIL B  %1 %2bindErr=0x%3")
							   .arg(px(out), want(kC1)).arg((unsigned)bindErr, 0, 16));
				} else
					r.fail(QStringLiteral("W1 %1").arg(serr));
			}

			/* --- W2C  W1  --- */
			ctxC = createCtx(dpy, cfg, EGL_NO_CONTEXT, r, "C()");
			pbC = makePbuffer(dpy, cfg, r, "C");
			if (ctxC == EGL_NO_CONTEXT || pbC == EGL_NO_SURFACE || !makeCurrent(dpy, pbC, ctxC, r, "C"))
				break;
			progC = makeSamplerProgram(r, "C");
			{
				uint8_t out[4] = {0, 0, 0, 0};
				GLenum bindErr = GL_NO_ERROR;
				QString serr;
				if (progC && sampleTexture(texA, progC, out, &bindErr, &serr)) {
					if (closeTo(out, kC1))
						r.fail(QStringLiteral("W2  FAIL %1   GL"
								       "W1").arg(px(out)));
					else
						r.add(QStringLiteral("W2  PASS %1  %2bindErr=0x%3"
								     "share group")
							  .arg(px(out), want(kC1)).arg((unsigned)bindErr, 0, 16));
				} else
					r.note(QStringLiteral("W2 %1").arg(serr));
			}

			/* --- W3EGLImage  --- */
			if (!eglImage.ok()) {
				r.fail(QStringLiteral("W3  eglCreateImageKHR/eglDestroyImageKHR"));
				break;
			}
			if (makeCurrent(dpy, pbA, ctxA, r, "A( image )")) {
				const EGLClientBuffer buf = (EGLClientBuffer)(uintptr_t)texImg;
				image = eglImage.create(dpy, ctxA, EGL_GL_TEXTURE_2D_KHR, buf, nullptr);
				r.add(QStringLiteral("eglCreateImageKHR(ctx=A) → %1 err=%2")
					      .arg(image == EGL_NO_IMAGE_KHR ? QStringLiteral("English text") : QStringLiteral("English text"), eglErrStr()));
				if (image == EGL_NO_IMAGE_KHR) {
					image = eglImage.create(dpy, EGL_NO_CONTEXT, EGL_GL_TEXTURE_2D_KHR, buf, nullptr);
					r.add(QStringLiteral("eglCreateImageKHR(ctx=NO_CONTEXT) → %1 err=%2")
							  .arg(image == EGL_NO_IMAGE_KHR ? QStringLiteral("English text") : QStringLiteral("English text"),
							       eglErrStr()));
				}
			}
			if (image == EGL_NO_IMAGE_KHR) {
				r.fail(QStringLiteral("W3 EGLImage  eglCreateImageKHR"
						       "A"));
				break;
			}

			auto *targetFn =
				(PFNGLEGLIMAGETARGETTEXTURE2DOESPROC)(intptr_t)eglGetProcAddress("glEGLImageTargetTexture2DOES");
			r.add(QStringLiteral("eglGetProcAddress(\"glEGLImageTargetTexture2DOES\") → %1")
				      .arg(targetFn ? QStringLiteral("English text") : QStringLiteral("NULL")));
			if (!targetFn) {
				r.fail(QStringLiteral("W3  glEGLImageTargetTexture2DOES"));
				break;
			}

			if (!makeCurrent(dpy, pbC, ctxC, r, "C( image )"))
				break;
			glGetError();
			texConsumer = makeRgba8Texture();
			targetFn(GL_TEXTURE_2D, (GLeglImageOES)image);
			{
				const GLenum terr = glGetError();
				r.add(QStringLiteral("C  glEGLImageTargetTexture2DOES  glGetError=0x%1")
					      .arg((unsigned)terr, 0, 16));
				if (terr != GL_NO_ERROR) {
					r.fail(QStringLiteral("W3  EGLImage"));
					break;
				}
				uint8_t out[4] = {0, 0, 0, 0};
				GLenum bindErr = GL_NO_ERROR;
				QString serr;
				if (!(progC && sampleTexture(texConsumer, progC, out, &bindErr, &serr))) {
					r.fail(QStringLiteral("W3 %1").arg(serr));
					break;
				}
				if (closeTo(out, kC1))
					r.add(QStringLiteral("W3  PASS C  EGLImage  %1"
							     "share")
						  .arg(px(out)));
				else
					r.fail(QStringLiteral("W3  FAILEGLImage  %1 %2bindErr=0x%3")
						   .arg(px(out), want(kC1)).arg((unsigned)bindErr, 0, 16));

				/* --- W4 image --- */
				if (makeCurrent(dpy, pbA, ctxA, r, "A()") && fillTexture(texImg, kC2, &err)) {
					if (makeCurrent(dpy, pbC, ctxC, r, "C()")) {
						uint8_t out2[4] = {0, 0, 0, 0};
						GLenum b2 = GL_NO_ERROR;
						QString s2;
						if (progC && sampleTexture(texConsumer, progC, out2, &b2, &s2)) {
							if (closeTo(out2, kC2))
								r.add(QStringLiteral("W4 PASSA  %1 C  image  %2"
										     "image").arg(want(kC2), px(out2)));
							else if (closeTo(out2, kC1))
								r.note(QStringLiteral("W4 C  %1 %2"
										     "image")
									       .arg(px(out2), want(kC2)));
							else
								r.fail(QStringLiteral("W4  %1 %2  %3")
									   .arg(px(out2), want(kC2), want(kC1)));
						}
					}
				} else
					r.fail(QStringLiteral("W4 A  %1").arg(err));
			}
		} while (false);

		if (image != EGL_NO_IMAGE_KHR && eglImage.destroy)
			eglImage.destroy(dpy, image);
		eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
		if (ctxC != EGL_NO_CONTEXT)
			eglDestroyContext(dpy, ctxC);
		if (ctxB != EGL_NO_CONTEXT)
			eglDestroyContext(dpy, ctxB);
		if (ctxA != EGL_NO_CONTEXT)
			eglDestroyContext(dpy, ctxA);
		if (pbC != EGL_NO_SURFACE)
			eglDestroySurface(dpy, pbC);
		if (pbB != EGL_NO_SURFACE)
			eglDestroySurface(dpy, pbB);
		if (pbA != EGL_NO_SURFACE)
			eglDestroySurface(dpy, pbA);
		(void)progA;
		(void)progB;
		(void)progC;
		(void)texConsumer;
	}

out_lines:
	r.add(r.ok ? QStringLiteral("=== W  W1/W2/W3/W4  ===")
		   : QStringLiteral("=== W  FAIL ==="));

	for (const QString &l : r.lines)
		PPLOG(l.toUtf8().constData());
	return r.lines.join('\n');
}

/* ==========================================================================
   Q + S：QOpenGLWidget ， GUI
   ========================================================================== */
QString runQtGlProbe(QWidget *host)
{
	Rep r;
	r.add(QStringLiteral("=== 3-2  QQOpenGLWidget  Qt 6.9.3 + Android  ==="));

	if (!host) {
		r.fail(QStringLiteral("Q/S"));
	} else {
		auto *w1 = new ShareProbeWidget(host, "W1");
		auto *w2 = new ShareProbeWidget(host, "W2");
		w1->setGeometry(8, 8, 150, 110);
		w2->setGeometry(8, 130, 150, 110);
		w1->setObjectName("obsProbe1");
		w2->setObjectName("obsProbe2");

		QEventLoop loop;
		auto step = [&loop, w1, w2]() {
			if (w1->painted && w2->painted)
				loop.quit();
		};
		w1->afterPaint = step;
		w2->afterPaint = step;
		w1->onFirstPaint = [&r](ShareProbeWidget &self) {
			runQtUserContextTest(self, r);
			runQtShareExperiment(self, r);
		};

		w1->show();
		w2->show();
		w1->raise();
		w2->raise();
		QTimer::singleShot(6000, &loop, &QEventLoop::quit);
		loop.exec();

		r.add(QStringLiteral("host->winId()=%1 windowHandle=%2")
			      .arg((quintptr)host->winId(), 0, 16)
			      .arg((quintptr)host->windowHandle(), 0, 16));
		for (ShareProbeWidget *w : {w1, w2}) {
			if (!w->painted) {
				r.fail(QStringLiteral("%1  paintGL6   Qt/"
						       "QOpenGLWidget  GL  Q")
						   .arg(w->tag));
				continue;
			}
			r.add(QStringLiteral("%1winId=%2 windowHandle=%3 isValid=%4 =%5x%6")
				      .arg(w->tag)
				      .arg((quintptr)w->wid, 0, 16)
				      .arg((quintptr)w->windowHandle(), 0, 16)
				      .arg((int)w->glValid)
				      .arg(w->width())
				      .arg(w->height()));
			r.add(QStringLiteral("%1defaultFramebufferObject=%2 paintGL  GL_FRAMEBUFFER_BINDING=%3  %4")
				      .arg(w->tag)
				      .arg(w->fbo)
				      .arg(w->fboBound)
				      .arg(w->fboBound == (GLint)w->fbo
						       ? QStringLiteral("FBO")
						       : (w->fboBound == 0
							      ? QStringLiteral("0"
									       "defaultFramebufferObject")
							      : QStringLiteral("defaultFramebufferObject"))));
			r.add(QStringLiteral("%1：QOpenGLContext=%2 EGLContext=%3 EGL_DRAW=%4 EGL_READ=%5")
				      .arg(w->tag)
				      .arg((quintptr)w->ctx, 0, 16)
				      .arg((quintptr)w->eglCtx, 0, 16)
				      .arg((quintptr)w->eglDraw, 0, 16)
				      .arg((quintptr)w->eglRead, 0, 16));
			r.add(QStringLiteral("%1DRAW  %2x%3 surface_type=0x%4 err=0x%5 %6")
				      .arg(w->tag)
				      .arg(w->drawW)
				      .arg(w->drawH)
				      .arg((int)w->drawType, 0, 16)
				      .arg((unsigned)w->drawQueryErr, 0, 16)
				      .arg(w->drawQueryNote.isEmpty()
						   ? QStringLiteral("=%1x%2")
							     .arg(int(w->width() * w->devicePixelRatioF()))
							     .arg(int(w->height() * w->devicePixelRatioF()))
						   : w->drawQueryNote));
			r.add(QStringLiteral("%1：GL_VERSION=%2").arg(w->tag, w->glVersion));
		}

		/* S Qt  EGL surface  "English text"
		 * **** EGL_NO_SURFACE(0)
		 * "English text""current"
		 * W1=0fd0 / W2=0 "English text""English text" */
		if (w1->painted && w2->painted) {
			const int dpW1 = int(w1->width() * w1->devicePixelRatioF());
			const int dpH1 = int(w1->height() * w1->devicePixelRatioF());
			const bool noSurf[2] = {w1->eglDraw == EGL_NO_SURFACE, w2->eglDraw == EGL_NO_SURFACE};

			/* "English text"
			 * Qt  pbuffer  */
			const bool selfSized[2] = {
				w1->drawW == dpW1 && w1->drawH == dpH1,
				w2->drawW == (int)(w2->width() * w2->devicePixelRatioF()) &&
					w2->drawH == (int)(w2->height() * w2->devicePixelRatioF())};

			if (noSurf[0] && noSurf[1])
				r.add(QStringLiteral("S  widget  paintGL  current  FBO"
						     "\"\"QTToGSWindow"
						     "success=false"));
			else if (selfSized[0] || selfSized[1])
				r.fail(QStringLiteral("S  widget  DRAW  =="
						       "W1 %1x%2 vs %3x%4 / W2 %5x%6 vs %7x%8 Qt"
						       "B  8.16")
						   .arg(w1->drawW).arg(w1->drawH).arg(dpW1).arg(dpH1)
						   .arg(w2->drawW).arg(w2->drawH)
						   .arg(int(w2->width() * w2->devicePixelRatioF()))
						   .arg(int(w2->height() * w2->devicePixelRatioF())));
			else if (noSurf[0] != noSurf[1])
				r.note(QStringLiteral("S  widget  current"
						      "W1 DRAW=%1 %2x%3 / W2 DRAW=%4 %5x%6"
						      "\" widget  surface\"English text"
						      "A")
					       .arg((quintptr)w1->eglDraw, 0, 16).arg(w1->drawW).arg(w1->drawH)
					       .arg((quintptr)w2->eglDraw, 0, 16).arg(w2->drawW).arg(w2->drawH));
			else
				r.note(QStringLiteral("S  current"
						      "W1 %1x%2 / W2 %3x%4%5  pbuffer"
						      "\"\"")
					       .arg(w1->drawW).arg(w1->drawH).arg(w2->drawW).arg(w2->drawH)
					       .arg(w1->eglDraw == w2->eglDraw ? QStringLiteral("English text")
									       : QStringLiteral("English text")));
		} else {
			r.note(QStringLiteral("S  widget"));
		}

		/*  eglMakeCurrentQt   "paintGL" */
		const QImage img = w1->glValid ? w1->grabFramebuffer() : QImage();
		if (img.isNull()) {
			r.fail(QStringLiteral("w1->grabFramebuffer()    eglMakeCurrent"
					       "Qt"));
		} else {
			r.add(QStringLiteral("grabFramebuffer %1x%2  %3  paintGL  clearColor"
					     "13,153,89）→ %4")
				      .arg(img.width())
				      .arg(img.height())
				      .arg(img.pixelColor(img.width() / 2, img.height() / 2).name(QColor::HexRgb),
					   QStringLiteral("English text")));
		}

		delete w1;
		delete w2;
		QCoreApplication::processEvents();
	}

	r.add(r.ok ? QStringLiteral("=== Q  Q/S  ===")
		   : QStringLiteral("=== Q  FAIL ==="));

	for (const QString &l : r.lines)
		PPLOG(l.toUtf8().constData());
	return r.lines.join('\n');
}
