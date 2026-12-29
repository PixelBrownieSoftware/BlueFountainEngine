# Android port (x86-64 emulator and arm64-v8a devices)

BlueFountainEngine can be packaged as an Android APK for smoke tests on both
**x86_64 emulators** and **arm64-v8a physical devices/emulators**. The Android
target validates the SDL3 renderer/input path, the native BEAL runtime, BEAL
projects, and touch events.

## Supported ABIs

| `ANDROID_ABI` | Native runtime image | ELF machine | Host loader |
| --- | --- | --- | --- |
| `x86_64` | host `bluestone` default (`x86_64-linux`) | `EM_X86_64` (`0x3e`) | in-process ELF loader |
| `arm64-v8a` | `bluestone --elf --target aarch64-linux` | `EM_AARCH64` (`0xb7`) | in-process ELF loader + AArch64 host-call bridge |

Both ABIs link SDL3 as `libSDL3.so` and the engine entry point as
`libmain.so`, load the BEAL runtime image in-process at its fixed address, and
stage the same engine BEAL libraries plus `test/fixtures/android-smoke-world`.

## Requirements

- Android SDK with platform `android-36` and build-tools (`aapt2`, `d8`,
  `zipalign`, `apksigner`)
- Android NDK r28 or newer (tested with `28.2.13676358`)
- A JDK (`javac` and `jar` on `PATH`, or `JAVA_HOME` set)
- `zip`
- An Android emulator AVD for x86_64 smoke tests (tested with an API 36 AOSP
  ATD x86_64 AVD named `bfe-api36`), or an ADB-authorized arm64-v8a device /
  emulator for device smoke tests

No Gradle project is required: `cmake/BfeAndroid.cmake` packages the APK
directly with the SDK build-tools.

## Build the Android smoke APK

Install the Android SDK/NDK and make sure the host engine has been built once
so the host `bluestone` compiler exists (the Android build uses it to compile
the target native BEAL runtime image):

```sh
cmake --preset linux-headless-release
cmake --build --preset linux-headless-release --target bluestone-runtime-native --parallel
```

Configure and build the Android target in a separate build directory for the
ABI you want:

```sh
export ANDROID_HOME="$HOME/Android/Sdk"
export ANDROID_NDK_HOME="$ANDROID_HOME/ndk/28.2.13676358"
export JAVA_HOME=/path/to/jdk
export PATH="$JAVA_HOME/bin:$PATH"

# x86_64 emulator APK
cmake -S . -B build/android-x86_64 -G "Unix Makefiles" \
  -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=x86_64 \
  -DANDROID_PLATFORM=android-24 \
  -DANDROID_STL=c++_static \
  -DBFE_WITH_SDL=ON
cmake --build build/android-x86_64 --target bfe-android-apk --parallel

# arm64-v8a phone/emulator APK
cmake -S . -B build/android-arm64-v8a -G "Unix Makefiles" \
  -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=arm64-v8a \
  -DANDROID_PLATFORM=android-24 \
  -DANDROID_STL=c++_static \
  -DBFE_WITH_SDL=ON
cmake --build build/android-arm64-v8a --target bfe-android-apk --parallel
```

The resulting APKs are:

```text
build/android-x86_64/android/bfe-android-smoke.apk
build/android-arm64-v8a/android/bfe-android-smoke.apk
```

Useful variables:

- `-DBFE_ANDROID_RUNTIME_IMAGE=/path/to/bluestone-runtime-native` bundles an
  existing native BEAL runtime image instead of rebuilding one with the host
  compiler. The image must be an ELF matching `ANDROID_ABI` (`EM_X86_64` for
  `x86_64`, `EM_AARCH64` for `arm64-v8a`); CMake rejects mismatched images.
- `-DBFE_ANDROID_PROJECT=/path/to/world-or-file.beal` bundles a real project or
  demo instead of the default smoke fixture. A directory containing
  `manifest.beal` is copied as project root; a repo-relative `.beal` file keeps
  its path and stages its top-level repo folder so sibling demo assets resolve
  at the bundle root. An external `.beal` file stages its containing folder as
  the project root; if that folder has `manifest.beal`, the manifest project is
  launched so listed files, local libs and assets resolve like a desktop world.
- `-DBFE_ANDROID_PACKAGE=org.example.app` changes the Android application id.
- `-DBFE_ANDROID_OUTPUT_NAME=bfe-android-touch` changes the APK output base name
  under `<build>/android/` (default `bfe-android-smoke`).
- `-DBFE_ANDROID_SCREEN_ORIENTATION=sensorLandscape` sets the Activity
  `screenOrientation`; the default `sensorLandscape` permits only landscape
  rotations (use `landscape`, `portrait`, `fullSensor` or `unspecified` to
  override).
- `cmake --build build/android-x86_64 --target bfe-android-install` installs the
  APK on the connected emulator/device (use the matching build directory).
- `cmake --build build/android-arm64-v8a --target bfe-android-start`
  force-stops and starts the Activity.

### Bundle a real demo

For example, package and run the desktop platformer demo on an emulator:

```sh
cmake -S . -B build/android-x86_64 -G "Unix Makefiles" \
  -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=x86_64 -DANDROID_PLATFORM=android-24 -DANDROID_STL=c++_static \
  -DBFE_WITH_SDL=ON \
  -DBFE_ANDROID_PACKAGE=org.bluefountain.platformer \
  -DBFE_ANDROID_PROJECT="BEAL demos/game/platformer_demo.beal"
cmake --build build/android-x86_64 --target bfe-android-apk --parallel
adb install -r build/android-x86_64/android/bfe-android-smoke.apk
adb shell am start -n org.bluefountain.platformer/.BfeActivity
```

Use a separate `BFE_ANDROID_PACKAGE` when switching between demos so the APK
does not replace the smoke-test app.

## Run the smoke test

`test/android_smoke_test.sh` boots the x86_64 AVD headlessly when needed,
installs the APK, launches the bundled `android-smoke-world` project, waits
for the BEAL update loop, injects tap/swipe input, verifies `TOUCH-DOWN`,
`TOUCH-MOVE`, `TOUCH-UP`, `touch-count`, `touch-pos` and pressure queries, and
captures a screenshot to verify the renderer drew the expected background and
rectangle colors.

```sh
# x86_64 emulator (default serial emulator-5554)
sh test/android_smoke_test.sh build/android-x86_64/android/bfe-android-smoke.apk

# arm64-v8a physical device (example serial)
BFE_ANDROID_SERIAL=63091JEA303952 \
  sh test/android_smoke_test.sh build/android-arm64-v8a/android/bfe-android-smoke.apk
```

For a physical device, keep the screen awake/unlocked during the test (for
example `adb -s <serial> shell svc power stayon true`). The script does not
start an emulator when the requested serial is already online.

Overrides:

- `BFE_ANDROID_SERIAL` (default `emulator-5554`)
- `BFE_ANDROID_AVD` (default `bfe-api36`)
- `BFE_ANDROID_PACKAGE` (default `org.bluefountain.smoke`)
- `BFE_ANDROID_KEEP_EMULATOR=1` keeps an auto-started emulator running after
  the test
- pass the APK path as the first argument to test another build output

The smoke project writes diagnostics to app-private storage at
`files/bfe/android-smoke-log.txt`; the script reads it through `adb` `run-as`.

## Touch controls screen test

`test/fixtures/android-touch-controls-world` is a visual on-screen touch test:
it draws a virtual D-pad, A/B buttons, and a response panel, highlights the
active control, and logs layout/control/touch lines to
`files/bfe/android-touch-log.txt`.

`test/android_touch_screen_test.sh` installs the APK, reads the layout
coordinates from the log so it works in portrait or landscape, checks the idle
screen, holds each control and verifies the on-screen active highlight plus the
response panel color, checks release returns to idle, drags from RIGHT to UP,
and validates `TOUCH-DOWN`/`TOUCH-MOVE`/`TOUCH-UP` logging.

Build and run the touch test APK:

```sh
cmake -S . -B build/android-touch-x86_64 -G "Unix Makefiles" \
  -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=x86_64 -DANDROID_PLATFORM=android-24 -DANDROID_STL=c++_static \
  -DBFE_WITH_SDL=ON \
  -DBFE_ANDROID_PACKAGE=org.bluefountain.touch \
  -DBFE_ANDROID_OUTPUT_NAME=bfe-android-touch \
  -DBFE_ANDROID_PROJECT=test/fixtures/android-touch-controls-world
cmake --build build/android-touch-x86_64 --target bfe-android-apk --parallel
sh test/android_touch_screen_test.sh \
  build/android-touch-x86_64/android/bfe-android-touch.apk

# ARM64 device
cmake -S . -B build/android-touch-arm64-v8a -G "Unix Makefiles" \
  -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-24 -DANDROID_STL=c++_static \
  -DBFE_WITH_SDL=ON \
  -DBFE_ANDROID_PACKAGE=org.bluefountain.touch \
  -DBFE_ANDROID_OUTPUT_NAME=bfe-android-touch \
  -DBFE_ANDROID_PROJECT=test/fixtures/android-touch-controls-world
cmake --build build/android-touch-arm64-v8a --target bfe-android-apk --parallel
BFE_ANDROID_SERIAL=<adb-serial> sh test/android_touch_screen_test.sh \
  build/android-touch-arm64-v8a/android/bfe-android-touch.apk
```

## How the APK works

- `anima/src/main.c` is compiled as `libmain.so` (the SDLActivity entry point).
- `android/src/android_bootstrap.c` is a shared-library constructor that
  changes into the extracted bundle root set by the Java Activity.
- `android/java/BfeActivity.java.cmake` extends `org.libsdl.app.SDLActivity`,
  extracts the APK `assets/bfe` tree into app-private storage on launch, sets
  `BFE_NATIVE_RUNTIME`/`BFE_USER_DIR`, and starts the engine with the bundled
  project. An optional string intent extra `bfe_visual_profiler` (for example
  `1` or `0`) is forwarded to `BFE_VISUAL_PROFILER` to enable/disable the
  in-game visual profiler overlay. Interactive project load/update/render
  failures render a visible error panel with the message (and F1 still opens
  Commands) rather than leaving a blank SDL surface when logcat is unavailable.
- `android/AndroidManifest.xml.cmake` and `android/res/` provide the minimal
  launchable Activity (using the fullscreen no-title theme so Android does not
  add an ActionBar over the SDL surface).
- SDL3 is built as `libSDL3.so`; SDL3_ttf/freetype are linked statically into
  `libmain.so`.
- `anima/src/native_runtime_host.c` maps the selected ELF runtime image
  in-process and validates its ELF machine against the host ABI. On AArch64 it
  enters the runtime with the BSF handshake (`x0=boot`, magic values in
  `x10/x11`) and calls the host callback using the normal AArch64 C ABI.
- The freestanding x86_64 and AArch64 runtime file helpers use
  Android-allowed `*at` syscalls (`faccessat`, `fchmodat`, `unlinkat`,
  `mkdirat`, plus `openat`, `fstat`, `read`, `write`, `close`, `getdents64`)
  instead of legacy Linux syscalls blocked by Android's seccomp filter.
- The AArch64 compiler registers quoted-symbol constants at runtime startup so
  parser-created symbols compare `eq?` with quoted symbols, treats `car`/`cdr`
  of `nil` as `nil`, and maps token `nil` in `read-data-file` to the nil value
  instead of a symbol, matching x86_64/runtime semantics needed to load real
  BEAL worlds on arm64-v8a devices.

## Current limitations

- The Android target is still a smoke/demo harness (it extracts bundled assets
  and launches one project), not yet a general project exporter. Desktop demos
  use desktop-sized canvases; rotate the emulator to landscape for demos such
  as `platformer_demo.beal`.
- Only `x86_64` and `arm64-v8a` are supported; 32-bit ARM/x86 ABIs are not
  packaged.
- The smoke APK uses the engine's default windowed configuration. On physical
  phones the Android status/navigation bars can overlay the edge-to-edge SDL
  surface; the smoke test keeps its render check clear of those bars, and
  games should use `renderer-display-usable-rect`, a fullscreen window mode, or
  their own inset handling.
- Audio/lifecycle/vibration tuning on real devices and GLES driver coverage
  beyond the smoke path are still pending; the current device validation is the
  Android render/input/runtime smoke test.
