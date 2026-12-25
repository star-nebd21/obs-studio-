# OBS CMake Android platform module
#
# bionic  POSIX libm/pthread  libobs  Linux

# * obs-nix.c        -> obs-android.c       /
# * os_generate_uuid -> platform-android.c  NDK  libuuid
# # ""
# * obs-nix-platform.c   static enum +  display  X11/Wayland
# Linux  os-linux.cmake  OBSBasic.cpp(isWayland)
# importers/studio.cpp  obs_get_nix_platform()
# undefined symbolpass-7 Android  __ANDROID__
# null  1  AAudio/OpenSLES

target_sources(
  libobs
  PRIVATE
    obs-android.c
    obs-nix-platform.c
    audio-monitoring/null/null-audio-monitoring.c
    util/pipe-posix.c
    util/platform-android.c
    util/platform-nix.c
    util/threading-posix.c
    util/threading-posix.h
)

target_compile_definitions(libobs PRIVATE OBS_INSTALL_PREFIX="${OBS_INSTALL_PREFIX}")

# mediandkFFmpeg --enable-mediacodec  AMediaCodec*/AMediaFormat* NDK stub  API 29
# Android  android-29 minSdk 29
target_link_libraries(libobs PRIVATE ${CMAKE_DL_LIBS} m log android mediandk)

# FFmpeg  adrp+add  ff_*  .dynsym
# lld  "relocation R_AARCH64_ADR_PREL_PG_HI21 cannot be used against symbol"
# .symtab libobs.so
target_link_options(libobs PRIVATE -Wl,--exclude-libs,ALL)
