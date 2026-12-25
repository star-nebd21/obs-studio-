cmake_minimum_required(VERSION 3.28...3.30)

add_library(android-audio MODULE)
add_library(OBS::android-audio ALIAS android-audio)

target_sources(android-audio PRIVATE aaudio-input.c)
# aaudio  NDK （API 26+）： sysroot ，
#  /system/lib64/libaaudio.so ，（） APK
target_link_libraries(android-audio PRIVATE OBS::libobs aaudio)

set_target_properties_obs(android-audio PROPERTIES FOLDER plugins/android-audio PREFIX "")
