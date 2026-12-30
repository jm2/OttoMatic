# How to build Otto Matic

## The easy way: build.py (automated build script)

`build.py` can configure, build, and package the game from a fresh clone in a single command. It works on macOS, Windows, and Linux with Git, Python 3, CMake, and suitable C and C++ compilers installed.

```
git clone --recurse-submodules https://github.com/jm2/OttoMatic.git
cd OttoMatic
python3 build.py
```

With no step flags, `build.py` runs the complete pipeline, including packaging. On Windows it uses the newest Visual Studio that CMake finds; pass `-G "Visual Studio 18 2026"` or `-G "Visual Studio 17 2022"` to choose one. To stop after compiling the executable, run:

```
python3 build.py --dependencies --configure --build
```

If you already cloned without `--recurse-submodules`, fetch the pinned source dependencies with:

```
git submodule update --init --recursive
```

The repository pins SDL3 and Pomme as submodules, and every platform builds SDL from the pinned `extern/SDL3` checkout, so a build never silently picks up a different SDL release. All platforms share one shader-based renderer: Windows and Linux need OpenGL 3.3 Core, macOS uses OpenGL 4.1 Core, and mobile targets use OpenGL ES 3.0. On Linux, `python3 build.py --gles3` builds the OpenGL ES 3.0 renderer instead, and `--system-sdl` uses an installed SDL3. When updating a submodule, review the dependency's license files and keep `THIRD-PARTY-LICENSES.md` in sync.

The game's name, identifier and version live in `version.properties`; CMake, Gradle, the mobile build scripts and `build.py` all read them from there.

If you want to build the game **manually** instead, the rest of this document describes how to do just that on each of the big 3 desktop operating systems.

## How to build the game manually on macOS

1. Install the prerequisites:
    - Xcode (preferably the latest version)
    - [CMake](https://formulae.brew.sh/formula/cmake) 3.21+ (installing via Homebrew is recommended)
1. Clone the repo **recursively**:
    ```
    git clone --recurse-submodules https://github.com/jm2/OttoMatic.git
    cd OttoMatic
    ```
1. Prep the Xcode project:
    ```
    cmake -G Xcode -S . -B build
    ```
1. Now you can open `build/OttoMatic.xcodeproj` in Xcode, or you can just go ahead and build the game:
    ```
    cmake --build build --config RelWithDebInfo
    ```
1. The game gets built in `build/RelWithDebInfo/OttoMatic.app`. Enjoy!

## How to build the game manually on Windows

1. Install the prerequisites:
    - Visual Studio 2026 with the C++ toolchain (Visual Studio 2022 also works: pass `-G "Visual Studio 17 2022"` instead)
    - [CMake](https://cmake.org/download/) 4.2+ (needed for the Visual Studio 2026 generator)
1. Clone the repo **recursively**:
    ```
    git clone --recurse-submodules https://github.com/jm2/OttoMatic.git
    cd OttoMatic
    ```
1. Prep the Visual Studio solution:
    ```
    cmake -G "Visual Studio 18 2026" -A x64 -S . -B build
    ```
1. Now you can open `build/OttoMatic.sln` in Visual Studio, or you can just go ahead and build the game:
    ```
    cmake --build build --config Release
    ```
1. The game gets built in `build/Release/OttoMatic.exe`. Enjoy!

## How to build the game manually on Linux et al.

1. Install the prerequisites from your package manager:
    - C17 and C++20 compilers
    - CMake 3.21+
    - `pkg-config`
    - OpenGL development libraries (e.g. "libgl1-mesa-dev" on Ubuntu)
    - SDL's optional backend libraries, for audio, Wayland, X11 and so on: see [SDL's Linux notes](https://github.com/libsdl-org/SDL/blob/main/docs/README-linux.md)
1. Clone the repo **recursively**:
    ```
    git clone --recurse-submodules https://github.com/jm2/OttoMatic.git
    cd OttoMatic
    ```
1. Build the game:
    ```
    cmake -S . -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo
    cmake --build build
    ```
    SDL3 is built from the `extern/SDL3` submodule by default. Distribution packagers can
    use an installed SDL with `-DBUILD_SDL_FROM_SOURCE=OFF`; it must provide a compatible
    `SDL3Config.cmake`. Add `-DOTTO_USE_GLES3=ON` for the OpenGL ES 3.0 renderer.
    If you'd like to enable runtime sanitizers, append `-DSANITIZE=1` to the **first** `cmake` call above.
1. The game gets built in `build/OttoMatic`. Enjoy!

## How to build for mobile (iOS / tvOS / Android)

The phone, tablet and TV builds come from dedicated scripts (they are **not** part of `build.py`). They're meant for **sideloading and GitHub Releases**, not the App Store or Google Play. Every platform builds the same pinned `extern/SDL3` checkout.

### iOS / tvOS (macOS with Xcode 15+ required)

```
./build_ios.sh  simulator    # or: device
./build_tvos.sh simulator    # or: device
```

A device build can be packaged as an **unsigned** artifact for sideloading:

```
PACKAGE=1 CODE_SIGNING_ALLOWED=NO ./build_ios.sh  device   # -> OttoMatic-<ver>-ios-unsigned.ipa
PACKAGE=1 CODE_SIGNING_ALLOWED=NO ./build_tvos.sh device   # -> OttoMatic-<ver>-tvos-unsigned.zip
```

The unsigned `.ipa` / `.app` must be re-signed (AltStore, Sideloadly, or your own Apple ID in Xcode) before it will install on hardware. iOS renders through ANGLE on Metal: `build_ios.sh` downloads the prebuilt ANGLE XCFrameworks from [jm2/angle-ios](https://github.com/jm2/angle-ios), checks their SHA-256, and keeps them in the gitignored `cache/angle-ios/` directory (set `ANGLE_IOS_DIR` to use a local copy). tvOS uses Apple's OpenGL ES 3.0 framework. The layered Apple TV icons are generated from `packaging/io.jor.ottomatic.png` by `python3 tools/gen_tvos_icons.py`. See [iOSBuild/README.md](iOSBuild/README.md) for the full iOS walkthrough, manual CMake steps, and troubleshooting.

### Android (Android SDK + NDK 29.0.14206865 required)

```
./build_android.sh           # builds x86_64 + arm64-v8a, then assembles a debug APK
./build_android.sh run       # also installs and launches it on a connected device or emulator
```

`JAVA_HOME`, `ANDROID_HOME` and the pinned NDK are found automatically in a standard Android Studio install; set them yourself if the build can't find them. Windows users can run `build_android.ps1`, which applies the same SDK, NDK and staging rules. Both scripts need Ninja. Environment settings: `ABIS="arm64-v8a"` limits which ABIs are built, `GRADLE_TASK=assembleRelease` picks another Gradle task, and `SKIP_GRADLE=1` only compiles the native code. The APK targets Android 7.0 (API 24) and later on 64-bit devices (arm64-v8a and x86_64; 32-bit-only devices aren't supported), including Chromebooks and Android TV.

On first launch the game copies its data from the APK into app storage; it does this again only when the data in the APK changes.

## Touch controls

Touch controls work on every platform with a touchscreen, desktop included: the overlay appears on the first touch and hides again when you use a keyboard, mouse or gamepad. Trackpads, pens and controller touchpads never show it. Settings > Touch controls has the options.

To see the overlay without a touchscreen, set `OTTO_SMOKE_TOUCH_PREVIEW` to `stick`, `floating`, `arrows` or `menu` for a smoke run (see below). The button art is generated by `tools/gen_touch_sprites.py` (needs Pillow and NumPy) into `Data/Sprites/touch`:

```
python3 tools/gen_touch_sprites.py --preview touch-preview.png
```

## Tests

CMake builds the unit tests along with the game; run them with `ctest --test-dir build`. The touch-control tests (`Tests/TouchControlsTests.c`) cover device filtering, layouts across aspect ratios and safe areas, the stick, camera swipes, menu taps and ghost fingers.

On Linux, `python3 Tests/StartupSmokeTests.py build/OttoMatic` boots every level, the main menu and each touch overlay layout headlessly with SDL's offscreen video and dummy audio drivers, and checks that bad smoke options are rejected. `python3 Tests/VerifySmokeFrames.py build/OttoMatic build-gles3/OttoMatic` checks that rendered frames aren't blank and that the desktop GL and OpenGL ES 3.0 renderers draw the same frames.

`python3 Tests/VerifyApkAssets.py AndroidBuild/app/build/outputs/apk/debug/app-debug.apk` checks that the APK packages exactly the game data its `files.txt` lists, since first launch extracts only those files. CI runs it on every APK. In the Debug check build it first plants mixed-case names that the Android Gradle Plugin leaves out (`cvs/`, `Thumbs.DB`, `.DS_STORE`, `_tmp/` and so on), to confirm the manifest leaves out the same files.

The developer smoke options are:

| Option | Meaning |
|--------|---------|
| `--smoke-level N` | Boot straight into level N (0–9), skipping the intro |
| `--smoke-menu` | Boot straight into the main menu |
| `--smoke-frames N` | Quit after N frames (1–36000); required with the two above |
| `--smoke-size WxH` | Window size in pixels |
| `--smoke-dump file.ppm` | Save the last frame as a binary PPM |

Smoke runs step the game at a fixed 60 Hz with a fixed random seed, so frames are reproducible.

## CI and releases

`.github/workflows/FullCompileCheck.yml` runs on every pull request and push to `master`: desktop builds with unit tests on Linux (GCC, Clang, ARM64), Windows and macOS; a sanitizer build that runs the startup smoke tests; an OpenGL ES 3.0 build compared frame by frame with the desktop renderer; iOS and tvOS device and simulator builds; and Android debug and release APKs.

`.github/workflows/ReleaseBuilds.yml` makes a release when you push a `vMAJOR.MINOR.PATCH` tag on this repository. Before tagging:

1. Set `GAME_VERSION` in `version.properties` (and bump `ANDROID_VERSION_CODE` and `APPLE_BUILD_NUMBER`).
1. Give the version a dated entry in `CHANGELOG.md`.
1. Add a `<release>` entry for it at the top of `packaging/io.jor.ottomatic.appdata.xml`.

The tag must match `GAME_VERSION`. Every build must succeed before a complete, checksummed set of artifacts is uploaded to a draft GitHub Release, and the release is published only after every draft asset has been downloaded again and checked. A failed build or upload leaves no incomplete public release; re-run the failed workflow to retry. A release that is already public is never overwritten. Running the workflow by hand makes test builds: artifacts that need credentials are labeled **unsigned**, and nothing is published.

### CI release signing secrets

Set these under Settings > Secrets and variables > Actions on your fork.

| Secret | Used for |
|--------|----------|
| `APPLE_CODE_SIGN_IDENTITY` | macOS code-signing identity |
| `APPLE_DEVELOPER_CERTIFICATE_P12_BASE64` / `APPLE_DEVELOPER_CERTIFICATE_PASSWORD` | macOS signing certificate (base64 `.p12` and its password) |
| `APPLE_NOTARIZATION_USERNAME` / `APPLE_NOTARIZATION_PASSWORD` | macOS notarization (notarytool) |
| `APPLE_DEVELOPMENT_TEAM` | macOS notarization team ID |
| `ANDROID_SIGNING_KEY` | base64 Android release keystore |
| `ANDROID_KEY_ALIAS` / `ANDROID_KEYSTORE_PASSWORD` / `ANDROID_KEY_PASSWORD` | Android keystore alias and passwords |

- **Android:** a tagged release requires all four Android secrets, since Android won't install an unsigned APK. To make a keystore: `keytool -genkeypair -v -keystore release.jks -keyalg RSA -keysize 4096 -validity 10000 -alias ottomatic`, then store `base64 -w0 release.jks` as `ANDROID_SIGNING_KEY`. Keep the keystore safe: updates must be signed with the same key.
- **macOS:** with all six Apple secrets, the disk image is Developer ID signed and notarized. With none, the release ships an ad-hoc signed, un-notarized `-unsigned.dmg`, and the release notes say so. A partial set fails the release rather than silently downgrading.
- **iOS and tvOS:** always unsigned sideload builds that must be re-signed before installing on hardware.

(`SECRETS.md` in the repository root lists the in-game cheat codes, **not** these CI secrets.)

## Licensing packaged builds

Distributions must include both [LICENSE.md](LICENSE.md) and [THIRD-PARTY-LICENSES.md](THIRD-PARTY-LICENSES.md). The latter has the notices for the pinned SDL3 and Pomme sources and for other bundled code and data. A system-provided SDL package is subject to that package's own license terms.
