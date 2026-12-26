<p align="center">
  <img src="docs/media/icon.png" alt="Mortalfin" width="180"><br>
  <b>A native Jellyfin client for Android TV and jailbroken PS5 consoles.</b><br>
  Its own GPU-drawn interface, HDR playback, surround-sound passthrough, and no browser in between.
</p>

<p align="center">
  <a href="../../releases/latest"><img alt="Release" src="https://img.shields.io/github/v/release/mortaljinx/mortalfin?label=release&color=f08a24"></a>
  <img alt="Platform: PS5" src="https://img.shields.io/badge/platform-PS5%20(jailbroken)-4b5bdc">
  <img alt="Platform: Android TV" src="https://img.shields.io/badge/platform-Android%20TV%2010%2B-3ddc84">
  <img alt="Tested firmware: 4.03" src="https://img.shields.io/badge/tested%20on-firmware%204.03-2a7ae2">
  <img alt="Jellyfin" src="https://img.shields.io/badge/Jellyfin-client-7b5cd6">
  <img alt="Seerr" src="https://img.shields.io/badge/Seerr-requests-3aa6b9">
  <img alt="Vulkan" src="https://img.shields.io/badge/graphics-Vulkan%20(RADV)-ac162c">
  <img alt="License: GPL-3.0" src="https://img.shields.io/badge/license-GPL--3.0-555">
  <a href="https://discord.gg/PmSvYChzd"><img alt="Discord" src="https://img.shields.io/badge/chat-Discord-5865F2?logo=discord&logoColor=white"></a>
</p>

<p align="center">
  <a href="../../releases"><img alt="Downloads" src="https://img.shields.io/github/downloads/mortaljinx/mortalfin/total?color=44aa66"></a>
  <a href="../../issues"><img alt="Open issues" src="https://img.shields.io/github/issues/mortaljinx/mortalfin?color=cc8844"></a>
  <a href="../../stargazers"><img alt="Stars" src="https://img.shields.io/github/stars/mortaljinx/mortalfin?style=flat&color=ddaa22"></a>
  <img alt="Last commit" src="https://img.shields.io/github/last-commit/mortaljinx/mortalfin?color=888">
</p>

<!--
Screenshots: add them under docs/media/ and un-comment.

<p align="center">
  <img src="docs/media/screenshot-wheel.webp" alt="The cover wheel" width="100%">
</p>
-->

Mortalfin brings your Jellyfin library to Android TV and the PS5 as a real app: a cover-wheel interface drawn on the GPU with
Vulkan and made for the TV, and video played from your own server with HDR and your surround sound intact. With
[Seerr](https://github.com/seerr-team/seerr) you can also request new films and series without leaving the couch.

> **Tested on** an Nvidia Shield TV Pro (2019) and a PS5 on firmware 4.03, with a Samsung Q990B soundbar. On anything
> else, please [tell me how it goes](../../issues): [docs/TESTING.md](docs/TESTING.md) says what helps.

**Contents:** [Features](#features) · [Installation](#installation) · [Controls](#controls) · [Seerr](#seerr-optional) ·
[Formats and limits](#formats-and-limits) · [Troubleshooting](#troubleshooting) · [Privacy](#privacy) ·
[Building](#building) · [Credits](#credits) · [Licence](#licence) · [Disclaimer](#disclaimer)

## Features

**Browsing**
- Finds the Jellyfin servers on your network, remembers the ones you use, or takes a typed address
- Sign-in by user and password, or **Quick Connect** (scan the code, tap *Authorize*)
- Libraries as a cover wheel you turn with the stick or the D-pad: films, shows, seasons and episodes
- Continue watching, next up, favourites (△ on a title) and search (✕ on the search button) across your libraries
- A glass look throughout, with sound effects from the UI kit

**Playback**
- Direct play from your server: H.264, HEVC and AV1, with HDR10 sent to the display as HDR10
- **Dolby Vision** on Android TV when the device and the screen have it; on the PS5 it plays as its HDR10 layer
- What your device can't play, your server can convert (*Server conversion*: Auto, Always or Off), with its hardware
  encoder if Jellyfin is set up for one. A streaming quality limit for slow connections
- Skip intro and credits, when your server knows where they are
- Audio and subtitle tracks, switched while the film plays
- Text subtitles and **picture subtitles (PGS, DVD)** drawn by the app, placed in the black bar of a
  widescreen film when they fit
- Chapters, scrubbing with preview pictures, resume where you left off, and the next episode automatically if you want it
- A playback-info panel (Options) with codec, range, peak brightness and what the sound output is doing

**Sound**
- **Sent untouched to your soundbar or receiver**, when it can take them. Android TV: Dolby Digital, Dolby Digital Plus,
  Dolby TrueHD, DTS and DTS-HD, so **Atmos and DTS:X** too. PS5: Dolby Digital, Dolby Digital Plus (with its Atmos) and
  DTS core
- Everything else is decoded to PCM up to 7.1, including Dolby TrueHD and DTS-HD Master Audio on the PS5 (lossless)
- A soundbar delay to line the picture up with the sound
- Three output modes: *Auto*, *Bitstream* and *PCM*

**Settings**
- Playback, sound, subtitles (size, colour, background), appearance (critic scores, viewer ratings, a play button in the
  colours of each title's logo), Discover, and an About page with the version

**Requests with Seerr** (optional)
- Discover and request films and series from the same app, in HD, 4K or one of your own quality profiles
- Your MDBList lists as rows

## Installation

- [Android TV](#android-tv)
- [PS5](#ps5)

### Android TV

You need a TV or box with **Android TV or Google TV 10 or newer**, a **64-bit** system and Vulkan 1.1 (the Nvidia Shield TV
has all three), and a Jellyfin server it can reach. Phones, tablets and 32-bit boxes are not supported yet.

1. On the TV, allow apps from outside the store: *Settings → Device Preferences → About*, press **Build** seven times. Then
   either allow *Unknown sources* for the app you install with, or turn on *Developer options → USB / network debugging*.
2. Get the app onto it, in one of these ways:

   **With the *Downloader* app** (from the TV's own app store): enter the code **`4381444`**. It always gets the newest
   version. The code stands for this address, which works too:
   ```
   github.com/mortaljinx/mortalfin/releases/latest/download/Mortalfin-android.apk
   ```
   **From a USB stick or a computer**, with `Mortalfin-<version>-androidtv.apk` from the [latest release](../../releases/latest):
   ```bash
   adb connect <the TV's address>
   adb install -r Mortalfin-<version>-androidtv.apk
   ```
3. Open Mortalfin from the apps row, pick your server and sign in.

Install a newer version over the old one; your sign-in and settings stay. (Had a test build before 1.0.0? Uninstall it
first, once: it was signed with another key.)

**For Atmos and DTS:X**, set the device's own sound output to *Auto* or to allow Dolby and DTS formats, and leave
Mortalfin's *Sound output* on *Auto*.

### PS5

**What you need**

- A **jailbroken PS5** that runs homebrew apps. Mortalfin was developed and tested on **firmware 4.03**; other firmware
  with the same tools may work. If yours does (or doesn't), please [say so in an issue](../../issues).
- A way to put a folder on the console: **[ps5upload](https://github.com/phantomptr/ps5upload)** (recommended), or an
  FTP client such as FileZilla talking to the console's FTP server.
- A **Jellyfin** server on your network that the PS5 can reach.

**Install from the Homebrew Store**

Mortalfin is in the [PS5 homebrew catalog](https://github.com/blackbearreloaded/ps5-homebrew-catalog): install it from the
Prospero Homebrew Store like any other title. No files to copy. A new version can take a little while to appear there.

**Install by hand**

1. Download `Mortalfin-<version>.zip` from the [latest release](../../releases/latest) and unzip it. Inside is one
   folder called `PPSA99141`.
2. Start your jailbreak and its homebrew loader (and your FTP server, if you use FTP).
3. Upload the `PPSA99141` folder to `/data/homebrew/` on the console, so that
   `/data/homebrew/PPSA99141/eboot.bin` exists. Create `/data/homebrew` first if it isn't there.
4. After a moment, a **Mortalfin** tile appears on the home screen. If it doesn't, run your payloads again, or reboot
   and jailbreak again.
5. Open Mortalfin, pick your server from the list or type its address (for example `192.168.1.10:8096`), and sign in.
   **Quick Connect** is quickest: scan the QR code with your phone and tap *Authorize*.

Mortalfin remembers your accounts and settings.

**Update**

1. **Close Mortalfin completely first** (PS button, then close it). Replacing files under a running app can crash the
   console.
2. Upload the new folder's files **over** the old ones in `/data/homebrew/PPSA99141/`. Don't delete the old folder and
   copy in a new one, and never keep a second folder with the same ID under `/data/homebrew`.

Via the Homebrew Store, update from the store.

**Uninstall**

Close Mortalfin and delete `/data/homebrew/PPSA99141` (or remove it in the store). Its settings are small files in the
console's `/data` folder whose names start with `jf-`; delete them to reset Mortalfin, or leave them for a reinstall.
Nothing else on the console is touched.

## Controls

**A TV remote**

| Button | In the menus | In the player |
| --- | --- | --- |
| D-pad | Move | Move on the control bar |
| OK | Select | Select, play / pause |
| **Hold OK** | Everything else this screen offers (search, favourite, cast ...) | Audio, subtitles and playback info, while the film plays on |
| Back | Back | Hide the controls |
| Rewind / fast forward | | Scrub |

In a library, press **down** for the letters A to Z. A game controller works as in the next table.

**A controller**

| Button | In the menus | In the player |
| --- | --- | --- |
| ✕ | Select | Select, play / pause |
| ○ | Back | Hide the controls |
| D-pad / left stick | Move | Move on the control bar |
| △ | Favourite the highlighted title | Audio and subtitles |
| L2 / R2 | | Scrub back / forward |
| L1 / R1 | Previous / next letter in a library | HDR brightness |
| Options | | Playback info |
| Hold Options (1 s) | Leave to the menu | Leave to the menu |

## Seerr (optional)

With [Seerr](https://github.com/seerr-team/seerr) (the successor of Overseerr and Jellyseerr), Mortalfin can show
what your library is missing and let you request it. Seerr needs Jellyfin as its media server, your user imported, and
permission to request.

Selecting a title asks how you want it. **4K** is offered when Seerr has a default 4K Radarr or Sonarr server and you may
request in 4K; your other **quality profiles** when Seerr lets you use advanced requests.
To cancel a request, hold ✕ on the title (on a remote, hold OK and pick *Cancel request*).

Turn it on under *Settings → Discover*. Use Seerr's address **on your own network** (for example
`http://192.168.1.10:5055`); a public name may only work from outside your home. Mortalfin keeps only Seerr's session, never a password.

## Formats and limits

| | Plays | Notes |
| --- | --- | --- |
| Video | H.264, HEVC (Main, Main 10), AV1; on Android TV also what else the device decodes | AV1 is decoded in software (dav1d) where the device has no decoder for it |
| HDR | HDR10 as HDR10; Dolby Vision on Android TV devices that have it, else as its HDR10 layer | Dolby Vision profile 5 and FEL (profile 7) still need more testing |
| Audio | AAC, AC-3, E-AC-3, TrueHD, DTS (including DTS-HD MA), FLAC, Opus, MP3 and more | PCM up to 7.1, or to the soundbar as they are (see [Features](#features)) |
| Subtitles | SRT, ASS/SSA, WebVTT; PGS and DVD pictures | Embedded or from the server |

Limits:

- **On the PS5, Dolby TrueHD and DTS-HD MA are decoded to PCM, never sent as they are.** The PS5's audio output can't carry them
  at full speed (I tried): you get the lossless sound, without the soundbar's Atmos label on a TrueHD film.
  Atmos in Dolby Digital Plus does pass through.
- On the PS5, no true 24p output: the display runs at the console's own refresh rate.
- No downloads or offline mode, no live TV, no music library, no background music.
- On the PS5 the app can't quit itself: close it with the PS button.

## Connecting with a domain name (https)

The setup screen takes an IP address, a name, or an `https://` address. If your server sits behind a reverse proxy
(Traefik, Caddy, nginx), enter the address you use in a browser, for example `https://jellyfin.example.com`; with no port
it uses 443. This lets people who are not on your network connect.

- The app opens a small tunnel inside the device and does the TLS there. On the PS5 it also looks the name up with its own
  DNS client, so a DNS server that blocks Sony still blocks Sony.
- TLS 1.2, with the certificate and its name checked against Mozilla's root list. Let's Encrypt works. A server that only
  offers TLS 1.3 does not connect yet.
- The device's clock has to be right, or every certificate looks expired or not yet valid.
- Pictures load a little slower over the internet than on your LAN, because each one is a separate secure connection.

Files you can put on the PS5 (in `/data`; they are read when the app starts, so restart it after a change):

| File | What it does |
| --- | --- |
| `/data/jf-dns` | The DNS server to ask, as an address on one line, when the console's own does not answer |
| `/data/jf-hosts` | Fixed names, one per line: `192.168.1.10 jellyfin.example.com` |
| `/data/jf-ca.pem` | Extra trusted roots, for a server whose certificate comes from your own authority |
| `/data/jf-tls-insecure` | Any content: turns certificate checking off. For testing only; the app logs a warning |

Nothing of yours is in the download: the address, user name and keys you enter are stored on your own device.

## Troubleshooting

| Problem | What to do |
| --- | --- |
| PS5: no Mortalfin tile | Check the path is exactly `/data/homebrew/PPSA99141/eboot.bin`, then rerun your payloads, or reboot and jailbreak again. |
| PS5: the upload fails ("Text file busy") | Mortalfin is still running: close it first. |
| Android TV: "App not installed" | An older test build is still there: uninstall it first. On a 32-bit box it can't be installed yet. |
| Your server isn't listed | Type its address. The search looks for Jellyfin's own port, 8096, on your network; on another port, turn on *Enable auto discovery* in Jellyfin and, in Docker, publish `7359/udp`. |
| It can't connect | Try the server's IP address and port (for example `192.168.1.10:8096`). For a domain name, see [above](#connecting-with-a-domain-name-https). |
| A film has no sound or crackles | Try another *Sound output*: Auto, Bitstream or PCM. Include the film's audio codec in a report. |
| The receiver shows PCM, not Dolby | Set *Sound output* to Bitstream, and check the device's own sound settings. On the PS5 only Dolby Digital, Dolby Digital Plus and DTS core can be sent as they are. |
| Subtitles don't show | Switch them on in the player (△, or hold OK on a remote); picture subtitles (PGS) appear once chosen. |
| A title stutters | Over Wi-Fi, a high-bitrate 4K file may be too much; try a wired connection, or a lower *Streaming quality*. Open the playback info (Options, or hold OK on a remote) and include it in a report. |
| Seerr isn't answering | Use Seerr's local address (port 5055 by default) under *Settings → Discover*. |

**Reporting a problem:** open an [issue](../../issues/new?template=bug_report.md) with your device, your server and
its version, what you did and what happened. For sound or picture problems, include the file's codecs and your TV or
soundbar. [docs/TESTING.md](docs/TESTING.md) says what to try and how to capture the log.

## Privacy

Mortalfin talks to your Jellyfin server and, if you turn it on, your Seerr server and MDBList, and nothing else. It has no
analytics, no accounts of its own and no ads. The release build contains no server address, user name or password:
you type them in, and they are kept on your device only. Each device makes its own random device ID the first time it
runs (`/data/jf-device-id`). The debug log goes only to a computer that you connect for it.

## Community and testing

Join the [Mortalfin Discord](https://discord.gg/PmSvYChzd) to ask for help, try what is coming, send bug reports with your klog, and follow new releases.

## Building

See [docs/BUILDING.md](docs/BUILDING.md). Releasing and the security check: [docs/RELEASING.md](docs/RELEASING.md).

## Credits

Mortalfin stands on the work of others in the PS5 scene and beyond. Thank you to:

- **[Mihawk](https://github.com/mihawk-99)**, for the [PS5 Vulkan Template](https://github.com/mihawk-99/PS5_VulkanTemplate)
  this title is built on, and the PS5 Vulkan stack under it: the RADV link recipe, the C runtime start-up and the AGC
  import stubs, the platform layer, and the Mesa port
- **[BlackBearReloaded](https://github.com/blackbearreloaded)**, for
  [ps5-homebrew-ui](https://github.com/blackbearreloaded/ps5-homebrew-ui), the UI kit behind the glass interface, its
  sounds and music, and for the [PS5 homebrew catalog](https://github.com/blackbearreloaded/ps5-homebrew-catalog)
- **[John Törnblom](https://github.com/ps5-payload-dev) and the ps5-payload-dev contributors**, for the
  [PS5 payload SDK](https://github.com/ps5-payload-dev/sdk) that makes any of this possible
- **[Sascha Willems](https://github.com/SaschaWillems/Vulkan)**, for the Vulkan examples and base class the title grew
  from (MIT)
- **[Mesa](https://www.mesa3d.org) and RADV**, the Vulkan driver, with ACO and NIR
- **[FFmpeg](https://ffmpeg.org)**, for demuxing and decoding, and **[dav1d](https://code.videolan.org/videolan/dav1d)**
  (VideoLAN), for AV1
- **[Mbed TLS](https://github.com/Mbed-TLS/mbedtls)** (Apache-2.0) and Mozilla's root certificate list (MPL-2.0), for https, and
  **[json-c](https://github.com/json-c/json-c)**
- **[Dear ImGui](https://github.com/ocornut/imgui)**, **[tinygltf](https://github.com/syoyo/tinygltf)**,
  **[volk](https://github.com/zeux/volk)**, **[KTX-Software](https://github.com/KhronosGroup/KTX-Software)** (Khronos),
  **[stb](https://github.com/nothings/stb)** by Sean Barrett, and **LLVM**'s libc++, libc++abi and compiler-rt
- The typefaces **Inter**, **Montserrat**, **DejaVu Sans Mono**, **Press Start 2P**, **Patrick Hand** and **Roboto**
- The **[Jellyfin](https://jellyfin.org)** project and its API, and the **[Seerr](https://github.com/seerr-team/seerr)**
  team (Seerr, Jellyseerr and Overseerr before it)

Every component, its licence, its copyright and where its source is are listed in the `licenses/` folder inside the app
(on the PS5, `LEGAL.txt` and `licenses/README.txt`; for Android, [`android/licenses/SOURCES.md`](android/licenses/SOURCES.md)) and in [`ps5/ASSETS.md`](ps5/ASSETS.md).

## Licence

Mortalfin as distributed is under the **GNU General Public License v3.0** ([`LICENSE.md`](LICENSE.md)), because it links
GPL-3.0 parts (the UI kit and the PS5 platform layer). Parts under other licences keep them: Sascha Willems' Vulkan
examples (MIT, [`ps5/licenses/MIT-VulkanExamples.md`](ps5/licenses/MIT-VulkanExamples.md)), Dear ImGui, tinygltf,
volk, KTX, dav1d (BSD-2-Clause), Mesa (MIT), the fonts (OFL-1.1, Apache-2.0, Bitstream Vera) and others. Their licence
texts ship inside the app, and source for the GPL parts is offered with each release (`SOURCES.txt`).

## Disclaimer

Mortalfin is an unofficial homebrew project, provided **as is, without any warranty** of any kind, express or implied,
as set out in sections 15 and 16 of the GPL. **You use it entirely at your own risk.** The author and contributors are
not responsible or liable for any damage, data loss, malfunction, account or online-service consequences, or any other
harm, to your console, your devices, your data or anything else, arising from installing, using or being unable to use it.

Running homebrew on a PS5 requires a jailbroken console, which may break Sony's terms of service and void your warranty. Whether
you do so is your choice and your responsibility.

Mortalfin contains no media, no games, no firmware and no keys, and gives access to no content of its own: it plays what
is on your own Jellyfin server. Use it only with media you have the right to watch.

Mortalfin is not affiliated with or endorsed by Sony Interactive Entertainment or the Jellyfin project. *PlayStation*,
*PS5* and *DualSense* are trademarks of Sony Interactive Entertainment Inc. *Android TV* and *Google TV* are trademarks of Google LLC. *Dolby*, *Atmos* and *DTS* belong to their owners. *Jellyfin* is a trademark of its project.
