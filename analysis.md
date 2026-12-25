# OBS-for-Android রিপোজিটরি বিশ্লেষণ

## ১. সারসংক্ষেপ

এই রিপোজিটরিটি OBS Studio-র Android port। `obs-studio/`-এর ভিতরে OBS Studio 32.2.1-ভিত্তিক বড় C/C++/Qt source tree ও Android port-এর পরিবর্তন আছে; তার পাশে Android native dependency cross-compile scripts, একটি ছোট পরীক্ষামূলক Qt shell এবং মূল frontend APK build script আছে।

| বিষয় | এই checkout-এ যা পাওয়া গেছে |
|---|---|
| বিশ্লেষণ করা revision | `main`, commit `307d9d2f5f49c1b91c2ebf3e6bf99b949ba3f917` |
| প্রধান build target | Android `arm64-v8a` APK; WSL2/Ubuntu build chain |
| মূল build entry point | `scripts/build-frontend-apk-wsl.sh` |
| dependency build | `deps-android/fetch.sh`, `deps-android/build.sh` |
| Android packaging | Qt `androiddeployqt` + Gradle/Android SDK; output APK |
| repo root-এ GitHub Actions | নেই |
| nested upstream workflows | `obs-studio/.github/workflows/`-এ আছে, কিন্তু এই অবস্থানে GitHub Actions চালায় না |
| nested source-এ gitlink/submodule | Git index-এ নেই; `.gitmodules`-এ upstream-এর তিনটি path ঘোষিত, কিন্তু submodule হিসেবে checkout হয়নি |
| সরাসরি এই repo-র Android build | arm64 frontend build script আছে; এখানে configure/build চালিয়ে যাচাই করা হয়নি |

`README.md`-এ দেওয়া real-device test ও build version-গুলো প্রকল্পের নিজস্ব দাবির সারাংশ; এই নথি সেগুলোকে আলাদা করে device-এ পুনরায় পরীক্ষা করেনি।

## ২. Repository root ও প্রধান ফোল্ডার

| পথ | কী ধরনের ফাইল/কোড থাকে | কেন আছে / ব্যবহার | না থাকলে প্রভাব |
|---|---|---|---|
| `README.md`, `README_CN.md` | ইংরেজি ও সরলীকৃত চীনা প্রকল্প পরিচিতি, ফিচার, build steps, dependency/toolchain versions, troubleshooting | port, verified functionality ও build prerequisites বোঝার প্রথম জায়গা | source build-এর code-level বাধা নয়; setup ভুল হওয়ার ঝুঁকি ও onboarding কঠিন হবে |
| `LICENSE` | root project-এর GPL license text | প্রকল্পের licensing notice | কোড compile না-ও থামতে পারে, কিন্তু licensing/redistribution-এর জন্য গুরুতরভাবে প্রয়োজনীয় |
| `screenshot.png`, `Live_Stream_Test.JPG` | UI ও real-device streaming-এর screenshot/photo | README-তে প্রকল্পের অবস্থা ও demo দেখায় | build-এ প্রভাব নেই; README-তে ছবি ভাঙা দেখাবে |
| `.gitignore` | build cache, downloaded dependency, APK ও local tool output বাদ দেওয়ার নিয়ম | generated/বড়/স্থানীয় ফাইল Git-এ না তোলা | build বাধা নয়; generated files ভুল করে commit হতে পারে |
| `obs-studio/` | OBS Studio source, Android adaptation, CMake configuration, plugins, frontend, tests ও upstream maintenance files | মূল application এবং native modules | বাদ গেলে মূল OBS/Android frontend build সম্ভব নয় |
| `deps-android/` | Android dependency version তালিকা, download ও cross-compile shell scripts | Android NDK-র জন্য native third-party static libraries/headers প্রস্তুত করে | প্রয়োজনীয় dependencies না থাকলে frontend configure/link সাধারণত ব্যর্থ হবে |
| `android-shell/` | ক্ষুদ্র Qt Android app, Java host classes, manifest ও OBS smoke/probe C++ code | OBS library, GLES, USB/audio/display integration-এর পর্যায়ভিত্তিক regression vehicle | মূল frontend APK build-এর সরাসরি dependency নয়; shell regression build চালানো যাবে না |
| `scripts/` | `build-frontend-apk-wsl.sh` | Android frontend configure, compile, plugin staging, package, sign, verify ও archive | এই এক-ধাপের documented WSL build entry point থাকবে না; একই কাজ হাতে করা সম্ভব, কিন্তু বেশি error-prone |
| `analysis.md` | এই নথি | repository layout, automation, build outputs ও missing-piece-এর প্রভাব | build-এ কোনো প্রভাব নেই |

### ২.১ `obs-studio/`-এর প্রধান source area

এই ফোল্ডারে কয়েক হাজার tracked file আছে। নিচের table প্রধান directory-গুলোর দায়িত্ব বোঝায়; প্রত্যেক upstream source file-এর আলাদা inventory নয়।

| পথ | ভিতরের বিষয় | এই Android port/build-এ ভূমিকা |
|---|---|---|
| `obs-studio/CMakeLists.txt` | OBS root CMake project; libobs, renderer, plugins, tests ও frontend যোগ করে | desktop/Android native source configure করার মূল entry |
| `obs-studio/CMakePresets.json` | Ubuntu, macOS, Windows x64/ARM64 configure preset; CI variation-ও আছে | upstream platform configure সহজ করে; Android APK script আলাদা NDK options দেয় |
| `obs-studio/libobs/` | OBS core API/runtime: scenes, sources, media/audio, graphics/utilities, data ও platform implementation | Android application-এর মূল OBS engine |
| `obs-studio/libobs-opengl/` | OpenGL renderer; GLES-ভিত্তিক Android build পথও এখানে যুক্ত | Android preview/rendering path-এর অংশ |
| `obs-studio/libobs-d3d11/`, `libobs-winrt/` | Windows Direct3D/WinRT backend | Android build-এ ব্যবহার হয় না; Windows desktop target-এর জন্য |
| `obs-studio/libobs-metal/` | Apple Metal renderer | macOS target-এর জন্য |
| `obs-studio/frontend/` | Qt desktop/frontend UI, scenes/sources/settings/widgets/dialogs/API/resources | OBS graphical interface; Android Qt frontend এখান থেকেই build হয় |
| `obs-studio/frontend/cmake/android/` | Android manifest, Java host/service/permission/USB/display/projection code, Android resources | APK-র Android-specific packaging ও Java/native bridge |
| `obs-studio/frontend/cmake/{linux,macos,windows}/` | desktop platform resources, packaging ও launcher assets | desktop packaging; Android-এর জন্য নয় |
| `obs-studio/plugins/` | built-in OBS plugins, capture/output/encoder/filter/source integration, plugin data/resources | `ENABLE_PLUGINS` এবং CMake options অনুসারে plugin `.so`/module তৈরি হয় |
| `obs-studio/plugins/android-audio/` | AAudio input plugin | Android device audio input integration |
| `obs-studio/plugins/android-camera/` | Camera2 NDK camera source | Android built-in camera capture |
| `obs-studio/plugins/android-screen/` | MediaProjection/VirtualDisplay screen capture source | Android screen capture |
| `obs-studio/plugins/android-capture/` | Android USB/UVC capture source | USB capture; README-তে source id `android_video_input` |
| `obs-studio/plugins/nikon-source/` | Nikon PTP camera source | Nikon Z camera webcam-style input |
| `obs-studio/plugins/obs-ffmpeg/`, `obs-x264/`, `obs-outputs/`, `obs-encode-sink/`, `rtmp-services/` | FFmpeg integration, x264, outputs, encode sink, RTMP service metadata | recording/streaming pipeline; APK script-এ প্রয়োজনীয় কয়েকটি plugin enable করা হয় |
| `obs-studio/plugins/obs-filters/`, `text-freetype2/`, `image-source/`, `obs-transitions/` | filters, text, image, transition sources | frontend-এ source/filter/transition সক্ষমতা |
| `obs-studio/plugins/linux-*`, `mac-*`, `win-*`, `aja`, `decklink`, `nv-*` | platform/device/vendor-specific capture, render, audio ও encoder modules | desktop ও বিশেষ hardware target; Android build-এ সব module ব্যবহৃত/নির্মিত হয় না |
| `obs-studio/shared/` | একাধিক module-এ ভাগ করা C/C++ utility, scripting, media playback ও Qt widgets | plugin/frontend-এর reusable component |
| `obs-studio/deps/` | OBS tree-তে অন্তর্ভুক্ত dependency/source projects (যেমন glad, json11, libcaption) এবং submodule declaration area | build-এর dependency integration |
| `obs-studio/cmake/` | platform checks, helper functions, finders, bundle, Android/Linux/macOS/Windows CMake logic | CMake-র platform ও dependency behavior |
| `obs-studio/test/` | test input ও platform-specific test support | test target; app runtime dependency নয় |
| `obs-studio/docs/` | Sphinx documentation source/build-related files | documentation তৈরি/রক্ষণাবেক্ষণ; Android binary build-এর জন্য নয় |
| `obs-studio/build-aux/` | Flatpak/Steam ও platform packaging helper assets | upstream desktop packaging/release tasks |
| `obs-studio/.github/workflows/` | upstream CI/release YAML | parent repo-তে nested অবস্থায় থাকায় নিজে থেকে GitHub Actions হিসেবে আবিষ্কৃত হয় না |
| `obs-studio/.github/actions/`, `.github/scripts/` | upstream reusable composite actions ও CI scripts | উপরের workflows root-level-এ সরালে/ব্যবহার করলে তাদের dependency; Android WSL script এগুলো ডাকে না |
| `obs-studio/.clang-format`, `.editorconfig`, `.swift-format`, `.gersemirc` | formatter/editor configuration | code style/CI; build output নয় |
| `obs-studio/README.rst`, `CONTRIBUTING.md`, `CODESTYLE.md`, `COC.rst`, `AUTHORS`, `COPYING` ইত্যাদি | upstream project documentation, contribution, author ও license records | maintenance/compliance; compile input নয় |

### ২.২ Android frontend Java/resources

| File/path | භාවිතය | না থাকলে কী হবে |
|---|---|---|
| `frontend/cmake/android/AndroidManifest.xml` | app id/permissions/SDK/service/activity configuration | Android package manifest তৈরি বা প্রয়োজনীয় permission/service declaration ব্যর্থ/অসম্পূর্ণ হতে পারে |
| `.../ObsPermissionHost.java` | runtime permission bridge | camera/audio/screen/USB permission flow নষ্ট হতে পারে |
| `.../ObsProjectionHost.java` | Android screen-capture projection lifecycle | MediaProjection capture কাজ করবে না |
| `.../ObsUsbHost.java` | USB host device/permission/file descriptor bridge | USB camera/PTP capture path নষ্ট হবে |
| `.../ObsDisplayHost.java` | native renderer surface/display integration | Android rendering surface lifecycle/preview ব্যর্থ হতে পারে |
| `.../ObsForegroundService.java` | long-running capture/stream foreground service | background-এ দীর্ঘ recording/stream session OS দ্বারা বন্ধ হওয়ার সম্ভাবনা বাড়ে |
| `res/` | provider path ও keep-alive সম্পর্কিত Android XML resources | সংশ্লিষ্ট provider/resource বা runtime behavior অনুপস্থিত হবে |

## ৩. Root scripts ও dependency scripts

| Script/file | কী করে | না থাকলে/build প্রভাব |
|---|---|---|
| `deps-android/versions.sh` | dependency version, URL, batch এবং dependency order-এর authoritative list | `fetch.sh`/`build.sh` তাদের dependency map পাবে না; dependency bootstrap ভেঙে যাবে |
| `deps-android/fetch.sh` | third-party source archive download/cache করে; `core`, `usb`, `filters`, `output` batch বা পৃথক package নেয়; GitHub download-এর proxy-ও সেট করে | source archive স্বয়ংক্রিয়ভাবে পাওয়া যাবে না; আগে থেকে archive না থাকলে dependency build থামবে |
| `deps-android/build.sh` | NDK দিয়ে নির্বাচিত ABI-র dependency cross-compile; static library/header `prebuilt/<abi>`-এ export; architecture check করে | প্রয়োজনীয় native dependency অনুপস্থিত থাকবে; OBS configure/link ব্যর্থ হতে পারে |
| `deps-android/defs.sh` | `build.sh`-এর ডাকা প্রতি dependency-র CMake/Autoconf build definition ও compiler flags | `build.sh` dependency build function পাবে না; dependency cross-compile হবে না |
| `scripts/build-frontend-apk-wsl.sh` | WSL/Ubuntu-তে NDK+CMake/Ninja build, Android plugin `.so` staging, `androiddeployqt`, APK signing/verify, `releases/`-এ archive | documented frontend APK one-shot build থাকবে না; project-এর Android source অবশ্যই মুছে যাবে না |
| `android-shell/build-shell.sh` | Windows Git Bash/Windows toolchain-কেন্দ্রিক shell APK build/install flow | smoke-shell APK build/install shortcut থাকবে না; frontend APK pipeline নয় |
| `android-shell/CMakeLists.txt` | imported `libobs`, renderer/plugin staging, Qt Android executable ও shell package configure | shell target configure/build হবে না |
| `android-shell/main.cpp`, `obs_smoke.*` | test shell UI ও libobs smoke/regression behavior | shell-এর test harness অসম্পূর্ণ হবে; main frontend APK source নয় |
| `android-shell/*_probe.*` | GLES/EGL sharing, renderer/display ও integration diagnostic probes | সংশ্লিষ্ট smoke/regression probe হারাবে; frontend APK build-এর অপরিহার্য অংশ নয় |
| `android-shell/obs_*_host.*` এবং `android/java/...` | USB/audio/display-এর test shell Java/native bridge | shell-এ ঐ host integration test করা যাবে না |
| `android-shell/android/AndroidManifest.xml`, `res/xml/qtprovider_paths.xml` | shell-specific Android permission/component/provider configuration | shell package/runtime configuration অসম্পূর্ণ |
| `android-shell/debug.keystore` | local/debug signing key হিসেবে ব্যবহৃত | local APK signing ব্যর্থ হবে যদি অন্য key না দেওয়া হয়; formal release key হিসেবে ব্যবহার করা উচিত নয় |

### Dependency batches

`deps-android/versions.sh`-এর grouping অনুসারে:

| Batch | Packages | মূলত কেন লাগে | বাদ থাকলে সাধারণ প্রভাব |
|---|---|---|---|
| `core` | simde, uthash, jansson, x264, FFmpeg | libobs ও encode/media foundation | core/encoder/FFmpeg-নির্ভর configure/link ব্যর্থ হতে পারে |
| `usb` | libusb, libjpeg-turbo, libuvc | USB/UVC capture support | USB video capture plugin configure/link/runtime feature অনুপস্থিত হতে পারে |
| `filters` | speexdsp, rnnoise, FreeType | audio noise suppression ও text/filter dependency | সংশ্লিষ্ট filter/text capability build বন্ধ বা অসম্পূর্ণ |
| `output` | mbedTLS, curl, fdk-aac | network/streaming, TLS/curl ও AAC output dependency | নির্বাচিত network/output/encoder feature configure/link ব্যর্থ হতে পারে |

`build.sh`-এ `arm64-v8a`, `x86_64`, `armeabi-v7a` ABI selection আছে; কিন্তু মূল frontend APK script `ABI=arm64-v8a`-এ hard-code করা। Dependency build-এ ABI support থাকা মানেই frontend APK-তেও ঐ ABI packaging প্রস্তুত—এমন নয়।

## ৪. GitHub Actions workflows ও reusable actions

### ৪.১ Workflows

বর্তমান repository root-এ `.github/workflows/` directory নেই। GitHub কেবল root-এর `.github/workflows/*.yml|yaml`-কে workflow হিসেবে খুঁজে; তাই `obs-studio/.github/workflows/*.yaml` বর্তমানে এই repository-তে স্বয়ংক্রিয়ভাবে run হবে না। এর ভিতরের কিছু job আবার `github.repository_owner == 'obsproject'` শর্তে বাঁধা, তাই root-এ সরালেও `star-nebd21`-এ ঐ job-গুলো সক্রিয় হবে না।

| Nested workflow | উদ্দেশ্য/কখন চলে (ফাইলে ঘোষিত) | না থাকলে কী হারায় | এই repo-র build আটকে? |
|---|---|---|---|
| `analyze-project.yaml` | `workflow_call`; Windows PVS-Studio (owner-gated/বর্তমানে job-এ `if: false`), macOS clang static analysis | ঐ static analysis | না; quality gate |
| `build-project.yaml` | `workflow_call`; event data, macOS, Ubuntu, Flatpak ও Windows build matrix | upstream desktop CI compile/artifact jobs | Android WSL APK-এর জন্য না; desktop CI-এর জন্য হ্যাঁ |
| `check-format.yaml` | `workflow_call`; clang-format, swift-format, gersemi, Flatpak manifest ও Qt XML validation | সংশ্লিষ্ট formatting/configuration validation | না; style/schema validation |
| `dispatch.yaml` | manually dispatch; services/translations/docs/Steam/patch কাজ | upstream maintenance/release operator task | না; ঐ automation task-এর জন্য হ্যাঁ |
| `pr-pull.yaml` | pull request/workflow_dispatch; formatting, multiplatform build, compatibility/services checks, docs update | PR build/check gate | Android local build আটকে না; PR automation থাকবে না |
| `publish.yaml` | Release event; tag validation, Flatpak/Steam, Windows patches, macOS appcast publishing | release distribution/update metadata pipeline | local APK build আটকে না; upstream desktop publish আটকায় |
| `push.yaml` | push event; build, master formatting/compatibility, docs, release/signing ও artifact jobs | push CI/release automation | local APK build আটকে না; এই repo-তে বর্তমান nested অবস্থায় anyway run হয় না |
| `scheduled.yaml` | schedule/manual; build/analyze/cache cleanup/services/language/Steam tasks | nightly/periodic maintenance | না; scheduled maintenance |
| `sign-windows.yaml` | `workflow_call`; Windows x64/ARM64 release files sign/package | upstream signed Windows release artifacts | Android APK build আটকায় না |

**গুরুত্বপূর্ণ:** workflow ফাইল আছে বলে workflow চালু—এটা ধরে নেওয়া যাবে না। root-এ স্থানান্তর/পুনর্গঠন, repository owner condition/secrets/permissions যাচাই এবং প্রযোজ্য upstream reusable action ঠিক করা ছাড়া এই fork-এ CI coverage পাওয়া যায় না।

### ৪.২ Composite actions

সবগুলো `obs-studio/.github/actions/<name>/action.yaml`-এ আছে; nested অবস্থায় কোনো root workflow স্বয়ংক্রিয়ভাবে এগুলো invoke করে না। “না থাকলে” বর্ণনায় বোঝানো হয়েছে—যে workflow-তে action-টি `uses:` করা আছে, সেটি চালানোর সময়ের প্রভাব।

| Action | দায়িত্ব | না থাকলে প্রভাব |
|---|---|---|
| `build-obs` | নির্দিষ্ট platform/configuration-এ OBS configure/build | reusable desktop build job ব্যর্থ |
| `package-obs` | OBS build-কে platform package-এ রূপান্তর | desktop package artifact তৈরি হবে না |
| `check-changes` | reference diff/glob অনুযায়ী কোন files বদলেছে তা নির্ণয় | conditional validation/docs job-এর change filter ব্যর্থ |
| `compatibility-validator` | Windows compatibility data পরীক্ষা | compatibility validation job ব্যর্থ/চলে না |
| `services-validator` | service config schema/API বা defunct services পরীক্ষা | service validation/update job ব্যর্থ |
| `flatpak-manifest-validator` | Flatpak manifest module order/validation | Flatpak manifest check বাদ/ব্যর্থ |
| `flatpak-builder-lint` | Flatpak artifact lint | Flatpak package lint বাদ/ব্যর্থ |
| `qt-xml-validator` | Qt UI XML validate | UI XML check বাদ/ব্যর্থ; app compile সবসময় আটকায় না |
| `run-clang-format` | C/C++ formatting check | formatting job ব্যর্থ/বাদ |
| `run-swift-format` | Swift formatting check | macOS code formatting check ব্যর্থ/বাদ |
| `run-gersemi` | CMake formatting check | CMake formatting check ব্যর্থ/বাদ |
| `generate-docs` | Sphinx documentation generate/update | docs generation/update job ব্যর্থ |
| `setup-macos-codesigning` | macOS signing/notarization identity/profile setup | signed/notarized macOS package তৈরি হবে না |
| `sparkle-appcast` | Sparkle update appcast ও delta generation | macOS updater metadata তৈরি হবে না |
| `steam-upload` | Steam stable/nightly/beta build upload | Steam release upload হবে না |
| `windows-analysis` | PVS-Studio Windows static analysis | Windows static analysis job ব্যর্থ/বাদ |
| `windows-patches` | Windows updater manifest/patch generation | Windows incremental update artifact হবে না |
| `windows-signing` | Windows installer/update artifact signing | স্বাক্ষরিত Windows release artifact হবে না |

`obs-studio/.github/scripts/`-এ build/package shell ও PowerShell scripts, dependency-install helpers, schema/service Python validators, macOS disk-image helpers এবং logging/setup utilities আছে। এগুলো nested upstream CI-এর সহায়ক। অনুপস্থিত হলে সংশ্লিষ্ট upstream job failure/অসম্পূর্ণ হয়; Android WSL script সরাসরি এগুলো ব্যবহার করে না।

## ৫. Build করার ব্যবস্থা ও output format

| Build path | তৈরি হওয়া output | Architecture/host | বর্তমান কার্যকরতার অবস্থা |
|---|---|---|---|
| `scripts/build-frontend-apk-wsl.sh` | Android installable `.apk`; ভিতরে Qt app ও native `.so`/plugin | script-এ `arm64-v8a`; WSL2/Ubuntu + Android SDK/NDK + Qt Android/host + CMake/Ninja/Gradle/JDK | repo README-তে documented প্রধান build; script path `$HOME/OBS_for_Android` hard-code করা, ফলে repo অন্য নামে/স্থানে clone করলে সেই path বা script বদল না করলে script repo খুঁজে পাবে না |
| `android-shell/build-shell.sh` + `android-shell/CMakeLists.txt` | Qt/OBS smoke-test APK; প্রয়োজনে install | Windows Git Bash/Windows paths + Qt/NDK; ABI argument নেয় | ঐচ্ছিক regression harness; OBS prebuilts ও অন্তত নির্দিষ্ট plugin libraries আগে তৈরি/সিঙ্ক না থাকলে CMake ইচ্ছাকৃতভাবে fatal error দেয় |
| `obs-studio/CMakePresets.json` + CMake project | native OBS build/install tree; CMake/Ninja/Xcode/Visual Studio generator অনুযায়ী binary | Linux/Ubuntu, macOS, Windows x64/ARM64 preset | upstream desktop source configure ব্যবস্থা আছে; এই mirror-এ preset চালিয়ে যাচাই হয়নি, submodule/config/host dependencies দরকার হতে পারে |
| Nested upstream `build-project.yaml`/`package-obs`/release workflows | upstream CI-র desktop build/package/release artifacts: Windows, macOS, Ubuntu/Flatpak; release/Steam/update outputs | upstream GitHub-hosted CI, secrets, signing/toolchain | workflow-গুলো nested থাকায় এই repository-তে অচল; upstream build/package logic-এর উল্লেখ, এই fork-এর চালু pipeline নয় |
| `deps-android/build.sh` | Android ABI-র static `.a` libraries, headers ও CMake metadata under `deps-android/prebuilt/<abi>` | NDK; script-এ `arm64-v8a`, `x86_64`, `armeabi-v7a` case আছে | app binary নয়; Android OBS build-এর input |

এই snapshot-এ Android app-এর জন্য **APK** build/package flow দেখা গেছে। Android **AAB**, Play Store bundle, iOS package, Windows/macOS/Linux package তৈরির root-level active wrapper নেই। Desktop OS-এর জন্য nested OBS CMake/presets ও upstream packaging automation আছে, কিন্তু এই fork-এ সেগুলো স্বয়ংক্রিয়ভাবে চালু/প্রমাণিত নয়।

Frontend script-এর পর্যায়:

1. environment/toolchain variables পরীক্ষা (`ANDROID_SDK_ROOT`, `QT_DIR`, `QT_HOST_PATH`, `NDK_ROOT`, JDK 17, Gradle);
2. `obs-studio/`-কে Android NDK toolchain দিয়ে CMake/Ninja configure;
3. OBS native target ও নির্বাচিত plugins build;
4. generated plugin `.so` Android package staging folder-এ কপি এবং stale Gradle/Qt package intermediates মুছে force repackage;
5. `androiddeployqt` দিয়ে APK তৈরি;
6. APK unsigned হলে repository-র `android-shell/debug.keystore` দিয়ে sign, signature verify, package/native library metadata check;
7. timestamped APK `releases/` directory-তে copy।

Script CMake-তে `RelWithDebInfo` চায়, তারপর `androiddeployqt --release` চালায়; কিন্তু fallback signing key হলো shared debug keystore। তাই এটিকে production release signing বা safe private release key বলে ধরে নেওয়া উচিত নয়। README-তে manifest-এ `android:debuggable="true"` থাকার কথাও উল্লেখ আছে; আনুষ্ঠানিক release-এর আগে তা review করা দরকার।

## ৬. Missing files, submodules ও build impact

| অনুপস্থিত/বিশেষ অবস্থা | এর অর্থ | প্রভাব |
|---|---|---|
| root `.github/workflows/` নেই | nested upstream CI YAML root workflow discovery path-এ নেই | GitHub Actions CI/PR/release automation চলবে না; Android build script নিজে আক্রান্ত নয় |
| `obs-studio/.gitmodules`-এ `libdshowcapture`, `obs-browser`, `obs-websocket` আছে, কিন্তু tracked gitlink (`mode 160000`) নেই | কেবল declaration copy হয়েছে; এই repo-তে ঐ path-গুলো populated submodule নয় | Android APK-এর documented target-এ browser/script integration disabled থাকায় সাধারণত blocker নয়; Windows DirectShow/browser/websocket desktop feature বা upstream CI-তে সংশ্লিষ্ট configuration লাগলে source/dependency অসম্পূর্ণ হতে পারে |
| `deps-android/src/` ও `deps-android/prebuilt/` Git-এ নেই/ignore করা | downloaded source ও cross-compiled output local build artifact | নতুন checkout-এ আগে dependency fetch/build চালাতে হবে; এগুলো না থাকলে app link/configure ব্যর্থ হতে পারে |
| `obs-studio/frontend/cmake/android/libs/<abi>/` Git-এ নেই/ignore করা | staging plugin shared libraries generated output | build script rundir থেকে stage করার চেষ্টা করে; plugin output না থাকলে script warning দেয় এবং APK-তে plugins না-ও যেতে পারে |
| `android-shell/obs/<abi>/` tracked নয়/ignore | shell-এর জন্য synchronized OBS prebuilt tree | shell CMake configure fatal error দেয়; main frontend pipeline-এ সরাসরি dependency নয় |
| `releases/`, `build-fe-*`, `.qoder/` committed নয় | APK/log/build directory local output | fresh clone-এ expected; build চালালে তৈরি হবে |
| root `analysis.md` ছাড়া অন্য CI/build helper | documentation-এ বর্ণিত host/dependency/script assumptions | সংশ্লিষ্ট toolchain বা external dependency না থাকলে build failure হতে পারে; code উপস্থিত থাকাই পূর্ণ reproducible build environment-এর নিশ্চয়তা নয় |

## ৭. Build prerequisite ও সীমাবদ্ধতা

- README-তে ব্যবহৃত environment: WSL2/Ubuntu, Android NDK `30.0.16138531`, Android SDK build-tools `36.0.0` ও platform `android-35`, Qt `6.9.3` (Android arm64 এবং host `gcc_64`), CMake `3.31.6`, Ninja `1.13.2`, Gradle `8.14.5`, JDK `17`, Android API 29+ arm64 device।
- Root frontend build script `ROOT="$HOME/OBS_for_Android"` নির্ধারণ করে। বর্তমান repo checkout `obs-studio` নামে হলে README command চালানোর আগে path adjustment/checkout path match করা দরকার।
- `deps-android/fetch.sh` GitHub-এ পৌঁছাতে `OBS_PROXY` বা default local proxy ব্যবহার করতে পারে; network/proxy unavailable হলে uncached dependency fetch ব্যর্থ।
- Root build artifacts ignore করা হয়; fresh clone-এ `prebuilt`, `src`, build dir বা installable APK নেই।
- Android shell CMake hard-coded WSL path message-ও দেয় এবং build-এর জন্য prebuilt `libobs`, `libobs-opengl` ও অন্তত নির্দিষ্ট plugin `.so` চায়; এটি standalone full build নয়।
- Windows/macOS/Linux preset মানে শুধু CMake configuration path আছে; প্রয়োজনীয় SDKs, native third-party packages, actual compile/package/test success এই analysis-এ যাচাই করা হয়নি।

## ৮. সুপারিশকৃত শুরু করার ক্রম

1. build host-এ README-র exact toolchain versions install/verify করুন এবং `scripts/build-frontend-apk-wsl.sh`-এর hard-coded checkout path-কে actual repo path-এর সঙ্গে মেলান।
2. `deps-android/fetch.sh` দিয়ে প্রয়োজনীয় dependency batch download করে `deps-android/build.sh arm64-v8a` চালান; build-এ package না থাকলে README-র batch mapping দেখে প্রয়োজনীয় batch যোগ করুন।
3. frontend configure check-এর জন্য `bash scripts/build-frontend-apk-wsl.sh configure`; তারপর full APK build/sign/verify চালান।
4. Android APK, AAB বা production release চাইলে বর্তমান flow-কে আলাদা করে update করুন—বিশেষ করে signing keystore, debuggable manifest, distribution packaging এবং supported ABI।
5. CI দরকার হলে root-level workflows-এ Android dependency/configure/build job যোগ করুন; OBS upstream workflows-কে কেবল root-এ copy করলেই যথেষ্ট নয়—owner conditions, missing submodules, permissions, secrets এবং desktop-vs-Android উদ্দেশ্য আগে সমন্বয় করতে হবে।
