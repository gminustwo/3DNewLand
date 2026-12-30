# 3DNewLand

[![release](https://img.shields.io/github/v/release/gminustwo/3DNewLand?filter=v%2A&sort=semver&display_name=tag&label=release&color=orange)](https://github.com/gminustwo/3DNewLand/releases/latest)
[![downloads](https://img.shields.io/github/downloads/gminustwo/3DNewLand/total?label=downloads&color=brightgreen)](https://github.com/gminustwo/3DNewLand/releases)
[![Discord](https://img.shields.io/discord/1576040809227227343?label=Discord&logo=discord&logoColor=white&color=5865F2)](https://discord.gg/AxmxK2dmRR)
[![Buy Me a Coffee](https://img.shields.io/badge/Buy%20Me%20a%20Coffee-support-FFDD00?logo=buymeacoffee&logoColor=black)](https://buymeacoffee.com/rengar)

A PC port of ***Super Mario 3D Land*** (Nintendo 3DS), built on a decompilation of the game and made to play on
one screen, without an emulator. The 3DS's top screen fills your display at its shape (16:9, 16:10, 21:9 or 32:9)
and the touch screen is never shown: its menus are drawn over the game and its buttons are on your controller.

The game's code is in [`decomp/`](decomp) as C++, written from the original function by function, and
runs on a native runtime that stands in for the console's hardware. That is the **USA release** (revision 1):
16,778 of its 17,670 functions run from the decompiled source, and the launcher recompiles the rest
from your copy. The **European, Japanese, Korean and
Taiwanese releases** still run recompiled code: all of it is translated from your copy's machine code.
See [The decompilation](#the-decompilation).

**3DNewLand does not include any copyrighted assets.** You need your own copy of the game: a decrypted dump of
*Super Mario 3D Land*, from which the launcher builds the native code once.

## Features

- **Decompiled, not emulated**: the USA release plays from C++ source that anyone can read, in this repository, made into
  code for your computer's own processor. See [The decompilation](#the-decompilation).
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
- **30 FPS as the game runs it, and 60, 90, 120, 144, 165, 240 or your display's own rate** by frame
  interpolation (pictures between the game's frames, one frame behind). Or the game itself draws 60 frames a second
  with AlonBorodAHub's 60 FPS patch (a preview; the Mods tab installs it), its play still at 30.
- **Up to 4K internal resolution** (9x, 2160 lines) and beyond, FSR 1 upscaling, FXAA,
  anisotropic filtering, video presets, a camera zoom (out to 0.70 to see more around Mario,
  or in to 1.50), and the distance fog off if you like.
- **HDR** (HDR10 or scRGB), with highlight and paper-white levels and a reset (the whites go to 2.5 times paper white by default).
- **Texture packs** in Azahar's format. Back and the left stick's click (or T) turn them off and
  on in play, to compare with the game's own; the Controls tab changes the buttons or turns the
  shortcut off.
- **The HUD of *Super Mario 3D World***, if you have that game: its letters, numbers, stars and Mario's and Luigi's faces in
  place of the 3DS's small ones, each part as you like. See [The HUD from Super Mario 3D World](#the-hud-from-super-mario-3d-world).
- Stereoscopic 3D (side by side), V-Sync, an FPS counter.
- **Controller vibration** (the 3DS has none): the controller shakes when the game's camera does
  (a ground pound's landing, Mario hurt, Thwomps, Bowser, explosions), as strongly as it does,
  and when Mario loses a life. On by default, with a strength setting (Controls tab).
- A start screen, a settings menu (F1, or Back + Start on a controller) that says what each setting does,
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
3. Start `3dnewland.exe` (or the AppImage). **Choose the game**: your
   decrypted dump of **Super Mario 3D Land**: a `.3ds`, `.cci`, `.cxi` or `.zcci` file, of one of
   the releases below. The start screen checks it, and **Build the native code** makes the native code (a few minutes, once).
4. Press **Play**. `3dnewland-direct.exe`, beside the program,
   starts the game without the start screen; so does **Skip the start screen** in the settings.

These releases of the game work, each in its own languages (**Language**, on the start screen's settings, the Game tab):

| Release | Revision | Languages | The game's code |
| --- | --- | --- | --- |
| USA (CTR-P-AREE) | 1 | English, French, Spanish | Decompiled |
| Europe (CTR-P-AREP) | 2 | English, French, German, Spanish, Italian, Dutch, Portuguese, Russian | Recompiled |
| Japan (CTR-P-AREJ) | 2 | Japanese | Recompiled |
| Korea (CTR-P-AREK) | the first | Korean | Recompiled |
| Taiwan (CTR-P-AREW) | the first | Traditional Chinese, English | Recompiled |

Other revisions of them (the first USA printing, for example) are not supported: the launcher says so when it builds
the native code. A save works in every release. The native code and save states belong to the release they were made
with: choose another game file, and the launcher asks you to build the native code again.

### On Android

The app is `3dnewland-<version>-android-arm64.apk` on
[Releases](https://github.com/gminustwo/3DNewLand/releases) (the newest release that has it). It
needs Android 10 or newer on a 64-bit phone or handheld with Vulkan 1.1 or newer (1.3 is the
best tested). Play with a controller, or with the touch controls: the 3DS's buttons and circle
pad drawn over the game (Controls tab, on by default; they step aside while a controller is
used). Android's Back button opens the settings. No PC is needed: the app builds the native code itself.

1. Copy your game file to the device, into its Download folder for example.
2. Install the APK (allow your browser to install apps when Android asks) and start it.
3. **Choose the game**: the app copies your game file into its own folder.
4. **Build the native code**: five to six minutes on a Galaxy S23+, longer on slower devices, and once. It needs 1 GB of
   free storage meanwhile. You can use other apps until it is done; a notification shows how far it is, if you allow it. Play.

When a new version needs the native code built again, the app does that by itself.

If a device can't build it, a PC can: there, **Game files**, **Build for Android**, then copy the PC's
`user/nl/recomp-android` folder to the device, and on the app's page **Game files**, **Choose one a PC built...** takes it
(open the folder, then **Use this folder**). Both can also be put in place by hand over USB, after the app's first start:
the game file in `Android/data/io.github.gminustwo.newland/files/user`, and the `recomp-android` folder in the
`user/nl` folder there. The app then finds them by itself.

### On Switch (homebrew)

**Very experimental:** it has been tested only in an emulator. On a real Switch, a player reported crashes at the start,
at the title and in the Mii menu of a new save ([#50](https://github.com/gminustwo/3DNewLand/issues/50)): both causes are
fixed since 0.2.3, but not yet confirmed on a real Switch. It needs a Switch that already runs Atmosphère and the homebrew menu, and a game to start the menu from.

1. Unzip `3dnewland-<version>-switch.zip` to the top of the SD card: it makes `switch/3dnewland/3dnewland.nro`.
2. On a PC, with your game file chosen: **Game files**, **Build for Android** (a few minutes). The Switch runs the same code.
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

## The HUD from Super Mario 3D World

The HUD and the menus can have the pictures of *Super Mario 3D World*, which are made for a TV and stay sharp at 4K, from your
own copy of that game, decrypted. On the start screen, **Game files**, **HUD from Super Mario 3D World** takes:

- **Wii U**: a `.wua` file, a `.7z` or `.zip` with one in it, just as it is, or the extracted folder with `content` in it.
- **Switch** (*Super Mario 3D World + Bowser's Fury*): the folder with its extracted files (with `romfs` in it), or a port's that
  has them.

3DNewLand copies the few files that it needs from there (6 to 9 MB) into `user/nl/3d-world` and never changes your copy. **None of these
pictures are in this repository or in a download.** An archive takes up to a minute, and about 2 GB of the disk meanwhile.

The settings' **HUD** tab then chooses for each part whose it is, at once, 3D Land's or 3D World's (with both versions
added, the Switch's or the Wii U's):

- **Text**: the letters of titles, menus and messages. What 3D World doesn't have, and the buttons, stay the game's own.
- **Numbers, coin and clock**.
- **Star Medals**: 3D World has none, so its Green Stars take their place, dotted while not found yet.
- **Mario's and Luigi's faces**.

With the Switch version added, the settings menu is in that game's lettering too. (The Wii U version's Mario font lacks a third
of the letters, and 3D Land's own has only those that its HUD uses, so without the Switch version the menu keeps its plain letters.)

They go before a texture pack's, which still has everything else. T (or Back and the left stick's click) shows the game's own to compare. On Android
and the Switch, add them on a PC, then copy its `user/nl/3d-world` folder into `user/nl` there.

## Playing together

The menu's **Co-op** tab (F1, or Back + Start). Mario and Luigi play every course together; each has his own power-ups.
Who falls loses a life and floats in a bubble beside the other; who is left far behind, or stays behind when the other
goes down a pipe or through a warp, floats along in one too (out of the pipe, he leaves it by himself). The top of the
screen says when jumping brings him back. Hold L and R together to go into a bubble yourself, for a hard jump or to catch
up; that costs no life. The course starts again only when both are out, and the goal pole that one reaches takes both.
Mario and Luigi each have their own voice. Landing on the other's head bounces you off it, and a power-up one takes is the
other's too unless he already has one; **Bounce off each other** and **Power-ups for both** turn these off. The camera follows both and
widens as they part. With two players the picture is 16:9. In Toad Houses and on the maps, player 1 is alone.

- **On one computer:** turn on **Two players here**. The second player has the second controller. With a single
  controller, the second player has it and the first one plays on the keyboard. It starts with the next course you enter.
- **Online, to host:** choose **Host: a friend joins my game** in the game's menu and give your friend the room code it
  shows. Your game stops for some seconds while it is sent to them (about 20 MB), then you play on from where you were,
  with your friend as player 2.
- **Online, to join:** type the code and choose **Join my friend's game**. Your own game waits: your place in it comes
  back when you leave, and your saves are never touched (your friend's are kept apart, in `user/native-save-online`).
- **Public rooms:** with **In the public list** on, the room you host is listed under **Your name**, and
  anyone can join it without the code. To join one, pick it under **Public rooms**, or choose **Join any public room**.
  The list shows the rooms of your own version of 3DNewLand, with the same game mods.

Both players need the same version of 3DNewLand, the same release of the game (both USA, or both Europe...) and the same
game mods (texture packs don't matter).
The host's computer and the guest's play at the speed of the slower one. Save states wait until the session ends. The
host's cheats and co-op switches count for both, and the camera zoom is 1.00 while you play online. Windows, Linux and macOS play online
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
point and the stick's dead zone (5% by default) are on the settings' Controls tab.

On the 3DS the stocked item and the camera arrows are on the touch screen: here they are
touches 3DNewLand makes for you while a course is on. On a world map, Back shows its touch screen
(the worlds' tabs and their courses) over the game, and Back or B puts it away; there LB and RB
choose the world, the stick or the D-pad moves a ring along the courses, and A takes Mario to
the one it rings. Once Luigi is rescued, Down moves the ring to the round "L" button at the lower
right, and A changes to Luigi (and back to Mario with "M"). On the file select,
Left moves to a file's notebook and A opens it (Copy and Erase); there Left and Right choose and A
picks.

## Settings

The start screen has the game itself: **Play**, **Game files** (the game file, the native code, the build for a Switch or a phone, the HUD from Super Mario 3D World, saves
import, where the saves are kept, the user folder) and **Mods**, and at its top the update when there is one, the project's
Discord (chat and news; bugs still go to GitHub Issues), **Buy Me a Coffee** (support the project), the settings (the gear)
and quit.

The settings (the start screen's gear; F1 or Back + Start in the game) are rows on tabs: up and down choose a row, left and
right change it (hold them for a value), LB and RB (Q and E) change the tab. The card at the right says what the row does; a
value in yellow isn't the default. The mouse and touch work everywhere. The tabs:

- **Game**: volume, with a meter of the sound going out, 3DS mode (from the next start), **Discord Rich Presence** (on: with the Discord
  app open on the same computer, your profile shows the course or world map you're on and your
  Star Medals; not in the Android app); in the game also quick save and load, restart and quit, on the start screen the
  language (the ones your release has) and **Skip the start screen**.
- **Co-op**: two players here or online ([Playing together](#playing-together)).
- **Display**: video presets, fullscreen, widescreen, ultrawide, fill 16:10, 4:3 mode (a quarter
  more of the level above and below), HDR, stereoscopic 3D, FXAA, smooth texture packs,
  brightness, contrast and saturation, the camera's zoom and **Camera keeps to Mario** (the game moves its camera a step
  before him; on, it stays right with him), internal resolution, anisotropic filtering, upscaling,
  frame rate (30, 60, 90, 120, 144, 165, 240 or your display's), V-Sync, the FPS counter, the menu's size; for slower
  computers, power-saving waits, drawing only the 3DS's view, the texture packs' size and the
  graphics API (Vulkan or OpenGL).
- **HUD**: the HUD in courses shown or hidden; where its pieces go, on a small picture of the
  view: the coins, the stored item, the time, the course's number, the Star Medals and the lives,
  each in a corner, in the middle of the top or bottom edge, or hidden (pieces in one place stack
  from the edge); how large they are, from half to one and a half times the game's (**HUD size**); the HUD within the
  middle 16:9 on ultrawide screens; the size of the
  touch-screen menus drawn over the game and how much the game behind them is darkened; and what comes
  [from Super Mario 3D World](#the-hud-from-super-mario-3d-world). The
  item, the course, the medals and the lives are the touch screen's, drawn on the one screen by
  the game itself.
- **Cheats**: Invincible (enemies and spikes don't hurt Mario; a pit, lava or poison still costs
  a life), Infinite lives (no life is lost) and Stop the timer (a course's timer stays at its
  full time and never runs down).
- **Textures**: texture packs (in `user/mods/textures/`, each in its own folder; the first
  listed wins) and the dumping of the game's textures.
- **Controls** (on Android also the touch buttons' look, dark or white), **Mods** and **Report** (your session logs, and the bug report form). Mods lists
  the game mods (in `user/mods/game/`) and installs AlonBorodAHub's 60 FPS patch as one (made for the USA release, and
  offered with it only): it
  downloads the patch (3 KB) from its author's GitHub, checks it, and makes the executable
  header it needs from your game file. Turn the mod off in the list for the game's own 30.

## Saves

Saves are in `user/native-save/3dnewland/savedata/GameData.bin` (the game's own file: its three files
and its settings). Up to 0.2.1 they were in `user/native-save/savedata`, which the other 3DS ports use too when they
are in the same folder; they are copied to the new place on the first start, and the old copy stays. **Import saves...** (Game files) brings them from a 3DS backup
(Checkpoint, JKSM) or a 3DS emulator's folder (Azahar, Citra, Lime3DS); the saves it replaces
go to `user/nl/save-backups/` first.

**On several computers:** **Where the saves are kept** (Game files; not in the Android app) keeps the saves in a folder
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
- The save import is built in (from msr2ds) but has not been tried with this game yet. Game
  mods (files in place of the game's, in `user/mods/game/<mod>/romfs/`) and texture packs (the
  Textures tab dumps the game's textures with Azahar's names, and loads packs made from them)
  work.
- The decompiled code (USA release) is new. Its functions were checked against the game's own, but not every course has been
  played to its end with it. If something behaves differently than on a 3DS, a report with the log helps.
- The European, Japanese, Korean and Taiwanese releases are new here, and have been played far less than the USA one. In
  a bug report, say which one you play (the log names it too).

## If your antivirus stops it

Windows Defender has removed `3dnewland.exe` on a player's PC as a "Trojan"
([#64](https://github.com/gminustwo/3DNewLand/issues/64)). It is a false alarm: the program is not signed, few PCs have
seen it, and its launcher downloads build tools and builds the game's code on your PC, which scanners are wary of.
Before you let it through:

- Download it only from this repository's [Releases](https://github.com/gminustwo/3DNewLand/releases) page.
- Compare the file: the page shows each file's SHA-256, and `Get-FileHash <the zip>` in PowerShell shows yours. If they
  differ, delete it.
- If they are the same, open **Windows Security > Virus & threat protection > Protection history**, choose the entry,
  then **Actions > Restore**. There is no need to turn your antivirus off.
- Tell us what it was called there and in which version ([Issues](https://github.com/gminustwo/3DNewLand/issues/new/choose)).

## Reporting a problem

Open an issue on the [Issues](https://github.com/gminustwo/3DNewLand/issues/new/choose) page
and pick **Bug report**: the form asks for what helps.
Please check the open issues first, and report one problem per issue. The Report tab of the
settings lists your session logs by date and time and opens the form. What to have at hand:

- **3DNewLand's version**: at the bottom right of the start screen and on the log's first
  line, e.g. "3DNewLand 0.1.0". Newer versions may already fix it: the start screen offers
  updates.
- **What happened and where**: the world and course (or menu, cutscene, the launcher) and
  the moment, whether it happens every time, and how to get there.
- **The session log (required)**: a bug report needs the log of the play session where the
  problem happened. Every start writes a new one, named by the date and time it started
  (`3dnewland_2026-12-05_09-43-50.log`), and the newest 10 are kept, so a later start never
  overwrites it: if you started the game again afterwards, pick the right one by its date
  and time, and drag it into the issue. It's in the `logs` folder of your user folder
  (Game files, **User folder** opens it):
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

## The decompilation

[`decomp/`](decomp) holds the source of *Super Mario 3D Land* (USA, revision 1) as C++: every one of its 17,670 functions is
written, with classes, names and comments, sorted by what it belongs to (`Player`, `Enemy`, `MapObj`, `Library`...). It
isn't a matching decompilation, one that compiles to the game's exact bytes. Instead, each function was run next to
the game's own on the same memory, about fifty times, and everything that the two do was compared.
[decomp/README.md](decomp/README.md) has the results and says how to work on it.

- **The port runs 16,778 of the functions from this source.** The launcher recompiles the other 892 from your copy: those
  whose check had no clear result or didn't reach all of the function, and those that the port can't run from here yet (one
  that uses a variable whose place in the game isn't known, for example).
- **The other releases** differ from the USA one in their code, so all of theirs is recompiled for now.
- **None of the game's assets are in it**: no levels, models, textures, sounds or messages. They come from your own copy when you play.
- Many of its names come from [RedPepper](https://github.com/3dsdecomp/redpepper), the matching decompilation by 3dsdecomp
  ([Credits](#credits)).

## How it works

`decomp/` is the game's code as C++: `tools/nl/decomp.py` compiles it for the 3DS's processor
when the program is built, into `decomp.bin`. On the player's computer, `tools/nl/recomp/` translates that and what
it lacks of the game's ARM code (its `code.bin`, from your dump) into code for the computer's own processor,
built into a library the program loads. A decompiled function calls the others at their addresses in the
game and keeps its variables where the game has them, so mods, cheats, save states and the port's
changes work with either kind. `native/` runs it: the 3DS's operating system
services, the graphics chip (PICA200) on Vulkan or OpenGL, the DSP's audio, the touch screen
and buttons, all in the program, with no 3DS system files. The touch screen's draws are
recorded and drawn again over the top screen when they hold a menu, and the game's frames are
blended for the faster frame rates.

## Build

No dump is needed to build: the program holds none of the game's data. It needs CMake, Ninja,
GCC or Clang, SDL2, the Vulkan headers and loader, glslc (or glslangValidator), zstd, and
libpng with zlib. The version is `NL_NATIVE_VERSION` in `native/CMakeLists.txt`.

**The decompiled code.** The build turns [`decomp/`](decomp) into `tools/nl/recomp/decomp.bin`, which needs
Python 3 and a recent clang with the ARM target (23 works). Without them it says so, and all of the game's
code is recompiled from the dump. CMake's `NL_DECOMP=ON` makes that an error, and `NL_DECOMP=OFF` leaves the decompiled code out.
`decomp.bin` is the same for every system: made on one computer, it can be copied to another together with `decomp.bin.sum`.
All packages of a release need the same one: online play checks that both players run the same code.

### Windows (MSYS2 UCRT64)

```sh
pacman -S --needed mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,SDL2,zstd,libpng,vulkan-headers,vulkan-loader,shaderc}
bash tools/build_netdeps.sh build/netdeps-win   # online play's libraries, once (without them it is left out)
cmake -S native -B build -G Ninja -DNL_NETDEPS=build/netdeps-win && cmake --build build -j 8
build/3dnewland.exe                      # from the UCRT64 shell; its user folder is build/user
python tools/package/windows.py build    # -> dist/3dnewland-<version>-windows-x64.zip
```

### Linux and the Steam Deck AppImage

The AppImage needs glibc 2.35 or newer (Ubuntu 22.04, Linux Mint 21, Debian 12, SteamOS 3...) when it is built on a system
that old: `tools/package/linux/Containerfile` is one (Ubuntu 22.04, for podman or Docker), with everything the build needs.
Set `LDFLAGS="-static-libstdc++ -static-libgcc"` there, so that the program brings its own C++ library.

```sh
sudo apt install cmake ninja-build g++ libsdl2-dev libvulkan-dev glslc libzstd-dev libpng-dev
cmake -S native -B build -G Ninja && cmake --build build
LINUXDEPLOY=<linuxdeploy AppImage> bash tools/package/appimage.sh build   # -> dist/3dnewland-<version>-x86_64.AppImage
```

### Android

The Android SDK with NDK 27.3.13750724, and JDK 17 or newer:

```sh
ANDROID_NDK=<the NDK> tools/package/android_tools.sh build/android-tools
cd native/android
./gradlew assembleRelease -Pnl.tools=../../build/android-tools -Pnl.sdl2=<SDL 2 source> -Pnl.zstd=<zstd source> -Pnl.png=<libpng source>
```

The first line makes the build tools that the app brings to build the native code on the device: Zig, Python and Capstone
(downloaded, pinned by their SHA-256) with the recompiler. It needs `tools/nl/recomp/decomp.bin`, which the PC version's
build makes. Without `-Pnl.tools` the app takes only native code that a PC built.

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
`<user>/nl/recomp/`. It is code translated from the game: keep it for your own use. Without
`decomp.bin` beside the script, or for another release of the game, all of it comes from the dump.

## Credits

The real names of the game's functions and classes in `decomp/` come from
[RedPepper](https://github.com/3dsdecomp/redpepper), a matching decompilation of *Super Mario 3D Land* by 3dsdecomp and
contributors (GPL-3.0).

3DNewLand is built on [msr2ds](https://github.com/gminustwo/msr2ds), the native
*Metroid: Samus Returns* port: its recompiler, 3DS runtime, renderer, launcher and menus.
The 60 FPS patch the MODS tab installs is
AlonBorodAHub's ([mario-3d-land-60fps](https://github.com/AlonBorodAHub/mario-3d-land-60fps));
it is downloaded from its author's GitHub and is not part of 3DNewLand.

Two players was made with RedPepper's help, too: its names showed the way. Online play uses
[libdatachannel](https://github.com/paullouisageneau/libdatachannel) and libjuice (MPL 2.0), usrsctp (BSD), plog (MIT)
and Mbed TLS (Apache 2.0): the `LICENSE-online-*` files in the packages.

The Android app brings [Zig](https://ziglang.org) (MIT) with LLVM (Apache 2.0 with LLVM exceptions),
[Python](https://www.python.org) (PSF license) and [Capstone](https://www.capstone-engine.org) (BSD) to build the native
code: their licenses are in the APK's `assets/licenses`.

## License

`native/` is GPL-3.0-or-later (`native/LICENSE`); `src/` and `tools/` are GPL-2.0-or-later
(`license.txt`). Dear ImGui and AMD FidelityFX FSR 1 are MIT. RedPepper's names in `decomp/config/` are GPL-3.0. These
licenses cover the port, not the game's code: neither the decompiled source in `decomp/` nor what is compiled from it, which a
build and the downloads contain (`decomp.bin`). *Super Mario 3D Land* belongs to Nintendo. This project includes no
assets of the game and is not affiliated with Nintendo.
