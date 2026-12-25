cmake_minimum_required(VERSION 3.28...3.30)

# Android(GLES)  glad .qoder/gen-glad-gles.sh （glad2 2.0.8）
#
# / deps/glad （obsglad / OBS::glad）：
# libobs-opengl  `target_link_libraries(... OBS::glad)` ，
#  libobs-opengl/CMakeLists.txt  OS_ANDROID  add_subdirectory
#  libobs-opengl （ OBS::glad  linux-capture /
# linux-pipewire / obs-nvenc，Android ）
#
# ：
#   -  find_package(OpenGL)：Android  GL， NDK  EGL/GLESv3
#   -  glad  EGL/eglplatform.h  KHR/khrplatform.h：NDK sysroot
#     ， include ，/ABI  sysroot

add_library(obsglad OBJECT)
add_library(OBS::glad ALIAS obsglad)

target_sources(
  obsglad
  PRIVATE
    src/gles2.c
    include/glad/gles2.h
    include/glad/glad.h
)

target_include_directories(obsglad PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")

#  glad  EGL， #include <glad/egl.h> —— ，
#  EGL ， NDK sysroot  <EGL/egl.h>
#  gles2.c:959  file not found
target_compile_definitions(obsglad PUBLIC GLAD_GLES2_USE_SYSTEM_EGL=1)

#  loader  eglGetProcAddress + dlsym（ libobs-opengl/gl-android.c  get_proc_address）
#  glad  gladLoaderLoadGLES2() ， eglGetProcAddress，
#  EGL Android  dl  libc， -ldl
target_link_libraries(obsglad PUBLIC EGL GLESv3)

set_target_properties(obsglad PROPERTIES FOLDER deps POSITION_INDEPENDENT_CODE TRUE)
