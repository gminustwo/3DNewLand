3DNewLand - Super Mario 3D Land on PC, built on a decompilation
===============================================================

A PC port of Super Mario 3D Land, built on a decompilation of the game: its code, written
again as C++ function by function. The USA release runs from that source, but for a few
functions that are recompiled from your own copy of the game. The European, Japanese, Korean
and Taiwanese releases still run recompiled code: all of theirs is translated from your copy.
The source is at https://github.com/gminustwo/3DNewLand (decomp/).

A small 3DS runtime of its own stands in for the console: no emulator is involved. This
program includes no copyrighted assets: you need your own copy of the game. It runs on one
screen: the 3DS's top screen fills yours, and the touch screen's menus are drawn over it.

You need
--------
- A decrypted dump of Super Mario 3D Land: the USA release, revision 1; the European or the
  Japanese one, revision 2; or the Korean or the Taiwanese one. A .3ds, .cci or .cxi file, or
  one compressed by Azahar (.zcci, .zcxi), which is read as it is.
- A graphics card with Vulkan or OpenGL 3.3.
- About 1 GB of free space and an internet connection for the first build (it downloads
  the build tools: Zig, capstone and, on Windows, Python; about 105 MB).

First start
-----------
1. Windows: unpack the zip anywhere you can write to and start 3dnewland.exe.
   Linux / Steam Deck: make the AppImage executable and start it.
   macOS (Apple Silicon, macOS 13 or newer): unzip it and open 3dnewland.app. It is not
   notarized: the first time, choose "Open Anyway" in System Settings, Privacy & Security.
2. "Choose the game": your dump. (Its path can be typed too, on the page Game files.)
3. "Build the native code": the decompiled code and what comes from your copy, made into
   code for your computer. This takes a few minutes the first time, then it is done.
4. Play.

The gear at the top of the start screen opens the settings; F1, or Back + Start on a
controller, opens them in the game. The start screen comes back when the game closes.

3dnewland-direct.exe, beside 3dnewland.exe, starts the game straight away, without the
launcher: use it for a desktop shortcut, Steam or a frontend. When the game cannot start yet
(no game file, or the native code needs building), it opens the launcher. On Linux the
launcher makes 3dnewland-direct.sh beside the AppImage once the native code is built.

Android
-------
The Android app (3dnewland-<version>-android-arm64.apk: Android 10 or newer, a 64-bit
phone or handheld with Vulkan 1.1 or newer; a controller, or the touch controls drawn over the
game, on by default) needs no PC: it builds the native code itself.
1. Copy your game file to the device, into its Download folder for example.
2. Install the APK and start it. "Choose the game" takes the game file.
3. "Build the native code": some minutes, once. You can use other apps meanwhile. Play.
If a device can't build it, this PC version can: Game files, "Build for Android". Copy the
user/nl/recomp-android folder to the device; the app's page Game files takes it ("Choose
one a PC built...": open the folder, then "Use this folder").

Updates
-------
When a new version is out, a button at the top of the start screen says so. "Update now"
downloads it and replaces this program's files where they are (the same folder or the same
AppImage), then starts the new version. Your saves, settings and mods are kept, and so is the
native code, unless the new version needs it built again: then it does that by itself from
your game file, once. "What's new" opens the release's page.

Your files
----------
Everything goes in the user folder (Game files, "User folder" opens it): user\ beside
3dnewland.exe, user/ beside the AppImage on Linux, ~/Library/Application Support/3dnewland
on a Mac (or a user folder you make beside 3dnewland.app). It holds your saves
(native-save/3dnewland/savedata/GameData.bin), settings, logs, save states, the native code and its
build tools. To bring saves from a 3DS or an emulator, use "Import saves..." and choose the
folder they are in (a Checkpoint or JKSM backup, or the emulator's folder); your current
saves are kept in nl/save-backups.
To go on from the same saves on several computers, choose a folder for them on each one (Game
files, "Where the saves are kept"): one that Dropbox, Google Drive, OneDrive or Syncthing keeps the same on all of them. Quit
the game and let it finish syncing before you play on another computer.

Controls
--------
Controller (by button position, as on the 3DS):
  Move: left stick or D-pad     Jump: A or B          Run, throw: hold X or Y
  Crouch, ground pound: LB, RB, LT or RT              Turn the camera: right stick
  Use the stocked item: Back    Pause: Start          Settings: Back + Start
  Save state: Back + RB         Load state: Back + LB     Fast-forward: hold the right stick's click
  Texture packs off and on: Back + the left stick's click (another button or off: the menu's CONTROLS tab)
Keyboard (change them in the menu's CONTROLS tab):
  Move WASD or the arrows       Jump Space or F       Run V or R
  Crouch Q, E, Left Shift or C  Camera 2 / 3, or drag with the right mouse button
  Stocked item Backspace
  Pause Tab                     Settings F1           Save state F5, load state F8
  Fast-forward: hold G
  Fullscreen F11
The picture fills 16:10, 21:9 and 32:9 screens with more of the level; the HUD keeps its
shape in the corners.

Two players
-----------
Mario and Luigi can play the courses together. It is all on the menu's CO-OP tab.
  On one computer: turn on "Two players here". The second player has the second controller;
  with one controller, the second player has it and the first one the keyboard. It starts
  with the next course you enter.
  Online (Windows, Linux and macOS): open the tab in the game. "Host: a friend joins my game"
  shows a room code; your friend types it on the same tab and chooses "Join my friend's
  game". "Show my room in the public list" lets anyone join, and "Join any public room" finds
  such a room. Both need the same version of 3DNewLand, the same release of the game and the
  same mods.
Who falls, or is left behind, floats in a bubble beside the other: jump to come back.

Licenses
--------
3DNewLand is free software under the GNU GPL version 3 or later (LICENSE-GPL-3.0.txt). The
parts from the emulator-based Samus Returns port it grew from are GPL 2.0 or later
(LICENSE-GPL-2.0.txt). zstd, which reads compressed game files, is BSD (LICENSE-zstd.txt).
shaderc, which compiles the game's vertex shaders for the graphics card, is Apache 2.0 (in
the Windows zip: LICENSE-shaderc.txt). Dear ImGui and AMD FidelityFX FSR 1 are MIT. The
menu's plain letters are Inter, under the SIL Open Font License (LICENSE-Inter-OFL.txt). The
system archives in sysdata/ (the Mii data, the bad word list, the font) are free
replacements, described in sysdata/README.md; the font's license is
sysdata/OFL-Montserrat.txt. The Linux AppImage also holds MHGU Recomp's second display code
(MIT, LICENSE-MHGU-Recomp.txt). Online play uses libdatachannel and libjuice (MPL 2.0),
usrsctp (BSD), plog (MIT) and Mbed TLS (Apache 2.0): the LICENSE-online files, which also
say where their sources are.
The game's code is not covered by these licenses: neither the decompiled source in the project's
repository nor what is compiled from it here (recomp/tools/nl/recomp/decomp.bin). Super Mario
3D Land belongs to Nintendo. This program contains none of its assets and needs your own copy.
