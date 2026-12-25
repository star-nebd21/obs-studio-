// 1  libobs obs_startup / obs_shutdown
#pragma once

#include <QString>

// OBS_ROOT_PATH libobs  blog  startup/shutdown
// / logcat  OBS-SMOKE
QString runObsSmoke();

// M2obs_reset_video  GLES    effect    +
QString runObsRenderSmoke();

// M3obs_load_all_modules image-source / obs-x264 / obs-encode-sink
// color source   x264  H.264 Annex-B  NAL
QString runObsModuleSmoke();

// 2  A1android-audio AAudio
// obs_reset_audio    android_audio_input
// obs_source_add_audio_capture_callback //"
// AAudio  obs_source_output_audio  libobs "
QString runObsAudioSmoke();

// 2  A2USB fd  + android-capture
// obs_load_all_modules  libusb/libuvc/libjpeg   JNI
// UsbManager  usb.host    fd=0 / fd=-1 / fd=/dev/null
// blog
// OTG plan.md 8.8  10
QString runObsUsbSmoke();

// 2  A3USB  +  +
// Java ObsUsbHostUsbManager/receiver  obs_usb_host.cpp
// libobs obs_android_usb_*   android-capture  fd
// "English text" OTGplan.md 8.8  10
QString runObsUsbHostSmoke();

// 2  A4 +  + /EXCLUSIVE/MMAP
// Java ObsAudioHostAudioManager.getDevices + AudioDeviceCallback/receiver
// obs_audio_host.cpp  libobs obs_android_audio_*   android-audio  id
// AAudioStreamBuilder_setDeviceId()
// USB ****"English text"
// MMAP AAudio  MMAP  API 36  API 35
QString runObsAudioHostSmoke();

// 3   S1swapchain
// Java ObsDisplayHostSurfaceView + z  + surface   obs_display_host.cpp
// ANativeWindow_fromSurface libobs obs_display_create
// gl-android  eglCreateWindowSurface/eglSwapBuffers
// Qt  attach  surfaceCreated UI
// main.cpp window.show()
// obs_shutdown
QString runObsSwapchainSmoke();
