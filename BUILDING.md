# Building RacerQuest 1.0.0

Use 64-bit Windows and Python 3.11 or newer. Extract the source ZIP or clone the repository to a short writable path. Open PowerShell there. The pinned OpenXR SDK is included. No game files, Meta SDK or network downloads are needed during compilation.

## Toolchain

The tested layout is Unity 6000.5.3f1 Android Build Support with OpenJDK, Android NDK 27.2.12479018 and Android SDK. Install SDK platform 34, Build Tools 36.0.0, platform-tools and CMake 3.22.1 with Ninja. The build uses the NDK toolchain, not the Unity runtime.

Set RACER_ANDROID_TOOLS to the parent of SDK, NDK and OpenJDK if your location differs. The default is shown below.

~~~powershell
$env:RACER_ANDROID_TOOLS = 'C:\Program Files\Unity\Hub\Editor\6000.5.3f1\Editor\Data\PlaybackEngines\AndroidPlayer'
python tools/build.py --release
python tools/verify_package.py --release
python tools/package_source.py --package-report build/quest-v100-package.json
~~~

The sideload package is dist/RacerQuest-release.apk. Release builds disable debugging and recording. Omit --release from the first two commands for a recorder-enabled development build. Use a fresh build directory when switching configurations. Verification preserves immutable snapshots in dist and rejects different bytes under the same snapshot name. Make changes in a fresh checkout or increase the version for a new release.

## Signing and installation

The first release build generates your own local/release.keystore and local/release.password. Keep both confidential and backed up securely. Never distribute local/. Development builds use a separate development key. Android only permits in-place updates with a compatible signing identity. You cannot update the official build using your personal key. Use a test headset or preserve your data before changing builds.

With developer mode enabled and USB debugging authorized on your own test headset, install your build with the command below. Launch RacerQuest from Unknown Sources and follow the import instructions in README.md.

~~~powershell
& "$env:RACER_ANDROID_TOOLS\SDK\platform-tools\adb.exe" install -r dist/RacerQuest-release.apk
~~~

## Modifying inputs

Edit native/ for the C++ implementation and android/ for the launcher, import and panel rendering. The three WAVs are the menu audio inputs. Recreate the animated fallback controllers with python tools/generate_grips.py. Their source is procedural and uses no external meshes. The optional XR_FB_render_model path uses the vendored JsonCpp and Basis Universal sources to read skinned GLB meshes and KTX2 textures supplied by the running headset. Only the Touch Plus layout has been tested. The build packages the menu summary from notices/ABOUT.txt as assets/legal/about.txt. It combines the full texts from notices/, LICENSE and the vendored libraries into assets/legal/licences.txt.

The checked-in decoder and headphone headers are build inputs. Optional regeneration is described in notices/ffmpeg and notices/mit-kemar. Revision pins are in dependencies.lock.json. Place the three pinned FFmpeg C sources in research/ffmpeg-sanm before running generate_sanm_tables.py and generate_vima_tables.py. The original game executable, data, saves, development logs and private signing keys are excluded. APK signatures and machine-specific build details can differ between independent builds.

Build optional native test targets with python tools/build.py --release --native-only --all-native-targets. Some tests require user-supplied data. The controller tests need assets/grips/ relative to their working directory.
