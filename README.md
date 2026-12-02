# :couch_and_lamp: Couch Potato

A couch-friendly home theater PC app for launching apps with a keyboard or controller. Displays horizontal rows for launching apps via scripts

This app was built to mimic the functionality of KDE Plasma Bigscreen, but running as a standalone app instead of as a Desktop Environment. The concept here is simple - give an entry a name, an image, and a script to run when selected. This app does not automatically detect apps installed on your system, so everything needs to be set manually. This was built as a small personal project and was not intended for public release, but here we are - it is not perfect and won't work for everyone, but it gets the job done.

I tried to implement most necessary system settings into the app as to cut down on the amount of time having to revert back to the desktop for minimal changes. Same goes for changes to the app itself, and the changes are automatically reflected in the .config file - so edit however you please

<img width="3840" height="2160" alt="Base" src="https://github.com/user-attachments/assets/8c169104-9212-4785-9139-2d8d770e6eef" />

---

## Features

:large_blue_circle: Horizontal Rows (Favorites, Recent, and your own rows), with names and subtitles
  
:eye: All Apps Page: Displays all apps/scripts

<img width="75%" height="2160" alt="apps" src="https://github.com/user-attachments/assets/89d69cf3-5e02-412b-ba13-233ac53d8719" />

  
:mag: <b> Search: </b> Like the apps page, but with a search function

<img width="75%" height="2160" alt="search" src="https://github.com/user-attachments/assets/5bf7cf07-35cb-42b6-87a0-73bb2041239d" />

  
:arrow_right: <b> Pull Out Menu: </b> Quick Access to Home, Apps, Search, Backup, Update System, Settings, and Power Off / Restart / Sleep

<img width="75%" height="2160" alt="side menu" src="https://github.com/user-attachments/assets/697716cb-d32c-47ba-93b0-f23a2494eb22" />

  
:gear: <b> Settings Page: </b> Audio, Wallpaper, Colors, Weather, Network, Bluetooth, Language, and more

<img width="75%" height="2160" alt="settings" src="https://github.com/user-attachments/assets/c1fb72c4-6cfe-4962-93d7-b3167437ca33" />

:purple_square: <b> Tile Backgrounds: </b> Solid color, Gradient, or Image
  
:paintbrush: <b> Wallpaper: </b> Solid Color, Gradient, Photo (PNG, JPG/JPEG, WEBP), Slideshow (PNG, JPG/JPEG, WEBP, BMP), or Videos (FFmpeg file types)
  
:speaker: Custom Sounds

:alarm_clock: Clock, Date, and Weather
  
:pencil2: <b> Edit Mode: </b> Change Row Order, Tile Order, or Row Names without editing the config file manually

<img width="75%" height="2160" alt="edit" src="https://github.com/user-attachments/assets/9a81e448-9152-4ac6-a5af-51a776ef62a9" />


:keyboard: On-screen Keyboard when using a controller

<img width="75%" height="1556" alt="osc" src="https://github.com/user-attachments/assets/59c1c9aa-6638-4e3e-9f8e-7061ba4a4a02" />


---


## Requirements

- Arch Linux (built and tested on Arch with XFCE on X11)
- Packages: `sdl2`, `sdl2_image`, `sdl2_ttf`, `inih`, `cmake`, `base-devel`
- Optional: `sdl2_mixer` (background music), `ffmpeg` (video wallpaper)

Only tested on one machine so far. Other setups may need changes.


---

## Install

### :red_square: Fedora

Coming Soon

### :green_square: Arch Linux 

#### Method 1:

Download <i> couch-potato-1.1.0-1-x86_64.pkg.tar.zst </i>

Run: 

``` 
sudo pacman -U couch-potato-1.1.0-1-x86_64.pkg.tar.zst
```

#### Method 2:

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

- Controller buttons can be changed in the `[Gamepad]` section of the config file.
- Keyboard shortcuts can be added in `[Hotkeys]`.

---

## Configuration

Your settings file is `~/.config/couch-potato/config.ini`.

- The Settings page and edit mode write their changes into this file, so editing by hand and
  using the app never fight each other.
- The file explains every option in comments, with examples.
- It is never overwritten when you install a new version. New options are added by hand.
- Your own files go in the same folder: `icons/`, `wallpapers/`, `sounds/`, `scripts/`.
- Paths can be written as `~/Pictures/pic.png`, a full path, or a short path next to the file.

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

## Known limitations/Bugs

- New menu labels are not translated yet
- The blur behind the left menu is an approximation
- If OnLaunch=Quit is used, a launch sound is cut short when the launcher closes

---


## License

Flex Launcher is released into the public domain under the Unlicense, and so is Couch Potato.
See the `UNLICENSE` file.

---

## Credits

- Built on the foundation of Flex Launcher: https://github.com/complexlogic/flex-launcher
- Created by Austin Edgerton (with the help of Claude Sonnet 5.5)
- Last updated: 11/13/2026

---
