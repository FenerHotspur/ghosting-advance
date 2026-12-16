# GHOSTING

![icon](assets/icon.png)

A tiny black-and-white, Game Boy-style platformer where the screen's flaw is the game.

The original Game Boy LCD smeared: everything that moved left a faint trail behind it.
In GHOSTING that trail is **solid**. You are the last pixel left on a forgotten handheld,
and the only way out of each screen is to climb your own afterimage.

- Every pixel you leave becomes a trail. After a moment it hardens and you can stand on it.
- Fresh trails are soft, old trails fade. Run and your trail is weak and short-lived.
- Nothing forms inside static.
- Other things on screen leave trails too. Their trails are bridges, walls and ceilings;
  the creatures themselves are deadly.
- **Every death leaves an echo.** The path of your failed attempt stays on screen as a
  one-way platform: land on it, walk up it, jump from it. Echoes even form inside static.
  Hold down to fall through one. Die again and the echo grows.
- As the battery dies, trails linger, and your mistakes stay on screen.
- Finish a room leaving as little trail as possible for three stars.
- Build your own rooms in the editor and share them as a short code (`GH-1...`).

160x144 pixels, 4 shades, 14 rooms, one mechanic. Written in plain C with no libraries;
the same game code runs on Windows, in the browser and on Android.

## Play

Download from the Releases page:

- `Ghosting-Setup-2.0.1.exe` - installer (no admin rights needed)
- `Ghosting-2.0.1-windows.zip` - portable, unzip and run `ghosting.exe`
- `Ghosting-2.0.1.apk` - Android, with on-screen handheld controls (allow "install unknown apps" when asked)
- `ghosting-web.html` - plays in any browser, desktop or phone, no install (also on itch.io)

Windows may show a SmartScreen warning because the files are not code-signed.

| Key | Action |
| --- | --- |
| Arrows / A D | Move |
| Z / Space / Up | Jump (hold for higher) |
| Down | Fall through an echo |
| X / Shift | Run |
| R | Restart room (clears echoes) |
| G | Palette: black & white / original Game Boy green / soft green |
| L | English / Turkce |
| M | Sound: music + effects / effects only / off |
| F11 | Fullscreen |
| Esc | Back to title / quit |

Gamepad (Xbox or any XInput controller, plug in any time):

| Button | Action |
| --- | --- |
| D-pad / left stick | Move (up jumps, down drops) |
| A | Jump |
| B / X / right trigger | Run |
| Y | Retry room |
| Start | Start |
| Back / View | Back to title |
| LB | Palette |
| RB | Sound |

PlayStation and other controllers work through Steam Input or DS4Windows.

On phones (Android app and web version) the screen shows a handheld with a D-pad, A, B,
SELECT and START. D-pad up also jumps, down drops through echoes. SELECT restarts the room,
START goes to the menu, and the Android back button leaves a room. The small buttons under
the screen switch palette, sound and language.

## Room editor

Pick **Room editor** on the title screen. Move the cursor with the arrows / D-pad,
**B** picks a tile (wall, spikes, static, start, exit, walker, flyers), **A** paints
(tap a creature again to turn it around). **R / SELECT** test-plays the room.
**START** opens the menu: test, share code, enter code, battery, clear, exit.

Sharing copies the code to the clipboard on Windows and opens the share sheet on Android.
Entering a code reads the clipboard on Windows and opens a paste box on phones and in
the browser. A code also works when it is pasted inside a longer message.

## Build

On Linux (Debian/Ubuntu):

    sudo apt install gcc gcc-mingw-w64-x86-64 nsis zip
    ./build.sh

`build.sh` also builds the web version and, if `GHOSTING_KEYPASS` is set, the Android APK
(see `android/build_apk.sh`; the signing key is kept outside the repository).

`build.sh` first replays an input script for every room (`tests/solutions.txt`) to prove
each one can be finished with the intended number of deaths, checks every room code,
then builds `dist/ghosting.exe`, the zip and the installer.

Source layout:

| File | What it is |
| --- | --- |
| `src/game.c` | rooms, physics, trails, echoes, stars, editor, room codes, drawing |
| `src/levels.h` | the 14 rooms, their hints and three-star targets |
| `src/audio.c` | the chiptune synth and sound effects |
| `src/plat_win32.c` | Windows window, keyboard, XInput, audio, save file, clipboard |
| `src/plat_wasm.c` + `web/shell.html` | browser / Android version with touch controls |
| `android/` | the Android app that hosts the web version |
| `src/plat_test.c` | headless test harness |

## Turkce

Orijinal Game Boy ekraninda hareket eden her sey arkasinda soluk bir iz birakirdi.
GHOSTING'de o iz **katidir**. Unutulmus bir el konsolunun ekraninda kalan son pikselsin;
her ekrandan cikmanin tek yolu kendi izine tirmanmak.

## License

MIT
