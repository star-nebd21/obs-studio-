cmake_minimum_required(VERSION 3.28...3.30)

add_library(android-capture MODULE)
add_library(OBS::android-capture ALIAS android-capture)

target_sources(android-capture PRIVATE uvc-input.c)
target_link_libraries(android-capture PRIVATE OBS::libobs)

if(OS_ANDROID)
  #  2  2  USB ， deps-android/prebuilt/<ABI>（）：
  #   libusb-1.0.a   -> Android  root ：NO_DEVICE_DISCOVERY + libusb_wrap_sys_device()
  #                      Java  fd（nikon-source ）
  #   libturbojpeg.a -> MJPEG  -> BGRA
  #  libuvc.a + libjpeg.a ：libuvc 0.0.7  uvc_init(NULL)
  # libusb ， NETLINK_KOBJECT_UEVENT socket，Android  SELinux
  # （ -1），（own_usb_ctx=0 ）
  #  UVC /probe-commit/payload  uvc-input.c
  # ，（） .so  APK ——  packaging
  #
  #  deps  config/.pc：
  # （/home/bbpcs/deps-work/prefix/<ABI>），
  #
  # CMAKE_PREFIX_PATH ：Android
  # "<NDK>/toolchains/llvm/prebuilt/linux-x86_64"，
  # "/deps/prebuilt/x86_64;/ndk/.../linux-x86_64/lib"
  # ， usb  deps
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
        "android-capture: CMAKE_PREFIX_PATH（=${CMAKE_PREFIX_PATH}） lib/libusb-1.0.a + "
        "lib/libturbojpeg.a deps-android， -DCMAKE_PREFIX_PATH=<deps-android/prebuilt/<ABI>> configure")
  endif()
  message(STATUS "android-capture: USB deps  = ${_android_deps}")

  find_library(ANDROID_LIBUSB_LIBRARY NAMES usb-1.0 libusb-1.0 PATHS "${_android_deps}/lib" NO_DEFAULT_PATH REQUIRED)
  find_library(ANDROID_TURBOJPEG_LIBRARY NAMES turbojpeg libturbojpeg PATHS "${_android_deps}/lib" NO_DEFAULT_PATH
               REQUIRED)
  find_path(ANDROID_USB_INCLUDE_DIR NAMES libusb-1.0/libusb.h turbojpeg.h PATHS "${_android_deps}/include"
            NO_DEFAULT_PATH REQUIRED)

  target_include_directories(android-capture PRIVATE "${ANDROID_USB_INCLUDE_DIR}")
  #  libobs + turbojpeg + libusb， libandroid（ android-camera ）
  target_link_libraries(android-capture PRIVATE "${ANDROID_TURBOJPEG_LIBRARY}" "${ANDROID_LIBUSB_LIBRARY}")
endif()

set_target_properties_obs(android-capture PROPERTIES FOLDER plugins/android-capture PREFIX "")
