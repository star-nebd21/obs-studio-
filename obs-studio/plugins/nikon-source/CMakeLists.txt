cmake_minimum_required(VERSION 3.28...3.30)

add_library(nikon-source MODULE)
add_library(OBS::nikon-source ALIAS nikon-source)

target_sources(nikon-source PRIVATE nikon-source.c)
target_link_libraries(nikon-source PRIVATE OBS::libobs)

if(OS_ANDROID)
  # Nikon Webcam ， deps-android/prebuilt/<ABI>（）：
  #   libusb-1.0.a   -> Android  root ：libusb_wrap_sys_device()  Java  fd
  #   libturbojpeg.a -> Live View JPEG -> BGRA
  # ，（） .so  APK ——  android-capture
  #
  # CMAKE_PREFIX_PATH （Android  NDK ，），
  #  ——  android-capture/CMakeLists.txt
  set(_android_deps "")
  foreach(_p IN LISTS CMAKE_PREFIX_PATH)
    if(EXISTS "${_p}/lib/libusb-1.0.a" AND EXISTS "${_p}/lib/libturbojpeg.a")
      set(_android_deps "${_p}")
      break()
    endif()
  endforeach()

  if(NOT _android_deps)
    message(
      FATAL_ERROR
        "nikon-source: CMAKE_PREFIX_PATH（=${CMAKE_PREFIX_PATH}） lib/libusb-1.0.a + "
        "lib/libturbojpeg.a deps-android， -DCMAKE_PREFIX_PATH=<deps-android/prebuilt/<ABI>> configure")
  endif()
  message(STATUS "nikon-source: deps  = ${_android_deps}")

  find_library(ANDROID_LIBUSB_LIBRARY NAMES usb-1.0 libusb-1.0 PATHS "${_android_deps}/lib" NO_DEFAULT_PATH REQUIRED)
  find_library(ANDROID_TURBOJPEG_LIBRARY NAMES turbojpeg libturbojpeg PATHS "${_android_deps}/lib" NO_DEFAULT_PATH
               REQUIRED)
  find_path(ANDROID_NIKON_INCLUDE_DIR NAMES libusb-1.0/libusb.h turbojpeg.h PATHS "${_android_deps}/include"
            NO_DEFAULT_PATH REQUIRED)

  target_include_directories(nikon-source PRIVATE "${ANDROID_NIKON_INCLUDE_DIR}")
  #  libobs + turbojpeg + libusb， libandroid（ android-camera ）
  target_link_libraries(nikon-source PRIVATE "${ANDROID_TURBOJPEG_LIBRARY}" "${ANDROID_LIBUSB_LIBRARY}")
endif()

set_target_properties_obs(nikon-source PROPERTIES FOLDER plugins/nikon-source PREFIX "")
