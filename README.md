# Couch Potato

A couch-friendly home theater PC app for launching apps with a keyboard or controller.

Rows of apps you scroll through, a clock and button bar along the top, a menu that slides in
from the left, a wallpaper behind it all, and a Settings page so you rarely need to edit files.

---

## License

Flex Launcher is released into the public domain under the Unlicense, and so is Couch Potato.
See the `UNLICENSE` file.

---

## Features

- Rows of apps (Favorites, Recent, and your own rows), with names and small subtitles
- Apps page and Search, each with a sort option
- Left menu: Home, Apps, Search, Backup, Update System, Settings, and Power Off / Restart / Sleep
  (power buttons ask "Are you sure?" first)
- Settings page: audio, wallpaper, colors, weather, network, Bluetooth, language, and more
- Tile backgrounds: a solid color, a gradient, or an image, for all apps or one app
- Wallpaper: picture, solid color, gradient, slideshow, or video
- Drop shadows (icons, text, settings, menu buttons), each one adjustable
- Sounds for select, back, errors, and the left menu, plus an optional sound for starting an app
- Clock, date, and weather at the top
- Edit mode to reorder and rename rows and apps
- On-screen keyboard for controllers

---

## Requirements

- Arch Linux (built and tested on Arch with XFCE on X11)
- Packages: `sdl2`, `sdl2_image`, `sdl2_ttf`, `inih`, `cmake`, `base-devel`
- Optional: `sdl2_mixer` (background music), `ffmpeg` (video wallpaper)

Only tested on one machine so far. Other setups may need changes.

---

## Install

From the top of the source folder:

    ./install-arch.sh

This builds an Arch package and installs it (it asks for your password).
To remove it: `sudo pacman -R couch-potato`

Your settings are kept between installs.

To build without installing:

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
    cmake --build build
    cd build && ./couch-potato --windowed 1280x720 --debug

---

## Controls

| Action              | Keyboard      | Controller    |
|---------------------|---------------|---------------|
| Move                | Arrow keys    | D-pad         |
| Select              | Enter         | A             |
| Back / close        | Esc           | B             |
| Open the left menu  | Left          | Left          |

Controller buttons can be changed in the `[Gamepad]` section of the config file.
Keyboard shortcuts can be added in `[Hotkeys]`.

---

## Configuration

Your settings file is `~/.config/couch-potato/config.ini`.

- The Settings page and edit mode write their changes into this file, so editing by hand and
  using the app never fight each other.
- The file explains every option in comments, with examples.
- It is never overwritten when you install a new version. New options are added by hand.
- Your own files go in the same folder: `icons/`, `wallpapers/`, `sounds/`, `scripts/`.
- Paths can be written as `~/Pictures/pic.png`, a full path, or a short path next to the file.

### Example: one app with a gradient background

    [Tiles]
    BackgroundType=Color

    [Gaming]
    Entry1=Steam;steam.png;steam -bigpicture
    Entry1.BackgroundType=Gradient
    Entry1.GradientColor1=#5A8DEE
    Entry1.GradientColor2=#1B2838
    Entry1.GradientDirection=Vertical

Other apps keep the solid color. Use `Entry1.BackgroundImage=~/Pictures/tile.png` for a picture.

### Example: a sound when an app starts

    [Sound]
    LaunchFile=~/sounds/launch.wav

There is no standard sound for this one, so it stays silent until you give it a file.

---

## Your own scripts (Backup and Update buttons)

The left menu can show **Backup** (Docker, System) and **Update System** buttons. A button only
appears if its line is set in the config file:

    [SideMenu]
    BackupDocker=~/.config/couch-potato/scripts/backup-docker.sh
    BackupSystem=~/.config/couch-potato/scripts/backup-system.sh
    UpdateSystem=~/.config/couch-potato/scripts/update-system.sh

- Make each script runnable: `chmod +x script.sh`
- Scripts run without a terminal, so a script that uses `sudo` needs a password-free (NOPASSWD)
  entry for that script in `/etc/sudoers.d/` (create it with `sudo visudo -f /etc/sudoers.d/name`).
- If a button does nothing, check the log: `~/.cache/couch-potato-scripts.log`

---

## Known limitations

- Tested only on Arch with XFCE on X11
- New menu labels are not translated yet
- The blur behind the left menu is an approximation
- If OnLaunch=Quit is used, a launch sound is cut short when the launcher closes

---

## Building from source and history

The source is C with SDL2 and CMake. Each feature was added as a numbered milestone
(M83, M99, M103...), so the git history follows the same steps.

---

## Credits

- Built on the foundation of Flex Launcher: https://github.com/complexlogic/flex-launcher
- Created by Austin Edgerton (with the help of Claude Sonnet 5.5)
- Last updated: 11/13/2026

---
