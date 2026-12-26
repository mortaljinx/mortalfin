---
name: Bug report
about: Something does not work in Mortalfin
title: ''
labels: bug
---

**What happened** (and what you expected)

**Version** (Settings > About)

**Your device** (PS5 and its firmware, or the Android TV box or TV and its Android version) and how you installed it

**Your Jellyfin server** (version, and what the file is: container, video, sound, subtitles; Jellyfin's "Media info" shows it)

**Steps** (what you pressed, in order)

**Your TV and soundbar or receiver**, for a picture or sound problem

**The log**, if you can. PS5: run `nc <console address> 3232 | tee klog.txt` before you start the app, reproduce it, and attach klog.txt. Android TV: `adb logcat -d > log.txt` after it happened. Look through it first: it can show your server's address.
