/* Android(GLES)  glad  gles2.h
 * libobs-opengl  #include <glad/gl.h> glad  glad-gles
 *
 * EGL    NDK  <EGL/egl.h>  libEGL gen-glad-gles.sh
 *
 * libobs-opengl  5  GL grep -o 'GLAD_GL[A-Z0-9_]*' libobs-opengl/
 *  GLES  GL_VERSION_1_0..4_6
 * GLES  0 */
#ifndef OBS_GLAD_GLES_SHIM_H
#define OBS_GLAD_GLES_SHIM_H

#include <glad/gles2.h>

/* gl_init_extensions() Android  GLES 3.1 gl-subsystem.c
 *  glad2  GLES  GLAD_GL_ GLAD_GL_ES_VERSION_3_1 */
#define GLAD_GL_VERSION_3_3 GLAD_GL_ES_VERSION_3_1
/*  debug  GL 4.3 / ARB_debug_outputGLES  ES 3.2 -> "English text" */
#define GLAD_GL_VERSION_4_3 0
#define GLAD_GL_ARB_debug_output 0
/* glCopyImageSubData GLES  COPY_TYPE_FBO_BLIT */
#define GLAD_GL_ARB_copy_image 0
#define GLAD_GL_NV_copy_image 0

#endif /* OBS_GLAD_GLES_SHIM_H */
