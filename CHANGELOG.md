# Release history

## 1.3.0 · Android build 242 · 2 January 2027

Adds the original game's LAN multiplayer. Host or join races on your local network, including against the original Windows game.

Adds the original game's force feedback settings, felt through the Quest controllers. They are in Options, under Force feedback. Engine rumble is off by default.

## 1.2.0 · Android build 235 · 1 January 2027

Adds a slide button that works like the original's. Hold the left grip, or the left trigger in HOTAS, to loosen the pod's grip while you steer normally. Roll left has moved from the left grip to holding the left stick click. Left-handed mode mirrors both.

Matches the handling to the original game's code. Grip and cabin swing no longer depend on the headset's frame rate, so pods drift as they did at 30 FPS while the picture runs at 120. Also corrected: damage from scraping walls and rubbing pods, leaning and rolling, steering pull from damaged engines, engine fires, and how tightly the pod turns with its nose up or down. Reversing is added: when nearly stopped, release the throttle and pull the right stick back.

The thumbstick and throttle trigger now follow the original's response. Half stick gives a gentler turn, and full stick is unchanged. Full thrust arrives at 85% trigger travel.

Adds HOTAS throttles as an experimental steering option. Rest your arms for full power, slide one hand back to turn that way, and slide both back to brake. The cockpit's throttle levers move with your controls in every steering mode. Cockpit throttle levers in VR settings hides them.

Adds support for the community SWE1R HD Redraw texture packs, which are downloaded separately. Choose Add HD texture pack in Game files, and switch them with HD textures in VR settings.

Adds the original 3, 2, 1 countdown symbols and final lap message.

Races hold 120 FPS more steadily with race antialiasing on and other racers in view.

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
