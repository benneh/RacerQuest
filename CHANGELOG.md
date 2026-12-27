# Release history

## 1.1.0 · Android build 216 · 28 December 2026

Adds the original race HUD, with lap, time, position, speed, engine and map displays in every view. It is now the default. Race display in VR settings switches between the original HUD, the cockpit dashboard and both.

Adds a steering wheel mode. Hold the controllers as though gripping a large wheel and turn it with both hands. Set Steering to wheel (both hands) in Controls.

Fixes lens flare showing through canyon walls when race antialiasing is on.

The Windows installer now downloads the latest RacerQuest release from GitHub instead of containing one version, so it needs an internet connection. It checks the download and its signing certificate before installing.

## 1.0.1 · Android build 208 · 27 December 2026

Adds support for the Steam edition of the game. ZIP the installed Steam folder and import it in the same way as the GOG edition. If a different version is selected, the import message now includes a short code to quote when asking for help.

Adds a Windows installer that finds your GOG or Steam copy, installs RacerQuest over USB and copies the game to the headset.

## 1.0.0 · Android build 206 · 24 December 2026

First public release candidate for Quest 3. Includes single-player racing, career progression, game ZIP import, configurable VR controls and cinematic playback.

Compared with the private build, this version adds a one-page licence summary with the full texts stored in the APK, headset-supplied Touch Plus controllers with original animated fallback grips, a separate release signing identity and source packaging. Menus are antialiased. Races are too by default, with a Race antialiasing switch in VR settings. Recording is available in development builds only.

Build 206 also changes the Android app ID to com.benhacks.racerquest and adds an app icon. The first-run setup page appears reliably and explains how to continue if file access is declined. Racer names use the Quest system keyboard. Back returns to the previous screen throughout the menus.
