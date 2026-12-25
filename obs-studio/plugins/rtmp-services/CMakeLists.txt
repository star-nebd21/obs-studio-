cmake_minimum_required(VERSION 3.28...3.30)

option(ENABLE_SERVICE_UPDATES "Checks for service updates" ON)

#  9：Android " obsproject.com " ——
# （data/services.json  APK， 83 ） libcurl（deps-android
# libcurl.a / mbedtls ）， CA ：update_info_* ，
# file-updater-android-stub.c ， busy-wait（）
if(OS_ANDROID)
  set(ENABLE_SERVICE_UPDATES OFF)
endif()

set(
  RTMP_SERVICES_URL
  "https://obsproject.com/obs2_update/rtmp-services"
  CACHE STRING
  "Default services package URL"
  FORCE
)
mark_as_advanced(RTMP_SERVICES_URL)

if(NOT OS_ANDROID AND NOT TARGET OBS::file-updater)
  add_subdirectory("${CMAKE_SOURCE_DIR}/shared/file-updater" "${CMAKE_BINARY_DIR}/shared/file-updater")
endif()

find_package(jansson REQUIRED)
if(OS_ANDROID)
  #  libcurl  OBS::file-updater  INTERFACE （ INTERFACE
  # CURL::libcurl），Android  ——  service-specific/{nimotv,showroom}.c
  # （）deps-android  libcurl.a（mbedtls ），
  # frontend/CMakeLists.txt:13  Android  find_package(CURL REQUIRED) ，
  find_package(CURL REQUIRED)
endif()

add_library(rtmp-services MODULE)
add_library(OBS::rtmp-services ALIAS rtmp-services)

target_sources(
  rtmp-services
  PRIVATE
    rtmp-common.c
    rtmp-custom.c
    rtmp-format-ver.h
    rtmp-services-main.c
    service-specific/amazon-ivs.c
    service-specific/amazon-ivs.h
    service-specific/dacast.c
    service-specific/dacast.h
    service-specific/nimotv.c
    service-specific/nimotv.h
    service-specific/service-ingest.c
    service-specific/service-ingest.h
    service-specific/showroom.c
    service-specific/showroom.h
    service-specific/twitch.c
    service-specific/twitch.h
)

if(OS_ANDROID)
  # update_info_destroy  service-specific/{service-ingest,dacast}.c  obs_module_unload()
  # ****（ ENABLE_SERVICE_UPDATES ），"" ——
  # ，
  target_sources(rtmp-services PRIVATE file-updater-android-stub.c)
  # <file-updater/file-updater.h>  include  OBS::file-updater  INTERFACE ，
  # （shared/file-updater/CMakeLists.txt:10）——
  # shared/file-updater/file-updater/file-updater.h， "file not found"（ 7  FAILED）
  target_include_directories(rtmp-services PRIVATE "${CMAKE_SOURCE_DIR}/shared/file-updater")
endif()

target_compile_definitions(
  rtmp-services
  PRIVATE SERVICES_URL="${RTMP_SERVICES_URL}" $<$<BOOL:${ENABLE_SERVICE_UPDATES}>:ENABLE_SERVICE_UPDATES>
)

target_link_libraries(rtmp-services PRIVATE OBS::libobs jansson::jansson)
if(OS_ANDROID)
  # ： 8  `ld.lld: error: undefined symbol: curl_easy_*`，
  # nimotv.c:76  nimotv_get_ingest()  showroom.c:111  showroom_get_ingest() ——
  # （ target_sources ），**** services.json
  # （curl_obs_set_revoke_setting ： util/curl/curl-helper.h:29/33 ，
  #  Windows ，）
  target_link_libraries(rtmp-services PRIVATE CURL::libcurl)
else()
  target_link_libraries(rtmp-services PRIVATE OBS::file-updater)
endif()

# Remove once jansson has been fixed on obs-deps
target_link_options(rtmp-services PRIVATE $<$<PLATFORM_ID:Windows>:/IGNORE:4098>)

if(OS_WINDOWS)
  configure_file(cmake/windows/obs-module.rc.in rtmp-services.rc)
  target_sources(rtmp-services PRIVATE rtmp-services.rc)
endif()

set_target_properties_obs(rtmp-services PROPERTIES FOLDER plugins PREFIX "")
