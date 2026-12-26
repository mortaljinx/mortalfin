# What the Android app is made of

Mortalfin is under the GNU General Public License v3.0 (`LICENSE.md`). Its source, with the scripts that build the app
(`android/build-deps.sh`, `android/build.sh`), is at https://github.com/mortaljinx/mortalfin, at the tag of each release.

These libraries are linked in, unchanged apart from their build settings:

| Library | Version | Licence | Source |
| --- | --- | --- | --- |
| FFmpeg | 7.1.1 | LGPL-2.1-or-later | https://github.com/FFmpeg/FFmpeg, tag `n7.1.1` |
| dav1d | 1.5.1 | BSD-2-Clause | https://code.videolan.org/videolan/dav1d, tag `1.5.1` |
| json-c | 0.18 | MIT | https://github.com/json-c/json-c, tag `json-c-0.18-20240915` |
| Mbed TLS | 3.6.7 | Apache-2.0 | https://github.com/Mbed-TLS/mbedtls, tag `mbedtls-3.6.7` |

The UI kit (ps5-homebrew-ui, GPL-3.0), Sascha Willems' Vulkan base (MIT), Dear ImGui (MIT), tinygltf (MIT), KTX, stb and the
fonts are the same as on the console; their licences are beside this file.
