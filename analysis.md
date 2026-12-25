# OBS-for-Android Repository Analysis

## Summary

This repository is an Android port of OBS Studio 32.2.1. The Android build is a native
`arm64-v8a` application packaged with Qt and Gradle. The repository combines the OBS
source tree, Android-specific native plugins and Java hosts, Android cross-compilation
dependencies, a smaller Qt smoke-test shell, and an WSL2 build script.

## Repository Structure

| Path | Purpose |
|---|---|
| `README.md` | Project overview, requirements, build instructions, verified features, and troubleshooting |
| `LICENSE` | GPL license text |
| `obs-studio/` | OBS source tree and Android port modifications |
| `android-shell/` | Minimal Qt Android regression shell |
| `deps-android/` | Android dependency download and cross-compilation scripts |
| `scripts/build-frontend-apk-wsl.sh` | Primary frontend APK build, signing, verification, and archiving script |
| `analysis.md` | Repository analysis and build documentation |

## Main Source Areas

| Path | Contents and purpose |
|---|---|
| `obs-studio/libobs/` | OBS core engine, scenes, sources, audio, callbacks, utilities, and platform API |
| `obs-studio/libobs-opengl/` | OpenGL renderer, including the Android GLES/EGL implementation |
| `obs-studio/frontend/` | Qt frontend, Android UI integration, settings, sources, widgets, and resources |
| `obs-studio/frontend/cmake/android/` | Android manifest, Java host classes, resources, permissions, and package integration |
| `obs-studio/plugins/android-audio/` | Android AAudio input plugin |
| `obs-studio/plugins/android-camera/` | Android Camera2 NDK input plugin |
| `obs-studio/plugins/android-screen/` | Android MediaProjection and VirtualDisplay screen-capture plugin |
| `obs-studio/plugins/android-capture/` | Android USB UVC camera plugin |
| `obs-studio/plugins/nikon-source/` | Nikon PTP camera source |
| `obs-studio/plugins/obs-ffmpeg/` | FFmpeg encoder, muxer, and media integration |
| `obs-studio/plugins/obs-x264/` | x264 encoder integration |
| `obs-studio/plugins/obs-outputs/` | Recording and RTMP output implementation |
| `obs-studio/plugins/obs-filters/` | OBS audio and video filters |
| `obs-studio/plugins/text-freetype2/` | FreeType text source |
| `obs-studio/plugins/rtmp-services/` | RTMP service metadata and service lookup |
| `obs-studio/shared/` | Shared playback, IPC, scripting, Qt, and utility components |
| `obs-studio/deps/` | Source dependencies integrated directly with OBS |
| `obs-studio/cmake/` | CMake platform detection, Android configuration, helpers, and finders |
| `obs-studio/test/` | Test input and platform test support |
| `obs-studio/docs/` | Sphinx documentation sources |
| `obs-studio/build-aux/` | Desktop release packaging helpers |

## Android Java and Native Integration

| File or area | Responsibility |
|---|---|
| `frontend/cmake/android/AndroidManifest.xml` | Package identity, SDK levels, permissions, foreground service, and activity configuration |
| `ObsPermissionHost.java` | Requests and reports Android runtime permissions |
| `ObsProjectionHost.java` | Manages MediaProjection screen capture |
| `ObsUsbHost.java` | Opens USB devices and passes file descriptors to native code |
| `ObsDisplayHost.java` | Bridges Android display surfaces to native graphics |
| `ObsForegroundService.java` | Keeps recording and streaming sessions alive in the foreground |
| `android-shell/android/java/` | Java host classes used by the smaller Qt regression shell |

## Build Scripts

| Script | Function | Missing or absent behavior |
|---|---|---|
| `deps-android/versions.sh` | Defines dependency versions, URLs, and build batches | Dependency downloads and builds cannot derive their package versions |
| `deps-android/fetch.sh` | Downloads and caches dependency source archives | Cross-compilation cannot start without cached or downloaded sources |
| `deps-android/build.sh` | Cross-compiles dependencies for Android ABIs | Native headers and static libraries remain unavailable; OBS configure or link fails |
| `deps-android/defs.sh` | Provides dependency-specific CMake and Autoconf build functions | Named dependencies cannot be built |
| `scripts/build-frontend-apk-wsl.sh` | Configures and builds the full frontend APK in WSL | The documented one-shot build entry point is absent |
| `android-shell/build-shell.sh` | Builds or installs the smaller Windows/Qt regression shell | Only the regression shell workflow is lost |
| `android-shell/CMakeLists.txt` | Configures the Qt regression shell and its imported native libraries | The shell build cannot configure without prebuilt native artifacts |

## Dependency Batches

| Batch | Dependencies | Purpose | If missing |
|---|---|---|---|
| `core` | simde, uthash, jansson, x264, FFmpeg | Core OBS and encoder/media support | Core or FFmpeg/x264 configure and link can fail |
| `usb` | libusb, libjpeg-turbo, libuvc | USB and UVC capture | Android USB capture cannot build or run reliably |
| `filters` | speexdsp, rnnoise, FreeType | Audio filters and text rendering | Audio filter or text-source support may be incomplete |
| `output` | mbedTLS, curl, fdk-aac | TLS, networking, and AAC output | Streaming and AAC output support can fail |

The dependency script supports `arm64-v8a`, `x86_64`, and `armeabi-v7a`. The primary
frontend script currently targets `arm64-v8a` only.

## GitHub Actions

There is no `.github/workflows/` directory at the repository root, so GitHub does not
automatically run the workflows stored under `obs-studio/.github/`.

| Workflow | Purpose | If absent or inactive |
|---|---|---|
| `analyze-project.yaml` | Windows PVS-Studio and macOS static analysis | Static-analysis coverage is unavailable |
| `build-project.yaml` | macOS, Ubuntu, Flatpak, and Windows builds | Automated desktop build coverage is unavailable |
| `check-format.yaml` | C/C++, Swift, CMake, Flatpak, and Qt XML formatting checks | Formatting and configuration validation is unavailable |
| `dispatch.yaml` | Manual upstream maintenance and release tasks | Operator maintenance workflows are unavailable |
| `pr-pull.yaml` | Pull-request format, build, compatibility, service, and docs checks | Pull-request automation is unavailable |
| `publish.yaml` | Release publication, Flatpak, Steam, appcast, and patch tasks | Desktop release automation is unavailable |
| `push.yaml` | Push build, format, compatibility, docs, signing, and release tasks | Push automation is unavailable |
| `scheduled.yaml` | Scheduled build, analysis, cache, service, language, and Steam tasks | Scheduled maintenance is unavailable |
| `sign-windows.yaml` | Windows package signing and update packaging | Signed Windows release output is unavailable |

The nested workflows also contain checks for the `obsproject` organization and upstream
secrets. Moving them to repository root would not by itself make them work for this fork.

## CMake and Build Outputs

| Build path | Output | Status and limitations |
|---|---|---|
| `build-frontend-apk-wsl.sh` | Android `.apk` with Qt and native `.so` libraries/plugins | Primary documented Android build; `arm64-v8a` only |
| `android-shell/build-shell.sh` | Small Qt/OBS regression APK | Requires prebuilt `libobs`, renderer, plugins, and Android dependencies |
| `CMakePresets.json` | Native configure/build presets for Ubuntu, macOS, Windows x64, and Windows ARM64 | Presets exist, but Android build uses separate direct CMake options |
| Nested upstream workflows | Desktop CI and packaging artifacts | Nested workflows are not active GitHub Actions for this repository |
| `deps-android/build.sh` | Static libraries, headers, and CMake metadata under `deps-android/prebuilt/<abi>/` | A dependency build is required before the main frontend build |

The primary APK build flow is:

1. Check the Android SDK, Qt Android/host packages, NDK, JDK 17, Gradle, CMake, and Ninja.
2. Configure `obs-studio/` with the Android NDK toolchain.
3. Build `libobs`, the GLES renderer, frontend, and selected plugins.
4. Stage plugin `.so` files into the Android package directories.
5. Remove stale Gradle and Qt package intermediates.
6. Run `androiddeployqt` to generate the APK.
7. Sign the APK with the local debug keystore when needed.
8. Archive the timestamped APK under `releases/`.

The script signs with `android-shell/debug.keystore`, so this path is suitable for local
development rather than a production release signing process.

## Generated or Not Committed Files

| Item | Impact |
|---|---|
| `deps-android/src/` | Missing source archives require `fetch.sh` |
| `deps-android/prebuilt/` | Missing native dependencies require `build.sh` |
| `build-fe-*/` | Build directories must be regenerated |
| `releases/` | APKs are local/generated release artifacts |
| `android-shell/obs/` | The regression shell requires synchronized prebuilt native files |
| `frontend/cmake/android/libs/<abi>/` | Plugin staging is generated by the build script |

## Localization

The project now retains English locale bundles only. Non-English frontend and plugin
locale files are removed, and the locale metadata exposes English UK and English US.
The Android UI and source use English text and English source comments/logging.

## Build Reproducibility

The README documents NDK 30.0.16138531, Android SDK build-tools 36.0.0, Android platform
35, Qt 6.9.3, CMake 3.31.6, Ninja 1.13.2, Gradle 8.14.5, JDK 17, API 29, and arm64
hardware.

The build script also hard-codes `$HOME/OBS_for_Android` as the repository root. A clone
under another path requires matching the script or updating `ROOT`.
