# :couch_and_lamp: Couch Potato

A couch-friendly home theater PC app for launching apps with a keyboard or controller. Displays horizontal rows for launching apps via scripts

This app was built to mimic the functionality of KDE Plasma Bigscreen, but running as a standalone app instead of as a Desktop Environment. The concept here is simple - give an entry a name, an image, and a script to run when selected. This app does not automatically detect apps installed on your system, so everything needs to be set manually. This was built as a small personal project and was not intended for public release, but here we are - it is not perfect and won't work for everyone, but it gets the job done.

I tried to implement most necessary system settings into the app as to cut down on the amount of time having to revert back to the desktop for minimal changes. Same goes for changes to the app itself, and the changes are automatically reflected in the .config file - so edit however you please


<img width="3372" height="1893" alt="Screenshot_2026-12-01_20-15-21" src="https://github.com/user-attachments/assets/18e5c652-807e-4f0d-9870-4068d7331861" />



---

## Features

:star: <b> Top Picks for You: </b> A row at the very top with big artwork for whatever you highlight. It fills itself with:

- New uploads from the YouTube channels you subscribe to, plus a few general recommendations
- Movies and shows you are in the middle of on Jellyfin, plus newly added episodes
- Jellyfin items play in Kodi, YouTube videos open in a full screen YouTube TV window (see [Top Picks for You](#top-picks-for-you))

<!-- Add a Top Picks screenshot here, like the ones below -->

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

:capital_abcd: Adjustable text sizes for row names, app names and subtitles
  
:pencil2: <b> Edit Mode: </b> Change Row Order, Tile Order, or Row Names without editing the config file manually

<img width="75%" height="2160" alt="edit" src="https://github.com/user-attachments/assets/9a81e448-9152-4ac6-a5af-51a776ef62a9" />


:keyboard: On-screen Keyboard when using a controller

<img width="75%" height="1556" alt="osc" src="https://github.com/user-attachments/assets/59c1c9aa-6638-4e3e-9f8e-7061ba4a4a02" />


---


## Requirements

- Arch Linux (built and tested on Arch with XFCE on X11)
- Packages: `sdl2`, `sdl2_image`, `sdl2_ttf`, `inih`, `cmake`, `base-devel`
- Optional: `sdl2_mixer` (background music), `ffmpeg` (video wallpaper)
- Optional, for the Top Picks row (only needed for the parts you use):
  - `python` (runs the helper that fetches the picks)
  - `yt-dlp` (YouTube picks)
  - `chromium` (the full screen YouTube TV window) and `wmctrl` (replaces a YouTube TV window that is already open)
  - `kodi` with the Jellyfin add-on (plays Jellyfin picks). The Flatpak version works too.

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
- It is never overwritten when you install a new version. New options are added by hand: copy the lines you want
  from the commented template in the source folder (`config/rows-test.ini.in`) into your own `config.ini`.
- Your own files go in the same folder: `icons/`, `wallpapers/`, `sounds/`, `scripts/`.
- Paths can be written as `~/Pictures/pic.png`, a full path, or a short path next to the file.

### Text sizes

Every size is a percentage of the standard size (100 is unchanged, 130 is 30% bigger). Bigger text also pushes the tiles
and the next row down a little so nothing overlaps.

| Section     | Key                | What it changes                                  |
|-------------|--------------------|--------------------------------------------------|
| `[Rows]`    | `RowTitleSize`     | The row names ("Recent", "Gaming"...)            |
| `[Tiles]`   | `NameSize`         | The app names under the tiles                    |
| `[Tiles]`   | `SubtitleSize`     | The small text under the names                   |
| `[TopPicks]`| `TileNameSize`     | Names under the Top Picks tiles (-1: same as `[Tiles]`) |
| `[TopPicks]`| `TileSubtitleSize` | Small text under those names (-1: same as `[Tiles]`)    |

---

## Top Picks for You

A row at the very top of the home screen (above Recent and Favorites) that suggests things to watch. It is off until you
turn it on. Highlight a pick and big artwork for it appears behind the top of the screen, fading into your wallpaper.
Highlight anything else and the wallpaper looks as usual.

### How it works

Couch Potato itself never talks to the internet. A small helper program, `couch-potato-picks`, runs when the launcher
starts and again every `RefreshMinutes`. It writes the picks to `~/.cache/couch-potato/picks/`, and the launcher shows them.
Whatever it found last time is shown straight away while it looks for new ones. It also refreshes after you close Kodi,
so the "in progress" items stay current. The pencil (edit) button leaves this row alone.

### Turn it on

Add this to `~/.config/couch-potato/config.ini`:

    [TopPicks]
    Enabled=true

Then add the part for the service you use:

#### YouTube

Needs `yt-dlp`. Be signed in to YouTube in a browser on this computer; the helper uses that browser's sign-in to read
your subscriptions and recommendations.

    YouTubeBrowser=firefox
    YouTubeCount=6
    YouTubeSubsCount=4

- By default 4 of the 6 videos are the newest uploads from your subscriptions, and the rest are recommendations.
- Selecting a video opens it in a full screen YouTube TV window (needs `chromium`), like a TV would.
- The big artwork for a YouTube video shows the channel's round picture and name, then the video title.

#### Jellyfin (played in Kodi)

    JellyfinServer=http://192.168.1.20:8096
    JellyfinApiKey=PASTE-YOUR-KEY-HERE
    JellyfinUser=yourname
    KodiHost=127.0.0.1
    KodiPort=8080

1. In Jellyfin, make an API key: Dashboard > API Keys.
2. In Kodi, install the Jellyfin add-on and sign in with the **same Jellyfin user** as `JellyfinUser`
   (watch progress is saved per user).
3. In Kodi, turn on Settings > Services > Control > "Allow remote control via HTTP". If port 8080 is already used on your
   computer, pick another port there (for example 8085) and set `KodiPort` to match.
4. If Kodi is the Flatpak: `KodiCommand=flatpak run tv.kodi.Kodi`

Jellyfin picks are the movies and episodes you are in the middle of, plus recently added episodes you have not watched
(one per show, marked "New"). The big artwork shows the show or movie's logo, then the episode name (or a movie's
tagline) and the description. Items without a logo in Jellyfin show their name as text instead.

### Main options

All of these go in the `[TopPicks]` section. Everything except `Enabled` is optional.

| Key | Default | What it does |
|-----|---------|--------------|
| `Enabled` | false | Turns the row on |
| `RefreshMinutes` | 30 | How often to look for new picks (5 or more) |
| `Title` | Top Picks for You | The name above the row |
| `Mix` | alternate | `alternate`, `YouTubeFirst` or `JellyfinFirst` |
| `YouTube` / `Jellyfin` | true | `false` leaves that source out |
| `YouTubeCount` | 6 | How many YouTube videos (0 to 16) |
| `YouTubeSubs` | true | Fill most of the spots with subscription uploads |
| `YouTubeSubsCount` | 4 | How many of `YouTubeCount` come from your subscriptions |
| `YouTubeSubsPerChannel` | 2 | At most this many videos from one channel |
| `YouTubeChannelPictures` | true | Show the channel's round picture on the artwork |
| `YouTubeBrowser` | | The browser you are signed in to YouTube with (`firefox`, `chrome`, `chromium`, `brave`, `vivaldi`, `edge`, `opera`) |
| `YouTubeCookies` | | A `cookies.txt` file instead of a browser |
| `YouTubeMode` | Kiosk | `Kiosk` (full screen YouTube TV) or `Browser` (normal window) |
| `YouTubeKioskCommand` | chromium | The browser program for Kiosk mode |
| `YouTubeOpen` | | Your own command to open a video (like `mybrowser %URL%`) |
| `JellyfinCount` | 6 | How many in-progress items |
| `JellyfinResumeDays` | 30 | Hide in-progress items not played for this many days (0: no limit) |
| `JellyfinNew` | true | Show recently added episodes |
| `JellyfinNewCount` | 4 | How many new episodes |
| `JellyfinNewDays` | 14 | Only episodes added in the last this many days (0: no limit) |
| `JellyfinHeroArt` | Backdrop | `Backdrop` (wide artwork) or `Poster` |
| `JellyfinLogos` | true | Show the show or movie logo as the big title |
| `KodiUser` / `KodiPassword` | | Only if you gave Kodi's web server a password |
| `KodiMethod` | library | `library` (find the item in Kodi's library first) or `stream` |
| `YtDlp` | | Full path to `yt-dlp` if it is not on the PATH |

### Looks

| Key | Default | What it does |
|-----|---------|--------------|
| `Hero` | true | `false` turns the big artwork off |
| `HeroHeight` | 53 | How far down the screen the artwork reaches before it has faded away (20 to 100). Try 75 to let it fade out lower |
| `HeroOpacity` | 100 | How solid the artwork is (0 to 100) |
| `HeroFade` | 60 | How much of it fades into the wallpaper (0 to 100) |
| `LogoSize` | 100 | Size of the Jellyfin logo (30 to 200; about 125 fills all the space there is) |
| `TileWidthPercent` | 125 | Width of the Top Picks tiles, in percent of the standard tile (40 to 250) |
| `TileHeightPercent` | 0 | Height in percent of the standard tile. 0 makes them 16:9, which fits video thumbnails |
| `TileCornerRadius` | -1 | How round the corners are (0 to 50). -1 uses the `[Tiles]` setting |
| `TileNameSize` / `TileSubtitleSize` | -1 | Text sizes under the tiles (see [Text sizes](#text-sizes)) |

### If something does not show up

- Read the log: `~/.cache/couch-potato/picks/picks.log`. It says what each source found, or why it failed.
- You can run the helper by hand to see what it does: `couch-potato-picks`
- YouTube picks missing: check `yt-dlp` is installed, and that you are signed in to YouTube in the browser named in
  `YouTubeBrowser`.
- Pressing a Jellyfin pick does nothing: check Kodi's web server is on, and that `KodiPort`, `KodiUser` and
  `KodiPassword` match it.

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
- Top Picks: YouTube does not say which videos you have already watched, so a video you have seen can still show up
- Top Picks: "in progress" Jellyfin items only stay accurate if Kodi's Jellyfin add-on reports your watch progress back to
  Jellyfin (it does this when you stop playback)
- Top Picks: YouTube and Jellyfin logos/pictures are downloaded by the helper, so they appear after the next refresh


---


## License

Flex Launcher is released into the public domain under the Unlicense, and so is Couch Potato.
See the `UNLICENSE` file.

---

## Credits

- Built on the foundation of Flex Launcher: https://github.com/complexlogic/flex-launcher
- Created by Austin Edgerton (with the help of Claude Sonnet 5.5)
- Last updated: 12/01/2026

---
