# Winged Breakfast

A screensaver of chrome toasters with feathered wings, and slices of toast, gliding across a black screen. It runs in a browser, as a Windows screensaver, on Linux, on Android TV, and on Roku.

![Breakfast on the wing](docs/screensaver.jpg)

The wings beat through eight frames, lined up so the body stays still while the wings move:

![The eight wingbeat frames](docs/wingbeat.jpg)

## Versions

| Platform | Files | Settings |
| --- | --- | --- |
| Browser | `index.html` (needs the `sprites` folder beside it) | none |
| Windows | `WingedBreakfast.scr`, built from `WingedBreakfast.cs` | dialog with three sliders |
| Linux | `linux/winged-breakfast`, built from `linux/winged-breakfast.c` | settings screen with three sliders |
| Android TV | `android-tv/WingedBreakfast-tv.apk` | settings app with three sliders |
| Roku | `roku/WingedBreakfast-roku.zip` | settings screen with three sliders |

Each version with settings has the same three sliders: speed, number of toasters, and number of slices of toast.

## Browser

Open `index.html`. Press F or double-click for full screen, Esc to leave.

## Windows

Right-click `WingedBreakfast.scr` and choose Install, then use the Settings button in Screen Saver Settings for the sliders.

To rebuild it (uses the C# compiler that ships with the .NET Framework, no other tools):

```powershell
.\Build-WingedBreakfast.ps1            # build
.\Build-WingedBreakfast.ps1 -Test      # build, then run in a window (Esc closes)
.\Build-WingedBreakfast.ps1 -Install   # build, then open Screen Saver Settings with it selected
```

The sprites are embedded, so the `.scr` is a single file. Settings are stored under `HKCU\Software\WingedBreakfastScreensaver`.

## Linux

`linux/winged-breakfast` is a ready-built program for 64-bit x86 Linux. The artwork is inside it, so it is a single file. It needs SDL2, which most desktops already have (the package is `libsdl2-2.0-0` on Debian and Ubuntu, `SDL2` on Fedora, `sdl2` on Arch), and glibc 2.34 or newer (Ubuntu 22.04, Debian 12, Fedora 35 and later).

```
chmod +x winged-breakfast
./winged-breakfast              # full screen on every monitor; any key or mouse movement exits
./winged-breakfast --window     # in a resizable window (Esc closes)
./winged-breakfast --settings   # the sliders
```

![Linux settings screen](docs/linux-settings.jpg)

Settings are stored in `~/.config/winged-breakfast/settings.conf`. `--speed`, `--toasters` and `--toast` override them for one run.

Linux has no single screensaver system, so how it starts when the computer is idle depends on the desktop:

- **XScreenSaver**: copy the program somewhere on your `PATH`, then add this line to the `programs:` list in `~/.xscreensaver`:

  ```
  "Winged Breakfast"  winged-breakfast --root  \n\
  ```

  It draws into the window XScreenSaver names in `XSCREENSAVER_WINDOW`, or one given with `--window-id`.
- **Anything else**: have your idle tool run `winged-breakfast` (for example `xautolock`, or `swayidle` on Sway). GNOME and KDE do not offer a way to plug in a screensaver, so there it can only be started by hand or by such a tool.

To rebuild (needs gcc, make and the SDL2 development package, `libsdl2-dev` on Debian and Ubuntu):

```
cd linux
make            # build
make install    # copy to ~/.local/bin and add menu entries
```

## Android TV

Sideload `android-tv/WingedBreakfast-tv.apk`. The sliders are in the Winged Breakfast app on the TV home screen.

Many Android TV and Google TV versions do not list third-party screensavers in their settings menu. In that case select it over adb:

```
adb shell settings put secure screensaver_components com.wingedbreakfast.screensaver/.ToasterDream
adb shell settings put secure screensaver_enabled 1
```

To rebuild (needs the Android SDK and Android Studio's bundled Java; no Gradle):

```powershell
.\android-tv\Build-AndroidTv.ps1            # build
.\android-tv\Build-AndroidTv.ps1 -Install   # build, install over adb, select as the screensaver
```

The APK is signed with the Android debug key, which is fine for your own TV.

## Roku

1. Turn on developer mode on the Roku: press Home three times, Up twice, then Right, Left, Right, Left, Right.
2. Browse to `http://<the Roku's IP address>`, sign in as `rokudev`, and upload `roku/WingedBreakfast-roku.zip`.
3. On the Roku, go to Settings > Theme > Screensavers, choose "Winged Breakfast (dev)", and select "Set as screensaver".

![Roku settings screen](docs/roku-settings.jpg)

To rebuild the package (needs Python with Pillow):

```
python roku/make_roku.py
```

The package has no channel entry point on purpose. With one, the Roku it was tested on did not list it as a screensaver.

## Artwork

The toaster and toast artwork is AI-generated and lives in `sprites/` as cut-out images with transparent backgrounds: eight wingbeat frames (`flap_01` to `flap_08`) and five slices of toast. Every version reads from that folder.
