# 3DNewLand

[![release](https://img.shields.io/github/v/release/gminustwo/3DNewLand?filter=v%2A&sort=semver&display_name=tag&label=release&color=orange)](https://github.com/gminustwo/3DNewLand/releases/latest)
[![downloads](https://img.shields.io/github/downloads/gminustwo/3DNewLand/total?label=downloads&color=brightgreen)](https://github.com/gminustwo/3DNewLand/releases)
[![Discord](https://img.shields.io/discord/1576040809227227343?label=Discord&logo=discord&logoColor=white&color=5865F2)](https://discord.gg/AxmxK2dmRR)
[![Buy Me a Coffee](https://img.shields.io/badge/Buy%20Me%20a%20Coffee-support-FFDD00?logo=buymeacoffee&logoColor=black)](https://buymeacoffee.com/rengar)

*Super Mario 3D Land* (Nintendo 3DS) on PC, without an emulator: the game's own code,
recompiled from your copy into a native program, on one screen. The 3DS's top screen
fills your display at its shape (16:9, 16:10, 21:9 or 32:9) and the touch screen is never
shown: its menus are drawn over the game and its buttons are on your controller.

3DNewLand holds nothing from the game. You supply your own decrypted dump of
*Super Mario 3D Land*; the launcher builds the native code from it once.

## Features

- **One screen** in every view: the game's menus, notices and file select appear in the
  middle of the picture (a pause menu as its buttons alone); the stocked item and the camera's
  turns are buttons. **3DS mode** shows the game as the 3DS does instead: both screens, the top
  one above the touch screen, at 5:3, the mouse (or a touch screen) as the stylus.
- **Widescreen and ultrawide**: 16:9, 16:10 (Steam Deck, laptops), 21:9 and 32:9 show more
  of the level, with the HUD kept at its shape in the corners (or within the middle 16:9). The
  game's camera is widened to the whole view, so enemies, blocks and coins at the sides are there
  instead of popping in ("Draw only the 3DS's view" turns this off), and the world maps fill the
  view at the game's own framing.
- **Two players, here or online**: Mario and Luigi play the courses together, as in *Super Mario 3D World*, on two
  controllers or over the internet, with a friend by a room code or with anyone from the list of public rooms, through a
  private relay. See [Playing together](#playing-together).
- **30 FPS as the game runs it, and 60, 90, 120 or 144 FPS** by frame interpolation (pictures
  between the game's frames, one frame behind). Or the game itself draws 60 frames a second
  with AlonBorodAHub's 60 FPS patch (a preview; the MODS tab installs it), its play still at 30.
- **Up to 4K internal resolution** (9x, 2160 lines) and beyond, FSR 1 upscaling, FXAA,
  anisotropic filtering, video presets, a camera zoom (out to 0.70 to see more around Mario,
  or in to 1.50), and the distance fog off if you like.
- **HDR** (HDR10 or scRGB), with highlight and paper-white levels and a reset (the whites go to 2.5 times paper white by default).
- **Texture packs** in Azahar's format. The left stick's click (or T) turns them off and on
  in play, to compare with the game's own.
- Stereoscopic 3D (side by side), V-Sync, an FPS counter.
- **Controller vibration** (the 3DS has none): the controller shakes when the game's camera does
  (a ground pound's landing, Mario hurt, Thwomps, Bowser, explosions), as strongly as it does,
  and when Mario loses a life. On by default, with a strength setting (CONTROLS tab).
- A launcher, a settings menu styled for the game (F1, or Back + Start on a controller),
  controller rebinding, save states (Select + R to save, Select + L to load: Back + RB and
  Back + LB on an Xbox pad), fast-forward (held), cheats (invincible, infinite lives, stop
  the timer), a log of every play session, in-game updates.

## Play

1. Download the newest release for your system from
   [Releases](https://github.com/gminustwo/3DNewLand/releases/latest): the Windows zip, the
   Linux AppImage (Steam Deck too) or the macOS zip (Apple Silicon). For Android, see
   [On Android](#on-android); for a Switch with homebrew, [On Switch](#on-switch-homebrew).
2. Unpack it anywhere you can write to. Your saves, settings and logs go in a `user` folder
   beside the program (beside the AppImage on Linux; on a Mac in
   `~/Library/Application Support/3dnewland`, or in a `user` folder you make beside
   `3dnewland.app`). The Mac app is not notarized: the first time, choose **Open Anyway** in
   System Settings, Privacy & Security (or run `xattr -dr com.apple.quarantine 3dnewland.app`).
3. Start `3dnewland.exe` (or the AppImage). In the launcher's GAME tab, choose your
   decrypted dump of **Super Mario 3D Land**: a `.3ds`, `.cci`, `.cxi` or `.zcci` file, of one of
   the releases below. The launcher checks it and builds the native code (a few minutes, once).
4. Press **Play**. `3dnewland-direct.exe`, which the launcher writes beside the program,
   starts the game without the launcher; so does **Skip the launcher**.

These releases of the game work, each in its own languages (**Language** on the launcher's GAME tab):

| Release | Revision | Languages |
| --- | --- | --- |
| USA (CTR-P-AREE) | 1 | English, French, Spanish |
| Europe (CTR-P-AREP) | 2 | English, French, German, Spanish, Italian, Dutch, Portuguese, Russian |
| Japan (CTR-P-AREJ) | 2 | Japanese |
| Korea (CTR-P-AREK) | the first | Korean |
| Taiwan (CTR-P-AREW) | the first | Traditional Chinese, English |

Other revisions of them (the first USA printing, for example) are not supported: the launcher says so when it builds
the native code. A save works in every release. The native code and save states belong to the release they were made
with: choose another game file, and the launcher asks you to build the native code again.

### On Android

**[How to install on Android (video)](https://youtu.be/MQ2ipegMHRg)**

The app is `3dnewland-<version>-android-arm64.apk` on
[Releases](https://github.com/gminustwo/3DNewLand/releases) (the newest release that has it). It
needs Android 10 or newer on a 64-bit phone or handheld with Vulkan 1.1 or newer (1.3 is the
best tested). Play with a controller, or with the touch controls: the 3DS's buttons and circle
pad drawn over the game (CONTROLS tab, on by default; they step aside while a controller is
used). Android's Back button opens the settings. It can't build the native code itself, so the PC version builds it:

1. On the PC, with your game file chosen: GAME tab, **Build for Android** (a few minutes).
2. Copy your game file and the PC's `user/nl/recomp-android` folder to the device, into its
   Download folder for example (over USB, or any way you like).
3. Install the APK (allow your browser to install apps when Android asks) and start it.
4. On its GAME tab, **Browse...** takes the game file and **Choose recomp-android...** the folder
   (open it, then **Use this folder**). The app copies both into its own folder. Play.

Both can also be put in place by hand over USB, after the app's first start: the game file in
`Android/data/io.github.gminustwo.newland/files/user`, and the `recomp-android` folder in the
`user/nl` folder there. The app then finds them by itself.

### On Switch (homebrew)

**Very experimental:** it has only been run in an emulator so far, never on a real Switch, and it was slow there in
courses. It needs a Switch that already runs Atmosphère and the homebrew menu, and a game to start the menu from.

1. Unzip `3dnewland-<version>-switch.zip` to the top of the SD card: it makes `switch/3dnewland/3dnewland.nro`.
2. On a PC, with your game file chosen: GAME tab, **Build for Android** (a few minutes). The Switch runs the same code.
3. Copy your game file to `switch/3dnewland/user` on the SD card, and the PC's `user/nl/recomp-android` folder to
   `switch/3dnewland/user/nl`.
4. Hold **R** while starting any game, until the homebrew menu opens, and choose 3DNewLand there. Started from the
   album, the homebrew menu has too little memory for it.

The first start takes a while (it compiles its shaders). It starts at 2x resolution and 30 FPS; the settings change both.
Restart and Quit go back to the HOME menu. It has no online play, in-app updates, mod downloads or bug report sign-in:
for a new version, copy the new `.nro` over the old one.

The app has no in-app update: install a newer APK over it, and your saves and settings stay.
If its launcher then says the native code was built for another version, build it again on
the PC.

## Playing together

The menu's **CO-OP** tab (F1, or Back + Start). Mario and Luigi play every course together; each has his own power-ups.
Who falls loses a life and floats in a bubble beside the other; who is left far behind, or stays behind when the other
goes down a pipe or through a warp, floats along in one too. The top of the screen says when jumping brings him back.
The course starts again only when both are out, and either one ends it at its goal pole. The camera follows both and
widens as they part. With two players the picture is 16:9. In Toad Houses and on the maps, player 1 is alone.

- **On one computer:** turn on **Two players here**. The second player has the second controller. With a single
  controller, the second player has it and the first one plays on the keyboard. It starts with the next course you enter.
- **Online, to host:** choose **Host: a friend joins my game** in the game's menu and give your friend the room code it
  shows. Your game stops for some seconds while it is sent to them (about 20 MB), then you play on from where you were,
  with your friend as player 2.
- **Online, to join:** type the code and choose **Join my friend's game**. Your own game waits: your place in it comes
  back when you leave, and your saves are never touched (your friend's are kept apart, in `user/native-save-online`).
- **Public rooms:** with **Show my room in the public list** on, the room you host is listed under **Your name**, and
  anyone can join it without the code. To join one, pick it under **Public rooms**, or choose **Join any public room**.
  The list shows the rooms of your own version of 3DNewLand, with the same game mods.

Both players need the same version of 3DNewLand, the same release of the game (both USA, or both Europe...) and the same
game mods (texture packs don't matter).
The host's computer and the guest's play at the speed of the slower one. Save states wait until the session ends. The
host's cheats count for both, and the camera zoom is 1.00 while you play online. Windows, Linux and macOS play online
with each other; the Android app has no online play yet.

**Private relay only** (on by default) sends everything through Cloudflare's relay, encrypted from one computer to the
other, so neither player sees the other's internet address. Turn it off, on both computers, to connect straight when
that works. The room service sees the room code and passes on the few messages the two need to find each other; it is
the one 3D New World and the other gminustwo ports use.

## Controls

| Action | Controller | Keyboard |
|---|---|---|
| Move | Left stick (or the D-pad) | W A S D (or the arrows) |
| Jump | A or B | Space (or F) |
| Run, throw | X or Y (hold) | V (or R) |
| Crouch; ground pound in the air | LB or RB, LT or RT | Q or E, Left Shift or C |
| Turn the camera (it eases back) | Right stick left / right | 2 / 3, or drag with the right mouse button |
| The game's 3D camera icons | Right stick up / down | 1 / 4 |
| Use the stocked item | Back (View, Share, -) | Backspace |
| The world map's touch screen (its worlds and courses): show, put away | Back; Back or B | Backspace; Backspace or Space |
| Pause | Start | Tab |
| Settings | Back + Start | F1 |
| Save state / load state | Back + RB / Back + LB (Select + R / Select + L) | F5 / F8 |
| Fast-forward (held, up to 3x) | Right stick click | G |
| Texture packs off / on (to compare) | Left stick click | T |
| Fullscreen | | F11 |

In menus, an Xbox or PlayStation controller chooses with its bottom button (A, Cross) and
goes back with its right one; in play its buttons keep the game's layout by position. The game's own
Ⓐ Ⓑ Ⓧ Ⓨ in its text follow the device: Cross, Circle, Triangle and Square with a PlayStation
controller, and the keys bound to them on the keyboard (Ⓕ, a space sign, Ⓡ, Ⓥ by default). A
Nintendo layout for menus, rebinding every control, the right stick's role, the trigger press
point and the stick's dead zone (5% by default) are on the settings' CONTROLS tab.

On the 3DS the stocked item and the camera arrows are on the touch screen: here they are
touches 3DNewLand makes for you while a course is on. On a world map, Back shows its touch screen
(the worlds' tabs and their courses) over the game, and Back or B puts it away; there LB and RB
choose the world, the stick or the D-pad moves a ring along the courses, and A takes Mario to
the one it rings. Once Luigi is rescued, Down moves the ring to the round "L" button at the lower
right, and A changes to Luigi (and back to Mario with "M"). On the file select,
Left moves to a file's notebook and A opens it (Copy and Erase); there Left and Right choose and A
picks.

## Settings

The settings menu (F1, Back + Start) has these tabs:

- **GAME**: volume, 3DS mode (from the next start), **Discord Rich Presence** (on: with the Discord
  app open on the same computer, your profile shows the course or world map you're on and your
  Star Medals; not in the Android app), quick save and load, restart, quit. In the
  launcher: the game file, the native code, the language (the ones your release has), saves
  import, updates, **Join the Discord** (chat and news; bugs still go to GitHub Issues) and
  **Buy Me a Coffee** (support the project). The game's menu has the Discord button too.
- **DISPLAY**: video presets, fullscreen, widescreen, ultrawide, fill 16:10, 4:3 mode (a quarter
  more of the level above and below), HDR, stereoscopic 3D, FXAA, smooth texture packs,
  brightness, contrast and saturation, internal resolution, anisotropic filtering, upscaling,
  frame rate (30, 60, 90, 120, 144), V-Sync, the FPS counter, the menu's size; for slower
  computers, power-saving waits, drawing only the 3DS's view, the texture packs' size and the
  graphics API (Vulkan or OpenGL).
- **HUD**: the HUD in courses shown or hidden; where its pieces go, on a small picture of the
  view: the coins, the stored item, the time, the course's number, the Star Medals and the lives,
  each in a corner, in the middle of the top or bottom edge, or hidden (pieces in one place stack
  from the edge); the HUD within the middle 16:9 on ultrawide screens; the size of the
  touch-screen menus drawn over the game and how much the game behind them is darkened. The
  item, the course, the medals and the lives are the touch screen's, drawn on the one screen by
  the game itself.
- **CHEATS**: Invincible (enemies and spikes don't hurt Mario; a pit, lava or poison still costs
  a life), Infinite lives (no life is lost) and Stop the timer (a course's timer stays at its
  full time and never runs down).
- **TEXTURES**: texture packs (in `user/mods/textures/`, each in its own folder; the first
  listed wins) and the dumping of the game's textures.
- **CONTROLS** (on Android also the touch buttons' look, dark or white), **MODS** and **REPORT** (your session logs, and the bug report form). MODS lists
  the game mods (in `user/mods/game/`) and installs AlonBorodAHub's 60 FPS patch as one (made for the USA release, and
  offered with it only): it
  downloads the patch (3 KB) from its author's GitHub, checks it, and makes the executable
  header it needs from your game file. Turn the mod off in the list for the game's own 30.

## Saves

Saves are in `user/native-save/savedata/GameData.bin` (the game's own file: its three files
and its settings). **Import saves...** in the launcher brings them from a 3DS backup
(Checkpoint, JKSM) or a 3DS emulator's folder (Azahar, Citra, Lime3DS); the saves it replaces
go to `user/nl/save-backups/` first.

**On several computers:** the launcher's **Saves folder** (GAME tab; not in the Android app) keeps the saves in a folder
you choose instead, one that Dropbox, Google Drive, OneDrive or Syncthing keeps the same on all of them. Choose it on each
computer: the first one's saves go there (in a `3DNewLand` folder), and the others ask whether to use them. Quit the game
and let the folder finish syncing before you play on another computer. If the folder isn't there when you start, the
game waits for it instead of beginning a new save. 3DNewLand needs no account for it: it only reads and
writes the folder. Save states stay on each computer.

Save states are in `user/states/` and load only into the
build that made them, with the same game mods (a state made with the 60 FPS patch on loads only
with it on).

## Known issues

- The game decides what to draw for the 3DS's own view, but it sends much beyond it (in World
  1-1, a quarter to a third of its draws lie wholly outside), so 21:9 and 32:9 show the level
  around it. Something that still appears late at the far left or right is worth a report.
- Two players is new: not every course, boss and cannon has been played through with it. If something goes wrong, a
  report with the log of the session helps (online, both players' logs).
- The title screen's "Press A to Start!" and the HOME Menu line are on the touch screen and
  are not shown: press A or Start on the title.
- The save import is built in (from msr2ds) but has not been tried with this game yet. Game
  mods (files in place of the game's, in `user/mods/game/<mod>/romfs/`) and texture packs (the
  TEXTURES tab dumps the game's textures with Azahar's names, and loads packs made from them)
  work.
- The European, Japanese, Korean and Taiwanese releases are new here, and have been played far less than the USA one. In
  a bug report, say which one you play (the log names it too).

## Reporting a problem

Open an issue on the [Issues](https://github.com/gminustwo/3DNewLand/issues/new/choose) page
and pick **Bug report**: the form asks for what helps.
Please check the open issues first, and report one problem per issue. The REPORT tab of the
settings lists your session logs by date and time and opens the form. What to have at hand:

- **3DNewLand's version**: at the bottom of the launcher's GAME tab and on the log's first
  line, e.g. "3DNewLand 0.1.0". Newer versions may already fix it: the launcher offers
  updates.
- **What happened and where**: the world and course (or menu, cutscene, the launcher) and
  the moment, whether it happens every time, and how to get there.
- **The session log (required)**: a bug report needs the log of the play session where the
  problem happened. Every start writes a new one, named by the date and time it started
  (`3dnewland_2026-12-05_09-43-50.log`), and the newest 10 are kept, so a later start never
  overwrites it: if you started the game again afterwards, pick the right one by its date
  and time, and drag it into the issue. It's in the `logs` folder of your user folder
  (**Open the user folder** in the launcher opens it):
  - Windows: `user\logs` next to `3dnewland.exe` (or `%LOCALAPPDATA%\3dnewland\user\logs` if
    that folder can't be written)
  - Steam Deck / Linux: `user/logs` beside the AppImage (or
    `~/.local/share/3dnewland/user/logs` if that folder can't be written)
  - Android: `Android/data/io.github.gminustwo.newland/files/user/logs` (over USB from a PC)
  - Switch: `switch/3dnewland/user/logs` on the SD card

  It lists your settings, your PC, the frame rate every 30 seconds, where you were, and what
  the game was doing in a freeze or a crash. Your home folder is written as `%USERPROFILE%`
  or `~`, so you can attach it as it is.
- **Your setup**: the controller (and whether you start 3DNewLand from Steam), your display
  and aspect ratio, the frame rate, a texture pack or mods if you use them, your PC's CPU and
  graphics card.
- **A screenshot or a short video** for anything you can see.

Ideas and feature requests go on
[Discussions > Feature Requests](https://github.com/gminustwo/3DNewLand/discussions/categories/feature-requests)
instead, where others can upvote them; if someone asked already, upvote theirs. Please report
problems on Issues only, and ideas on Feature Requests only.

## How it works

`tools/nl/recomp/` translates the game's ARM code (its `code.bin`, from your dump) into C++,
built into a library the program loads. `native/` runs it: the 3DS's operating system
services, the graphics chip (PICA200) on Vulkan or OpenGL, the DSP's audio, the touch screen
and buttons, all in the program, with no 3DS system files. The touch screen's draws are
recorded and drawn again over the top screen when they hold a menu, and the game's frames are
blended for the faster frame rates.

## Build

No dump is needed to build: the program holds nothing from the game. It needs CMake, Ninja,
GCC or Clang, SDL2, the Vulkan headers and loader, glslc (or glslangValidator), zstd, and
libpng with zlib. The version is `NL_NATIVE_VERSION` in `native/CMakeLists.txt`.

### Windows (MSYS2 UCRT64)

```sh
pacman -S --needed mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,SDL2,zstd,libpng,vulkan-headers,vulkan-loader,shaderc}
bash tools/build_netdeps.sh build/netdeps-win   # online play's libraries, once (without them it is left out)
cmake -S native -B build -G Ninja -DNL_NETDEPS=build/netdeps-win && cmake --build build -j 8
build/3dnewland.exe                      # from the UCRT64 shell; its user folder is build/user
python tools/package/windows.py build    # -> dist/3dnewland-<version>-windows-x64.zip
```

### Linux and the Steam Deck AppImage

```sh
sudo apt install cmake ninja-build g++ libsdl2-dev libvulkan-dev glslc libzstd-dev libpng-dev
cmake -S native -B build -G Ninja && cmake --build build
LINUXDEPLOY=<linuxdeploy AppImage> bash tools/package/appimage.sh build   # -> dist/3dnewland-<version>-x86_64.AppImage
```

### Android

The Android SDK with NDK 27.3.13750724, and JDK 17 or newer:

```sh
cd native/android
./gradlew assembleRelease -Pnl.sdl2=<SDL 2 source> -Pnl.zstd=<zstd source> -Pnl.png=<libpng source>
```

`NL_ANDROID_KEYSTORE`, `NL_ANDROID_KEYSTORE_PASS` and `NL_ANDROID_KEY_ALIAS` sign it with your
key.

### Switch

devkitPro's devkitA64, libnx, switch-mesa, switch-sdl2, switch-libpng and switch-zstd, and the Vulkan SDK (its headers and `glslc`):

```sh
cmake -S native -B build-switch -G Ninja -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/Switch.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build-switch
python tools/package/switch.py build-switch   # -> dist/3dnewland-<version>-switch.zip
```

### The native code by hand

```sh
python tools/nl/recomp/build_module.py --dump <dump.cci> --user <user folder> [--cxx clang++]
```

It needs Python 3 with capstone, and a C++ compiler. The library goes into
`<user>/nl/recomp/`. It is code translated from the game: keep it for your own use.

## Credits

3DNewLand is built on [msr2ds](https://github.com/gminustwo/msr2ds), the native
*Metroid: Samus Returns* port: its recompiler, 3DS runtime, renderer, launcher and menus.
The 60 FPS patch the MODS tab installs is
AlonBorodAHub's ([mario-3d-land-60fps](https://github.com/AlonBorodAHub/mario-3d-land-60fps));
it is downloaded from its author's GitHub and is not part of 3DNewLand.

Two players was made with the help of [RedPepper](https://github.com/3dsdecomp/redpepper), the decompilation of
*Super Mario 3D Land*, whose names for the game's functions showed the way. Online play uses
[libdatachannel](https://github.com/paullouisageneau/libdatachannel) and libjuice (MPL 2.0), usrsctp (BSD), plog (MIT)
and Mbed TLS (Apache 2.0): the `LICENSE-online-*` files in the packages.

## License

`native/` is GPL-3.0-or-later (`native/LICENSE`); `src/` and `tools/` are GPL-2.0-or-later
(`license.txt`). Dear ImGui and AMD FidelityFX FSR 1 are MIT. *Super Mario 3D Land* belongs to
Nintendo; this project contains none of it and is not affiliated with Nintendo.
