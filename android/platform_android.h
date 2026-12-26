// What the base class needs of Android beyond platform.h: the window, which the system takes away and gives back.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <functional>
#include <jni.h>
#include <string>
struct ANativeWindow;
ANativeWindow *android_window();
// gone: stop using the window before returning. back: there is a new one. Both are called between frames, on the program's thread.
// The film behind the window: its shape, and what the display takes (bit 0 HDR10, bit 1 Dolby Vision, bit 2 HLG)
void android_video_shape(float aspect);
int android_display_hdr();
// The display's refresh rate, to suit a film's (0: back to the usual). Returns the rate it is changing to, 0 when it stays.
float android_match_refresh(float fps);
float android_refresh_rate();
// The decoder chip's name for a kind of video ("video/hevc"): empty when there is none, "?" and the name when there is one that
// does not claim this size or depth
std::string android_video_decoder(const char *mime, int width, int height, int bits);
// Calls into the activity, from any thread
JavaVM *android_vm();
jobject android_activity();
void android_with_java(const std::function<void(JNIEnv *, jobject, jclass)> &call);
bool android_sound_off(); // the ordinary sound output is shut (the program asked for no channels)
bool android_in_front();
void android_on_window(void (*gone)(void *), void (*back)(void *), void *user);
