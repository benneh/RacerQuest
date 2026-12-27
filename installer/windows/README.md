# RacerQuest Setup for Windows

One download, `RacerQuest-Setup.exe`, for players who don't want to use ADB or ZIP files. It finds the GOG or Steam copy of the game, installs RacerQuest over USB, copies the game to the headset and starts it. Nothing else needs to be installed on Windows 10 or 11.

## What it does

1. Finds the game through the GOG and Steam registry entries, every Steam library, and the usual folders. The player can also pick `SWEP1RCR.EXE`. Each copy is checked by the same rules as the headset app.
2. Watches for the headset and shows the next step: cable, developer mode, driver, or the Allow question.
3. Installs the APK as an update. It never uninstalls the app or clears its data.
4. Allows RacerQuest to read files on the headset (`MANAGE_EXTERNAL_STORAGE`), the access the app otherwise asks for on first start. The window says so before Install is pressed.
5. Packs `SWEP1RCR.EXE` and `data/` into `Download/RacerQuest-game-files.zip` on the headset. It has a `.part` name until complete, so the app cannot import half a copy.
6. Starts RacerQuest, which imports the ZIP. A button then removes that ZIP.

If other game ZIPs are in Download, it asks before moving them to `Download/RacerQuest older copies`, because the app stops when it finds more than one.

No game files are in the installer. The package contains the RacerQuest APK, `adb.exe` with its two DLLs, and their licences, which the Licences button opens.

ADB is Apache 2.0 and has libusb (LGPL 2.1) built in. When publishing the installer, put the three archives from `third-party/source` beside it in the release. See [THIRD-PARTY.txt](THIRD-PARTY.txt).

## Build

Needs the Android SDK build-tools, a JDK for `apksigner`, and [Platform-Tools 35.0.2](https://dl.google.com/android/repository/platform-tools_r35.0.2-win.zip) unpacked into `third-party/platform-tools-35.0.2`. The source archives are the `platform-tools-35.0.2` tags of `packages/modules/adb`, `external/libusb` and `development` (`host/windows/usb`) on android.googlesource.com. Newer Platform-Tools may have no public source tag, so check before changing version. The C# compiler is part of Windows.

```powershell
.\build.ps1 -Apk ..\..\release-1.0.1\RacerQuest-v1.0.1.apk -AndroidSdk C:\Android\Sdk -JavaHome C:\jdk -Tests
```

The build refuses an APK older than 207, a development build, or an unexpected signing key (`-SignerSha256` sets your own). The supported-game values are read from `GameExecutable.java`.

## Test

`-Tests` also builds `build\InstallerTests.exe` and a pretend headset. No headset is needed.

```powershell
build\InstallerTests.exe logic <empty folder>
build\InstallerTests.exe screens <empty folder> <folder for screenshots>
build\InstallerTests.exe game <game folder> <new ZIP path>
build\InstallerTests.exe find
```
