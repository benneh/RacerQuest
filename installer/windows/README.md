# RacerQuest Setup for Windows

One download, `RacerQuest-Setup.exe`, for players who don't want to use ADB or ZIP files. It finds the GOG or Steam copy of the game, installs RacerQuest over USB, copies the game to the headset and starts it. Nothing else needs to be installed on Windows 10 or 11.

## What it does

1. Finds the game through the GOG and Steam registry entries, every Steam library, and the usual folders. The player can also pick `SWEP1RCR.EXE`. Each copy is checked by the same rules as the headset app.
2. Watches for the headset and shows the next step: cable, developer mode, driver, or the Allow question.
3. Downloads the latest RacerQuest release from GitHub, checks it, and installs it as an update. It never uninstalls the app or clears its data.
4. Allows RacerQuest to read files on the headset (`MANAGE_EXTERNAL_STORAGE`), the access the app otherwise asks for on first start. The window says so before Install is pressed.
5. Packs `SWEP1RCR.EXE` and `data/` into `Download/RacerQuest-game-files.zip` on the headset. It has a `.part` name until complete, so the app cannot import half a copy.
6. Starts RacerQuest, which imports the ZIP. A button then removes that ZIP.

If other game ZIPs are in Download, it asks before moving them to `Download/RacerQuest older copies`, because the app stops when it finds more than one.

No game files are in the installer. The package contains `adb.exe` with its two DLLs and the licences, which the Licences button opens.

## Which RacerQuest it installs

The app is not inside the installer. When the player presses Install, it follows `releases/latest`, reads that release's `SHA256SUMS.txt`, and downloads the one `.apk` listed there. It stops before changing the headset if the PC is offline, the checksum is wrong, or the APK is not signed with the RacerQuest release certificate.

So a new app release does not need a new installer, but each release must:

- be marked as the latest release, not a pre-release
- include `SHA256SUMS.txt` with exactly one `.apk` line, and that APK under the same name
- be signed with the usual release key
- have all its files attached before it is published. Prepare it as a draft.

Rebuild the installer if the supported game versions, ADB or the release key change.

ADB is Apache 2.0 and has libusb (LGPL 2.1) built in. When publishing the installer, put the three archives from `third-party/source` beside it in the release. See [THIRD-PARTY.txt](THIRD-PARTY.txt).

## Build

Needs [Platform-Tools 35.0.2](https://dl.google.com/android/repository/platform-tools_r35.0.2-win.zip) unpacked into `third-party/platform-tools-35.0.2`. The source archives are the `platform-tools-35.0.2` tags of `packages/modules/adb`, `external/libusb` and `development` (`host/windows/usb`) on android.googlesource.com. Newer Platform-Tools may have no public source tag, so check before changing version. The C# compiler is part of Windows.

```powershell
.\build.ps1 -Tests
```

The supported-game values are read from `GameExecutable.java`. `-SignerSha256` sets the certificate to accept, for your own releases. To download from your own repository, change `Releases` in `Core.cs`.

## Test

`-Tests` also builds `build\InstallerTests.exe` and a pretend headset. No headset is needed. Only `download` uses the internet: it fetches the real latest release.

```powershell
build\InstallerTests.exe logic <empty folder>
build\InstallerTests.exe download <empty folder>
build\InstallerTests.exe screens <empty folder> <folder for screenshots>
build\InstallerTests.exe game <game folder> <new ZIP path>
build\InstallerTests.exe find
```
