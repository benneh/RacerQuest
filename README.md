# RacerQuest 1.0.1

Relive the classic 1999 racing experience of STAR WARS Episode I: Racer from inside the cockpit, in standalone VR on Meta Quest 3.

> **Original PC game required.** You need to own and install the GOG or Steam edition of **STAR WARS Episode I: Racer**. RacerQuest is a free, unofficial VR port. No original game files are included.
>
> **Buy STAR WARS Episode I: Racer on [GOG](https://www.gog.com/en/game/star_wars_episode_i_racer) or [Steam](https://store.steampowered.com/app/808910/)**

RacerQuest is an independent, free and open-source project. It is not affiliated with, endorsed by or sponsored by Lucasfilm, Disney, Meta or their respective affiliates.

STAR WARS and all related characters, names, artwork and trademarks belong to their respective owners. You must own a legitimate copy of the original game to play. No original game files are included.

[Download the Windows installer](https://github.com/benneh/RacerQuest/releases/download/v1.0.1/RacerQuest-Setup.exe) · [Download the Quest APK](https://github.com/benneh/RacerQuest/releases/download/v1.0.1/RacerQuest-v1.0.1.apk) · [Watch the release trailer on YouTube](https://www.youtube.com/watch?v=RgsW4BEd8dY) · [Download the trailer (1080p60, 159 MB)](https://github.com/benneh/RacerQuest/releases/download/v1.0.0/Star-Wars-Episode-I-Racer-VR-v4-1080p60.mp4)

[![Cockpit view racing through a desert canyon](media/desert-canyon.jpg)](https://github.com/benneh/RacerQuest/releases/download/v1.0.0/Star-Wars-Episode-I-Racer-VR-v4-1080p60.mp4)

## About

- Original game Single-player Free Play and Tournament modes across 25 courses, and VR specific enhancements including:
- Immersive, Cockpit and follow racer views with head tracking
- Choose from 3 different controller steering modes, tilt, rotate and thumbstick along with left-handed control options and seat alignment
- Original cinematics and sound played from your own installation

## Get started

### Easy setup with the Windows installer

1. Install the GOG or Steam game on your PC.
2. Turn on developer mode for your Quest. This needs a free, verified Meta developer account. Connect the headset by USB and allow USB debugging when it asks.
3. Download and run **RacerQuest-Setup.exe**. It isn't code-signed, so Windows may show a "Windows protected your PC" warning. If you downloaded it from this page, choose **More info**, then **Run anyway**.
4. Check that it has found your game, then press **Install**. Keep the cable connected while it copies the game.
5. Put on the headset. RacerQuest opens and imports the game. When you reach the title screen, press **The game works, free up space** on the PC to remove the copied ZIP from the headset.

### Manual setup

1. Enable developer mode on your Quest and sideload the APK with SideQuest or ADB.
2. ZIP your installed GOG or Steam game folder and copy the ZIP to the Quest's **Download** folder. It must contain `SWEP1RCR.EXE` beside `data/`, at the archive root or inside one parent folder. The filename does not matter. Finish copying before importing.
3. Open **RacerQuest**.	 Choose **Set up game from Downloads**, grant file access on the Android screen, then return to the game. Import runs automatically; no manual extraction or asset conversion is needed.
4. After import and the opening films, choose **Single Player Free Play** or **Single Player Tournament** on the original title screen. Choose or create a racer, then select your vehicle and course. Tournament includes career progression and shops.

## Screenshots

| Choose your course | Off the starting grid |
| --- | --- |
| ![Holographic course selection](media/course.jpg) | ![Racers leaving the grid](media/grid.jpg) |
| **Ice canyon** | **Volcanic tunnels** |
| ![Racing between ice walls](media/snow.jpg) | ![Cockpit view in a red tunnel](media/lava.jpg) |

## Build and modify

[Download the matching source ZIP](https://github.com/benneh/RacerQuest/releases/download/v1.0.1/RacerQuest-v1.0.1-source.zip) or check out the release tag. The [Windows build guide](BUILDING.md) covers the Android tools, signing and sideloading. The Windows installer's source is in [installer/windows](installer/windows). See [changes](CHANGELOG.md) and [contributing](CONTRIBUTING.md).

RacerQuest is distributed under the [GNU Affero General Public License v3](LICENSE), with [component-specific terms and credits](THIRD_PARTY.md). You may modify and redistribute the covered software under the applicable licences. It comes without warranty. On the headset, choose **About & licences** during setup or from Options.

This release draws on SW_RACER_RE, Blender SWE1R, OpenSWE1R, FFmpeg, Khronos OpenXR and MIT KEMAR. The software licence does not grant rights to the original game, trademarks or media shown here. The trailer was recorded on a development build. Recording tools are excluded from the release APK.

## Support development

RacerQuest is free. If you enjoy racing in VR, you can [support development on Ko-fi](https://ko-fi.com/benhacks).

## Unofficial fan-made VR port

RacerQuest is an independent, free and open-source project. It is not affiliated with, endorsed by or sponsored by Lucasfilm, Disney, Meta or their respective affiliates.

STAR WARS and all related characters, names, artwork and trademarks belong to their respective owners. You must own a legitimate copy of the original game to play. No original game files are included.

Donations are entirely optional and support independent software development.

