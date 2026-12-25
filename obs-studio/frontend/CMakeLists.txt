cmake_minimum_required(VERSION 3.28...3.30)

add_subdirectory(api)

if(NOT ENABLE_FRONTEND)
  target_disable_feature(obs "User Interface")
  return()
else()
  target_enable_feature(obs "User Interface")
endif()

find_package(FFmpeg REQUIRED COMPONENTS avcodec avutil avformat)
find_package(CURL REQUIRED)

if(NOT TARGET OBS::json11)
  add_subdirectory("${CMAKE_SOURCE_DIR}/deps/json11" json11)
endif()

if(NOT TARGET OBS::libobs)
  add_subdirectory("${CMAKE_SOURCE_DIR}/libobs" libobs)
endif()

if(NOT TARGET OBS::bpm)
  add_subdirectory("${CMAKE_SOURCE_DIR}/shared/bpm" bpm)
endif()

if(NOT TARGET OBS::qt-obs-spinbox)
  add_subdirectory("${CMAKE_SOURCE_DIR}/shared/qt/obs-spinbox" obs-spinbox)
endif()

if(OS_ANDROID)
  # 3-2 ②：Android "" —— Qt for Android  APK  QtActivity
  #  System.loadLibrary  Java  dlsym("main")
  #  qt_add_executable （ Qt6CoreMacros.cmake:723-743 _qt_internal_create_executable：
  # Android  add_library(MODULE) + CXX_VISIBILITY_PRESET default + _<abi> SUFFIX，
  #  default  main  dlsym ）
  #
  # qt_add_executable  Qt6::Core  module，（Widgets/Network/Svg/Xml）
  #  56  include  ——  34  target_link_libraries，，
  #  find  Corefind_package （）
  find_package(Qt6 REQUIRED COMPONENTS Core)
  qt_add_executable(obs-studio)
else()
  add_executable(obs-studio)
endif()
if(OS_ANDROID)
  # Android  obs-studio  MODULE （ _qt_internal_create_executable ），
  #  ——  add_executable ，CMake  configure
  #  OBS::studio（grep ），
  add_library(OBS::studio ALIAS obs-studio)
else()
  add_executable(OBS::studio ALIAS obs-studio)
endif()

target_link_libraries(
  obs-studio
  PRIVATE
    CURL::libcurl
    FFmpeg::avcodec
    FFmpeg::avutil
    FFmpeg::avformat
    OBS::libobs
    OBS::frontend-api
    OBS::json11
    OBS::bpm
    OBS::qt-obs-spinbox
)

include(cmake/ui-components.cmake)
include(cmake/ui-dialogs.cmake)
include(cmake/ui-docks.cmake)
include(cmake/feature-importers.cmake)
include(cmake/feature-plugin-manager.cmake)
include(cmake/ui-models.cmake)
include(cmake/ui-oauth.cmake)
include(cmake/feature-browserpanels.cmake)
include(cmake/ui-qt.cmake)
include(cmake/ui-settings.cmake)
include(cmake/ui-utility.cmake)
include(cmake/ui-widgets.cmake)
include(cmake/ui-wizards.cmake)

if(NOT OAUTH_BASE_URL)
  set(OAUTH_BASE_URL "https://auth.obsproject.com/" CACHE STRING "Default OAuth base URL")
  mark_as_advanced(OAUTH_BASE_URL)
endif()
include(cmake/feature-twitch.cmake)
include(cmake/feature-restream.cmake)
include(cmake/feature-youtube.cmake)
include(cmake/feature-whatsnew.cmake)
include(cmake/feature-idian-playground.cmake)

configure_file(cmake/templates/ui-config.h.in ui-config.h)

target_sources(
  obs-studio
  PRIVATE obs-main.cpp OBSStudioAPI.cpp OBSStudioAPI.hpp OBSApp.cpp OBSApp.hpp OBSApp_Themes.cpp ui-config.h
)

if(OS_WINDOWS)
  include(cmake/os-windows.cmake)
elseif(OS_MACOS)
  include(cmake/os-macos.cmake)
elseif(OS_ANDROID)
  include(cmake/os-android.cmake)
elseif(OS_LINUX)
  include(cmake/os-linux.cmake)
elseif(OS_FREEBSD OR OS_OPENBSD)
  include(cmake/os-freebsd.cmake)
endif()

foreach(graphics_library IN ITEMS opengl metal d3d11)
  string(TOUPPER ${graphics_library} graphics_library_U)
  if(TARGET OBS::libobs-${graphics_library})
    target_compile_definitions(
      obs-studio
      PRIVATE
        DL_${graphics_library_U}="$<$<IF:$<PLATFORM_ID:Windows>,TARGET_FILE_NAME,TARGET_SONAME_FILE_NAME>:OBS::libobs-${graphics_library}>"
    )
  else()
    target_compile_definitions(obs-studio PRIVATE DL_${graphics_library_U}="")
  endif()
endforeach()

get_property(obs_module_list GLOBAL PROPERTY OBS_MODULES_ENABLED)
list(JOIN obs_module_list "|" SAFE_MODULES)
target_compile_definitions(obs-studio PRIVATE "SAFE_MODULES=\"${SAFE_MODULES}\"")

get_target_property(target_sources obs-studio SOURCES)
if(OS_ANDROID)
  # 3-2 ②：qt_add_resources（ cmake/os-android.cmake） qrc_*.cpp
  # SOURCES， .qt/rcc/ ； source_group(TREE
  # "${CMAKE_CURRENT_SOURCE_DIR}")  ROOT ， configure
  # （："source_group ROOT: .../frontend is not a prefix of file:
  #  .../.qt/rcc/qrc_obsdata.cpp"） IDE ，
  list(FILTER target_sources EXCLUDE REGEX "/[.]qt/")
endif()
set(target_cpp_sources ${target_sources})
set(target_hpp_sources ${target_sources})
set(target_qt_sources ${target_sources})
list(FILTER target_cpp_sources INCLUDE REGEX ".+\\.(cpp|mm|c|m)")
list(SORT target_cpp_sources COMPARE NATURAL CASE SENSITIVE ORDER ASCENDING)
list(FILTER target_hpp_sources INCLUDE REGEX ".+\\.(hpp|h)")
list(SORT target_hpp_sources COMPARE NATURAL CASE SENSITIVE ORDER ASCENDING)
list(FILTER target_qt_sources INCLUDE REGEX ".+\\.(ui|qrc)")
list(SORT target_qt_sources COMPARE NATURAL CASE SENSITIVE ORDER ASCENDING)
source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" PREFIX "Source Files" FILES ${target_cpp_sources})
source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" PREFIX "Header Files" FILES ${target_hpp_sources})
source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" PREFIX "Qt Files" FILES ${target_qt_sources})

if(OS_ANDROID)
  # Qt  _qt_internal_android_create_runner_wrapper（Qt6AndroidMacros.cmake:1763-1779）
  # OUTPUT_NAME **** configure_file ， ——
  #  "$<IF:$<PLATFORM_ID:Windows>,obs64,obs>" ， Windows
  # ，configure  "configure_file Problem configuring file"
  # Android  MODULE  libobs_<abi>.so（_<abi>  Qt  SUFFIX，
  #  OUTPUT_NAME ）， obs
  set(obs_output_name "obs")
else()
  set(obs_output_name "$<IF:$<PLATFORM_ID:Windows>,obs64,obs>")
endif()

set_target_properties_obs(obs-studio PROPERTIES FOLDER frontend OUTPUT_NAME "${obs_output_name}")
