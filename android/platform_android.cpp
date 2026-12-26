// platform.h on Android TV: the remote and game controllers, sound (AAudio), the window's comings and goings, the log.
//
// The program runs on the thread native_app_glue starts. Everything the system tells it (keys, the window, leaving) is read
// in pad_poll, once a frame, between frames: so losing the window never happens in the middle of drawing one.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "platform.h"
#include "platform_android.h"

#include <aaudio/AAudio.h>
#include <android/asset_manager.h>
#include <android/input.h>
#include <android/keycodes.h>
#include <android/log.h>
#include <android/window.h>
#include <android_native_app_glue.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <jni.h>
#include <pthread.h>
#include <sys/stat.h>
#include <unistd.h>

int mortalfin_main();

namespace
{

android_app *app = nullptr;
std::string home; // the app's own folder: what the console calls /data and /app0 lives here
std::FILE *logFile = nullptr;
std::mutex logLock;

bool windowUp = false;
bool focused = false;
void (*windowGone)(void *) = nullptr;
void (*windowBack)(void *) = nullptr;
void *windowUser = nullptr;

// ---- the buttons ----
std::uint32_t held = 0;
std::uint8_t leftX = 128, leftY = 128, rightX = 128, rightY = 128, trigL = 0, trigR = 0;
std::uint32_t hat = 0; // the d-pad of controllers that report it as an axis
std::vector<pad_reading> readings, spare;
std::uint32_t lastHeld = 0;
std::atomic<bool> remoteInHand{ true };
int playPause = 0;

std::uint64_t nowUs() { return static_cast<std::uint64_t>(now_seconds() * 1e6); }

void note()
{
	pad_reading r{};
	r.buttons = held | hat;
	r.left_x = leftX;
	r.left_y = leftY;
	r.right_x = rightX;
	r.right_y = rightY;
	r.l2 = trigL;
	r.r2 = trigR;
	r.connected = true;
	r.timestamp_us = nowUs();
	readings.push_back(r);
}

// Buttons only a game controller has set `controller`; keys only a remote has set `remote`
std::uint32_t bitOf(int key, bool *controller, bool *remote)
{
	switch (key) {
	case AKEYCODE_DPAD_UP: return PAD_UP;
	case AKEYCODE_DPAD_DOWN: return PAD_DOWN;
	case AKEYCODE_DPAD_LEFT: return PAD_LEFT;
	case AKEYCODE_DPAD_RIGHT: return PAD_RIGHT;
	case AKEYCODE_DPAD_CENTER:
	case AKEYCODE_ENTER:
	case AKEYCODE_NUMPAD_ENTER: *remote = true; return PAD_CROSS;
	case AKEYCODE_MENU: *remote = true; return PAD_OPTIONS;
	case AKEYCODE_SEARCH: return PAD_TOUCH_PAD;
	case AKEYCODE_BACK:
	case AKEYCODE_ESCAPE: return PAD_CIRCLE;
	case AKEYCODE_BUTTON_A: *controller = true; return PAD_CROSS;
	case AKEYCODE_BUTTON_B: *controller = true; return PAD_CIRCLE;
	case AKEYCODE_BUTTON_X: *controller = true; return PAD_SQUARE;
	case AKEYCODE_BUTTON_Y: *controller = true; return PAD_TRIANGLE;
	case AKEYCODE_BUTTON_L1: *controller = true; return PAD_L1;
	case AKEYCODE_BUTTON_R1: *controller = true; return PAD_R1;
	case AKEYCODE_BUTTON_L2: *controller = true; return 0x100;
	case AKEYCODE_BUTTON_R2: *controller = true; return 0x200;
	case AKEYCODE_BUTTON_THUMBL: *controller = true; return PAD_L3;
	case AKEYCODE_BUTTON_THUMBR: *controller = true; return PAD_R3;
	case AKEYCODE_BUTTON_START: *controller = true; return PAD_OPTIONS;
	case AKEYCODE_BUTTON_SELECT: *controller = true; return PAD_TOUCH_PAD;
	default: return 0;
	}
}

int32_t onInput(android_app *, AInputEvent *event)
{
	if (AInputEvent_getType(event) == AINPUT_EVENT_TYPE_KEY) {
		const int key = AKeyEvent_getKeyCode(event);
		const int action = AKeyEvent_getAction(event);
		if (key == AKEYCODE_MEDIA_PLAY_PAUSE || key == AKEYCODE_MEDIA_PLAY || key == AKEYCODE_MEDIA_PAUSE) {
			if (action == AKEY_EVENT_ACTION_DOWN && AKeyEvent_getRepeatCount(event) == 0) {
				playPause = key == AKEYCODE_MEDIA_PLAY ? 2 : key == AKEYCODE_MEDIA_PAUSE ? 3 : 1;
			}
			return 1;
		}
		if (key == AKEYCODE_MEDIA_REWIND || key == AKEYCODE_MEDIA_FAST_FORWARD) { // L2, R2 pulled half way: a scrub at a middling speed
			(key == AKEYCODE_MEDIA_REWIND ? trigL : trigR) = action == AKEY_EVENT_ACTION_DOWN ? 140 : 0;
			note();
			return 1;
		}
		bool controller = false, remote = false;
		const std::uint32_t bit = bitOf(key, &controller, &remote);
		if (!bit) {
			return 0; // volume, home and the rest are the system's
		}
		if (action == AKEY_EVENT_ACTION_DOWN && AKeyEvent_getRepeatCount(event) == 0) {
			if (controller || remote) {
				remoteInHand = remote;
			}
			held |= bit;
			note();
		} else if (action == AKEY_EVENT_ACTION_UP) {
			held &= ~bit;
			note();
		}
		return 1;
	}
	if (AInputEvent_getType(event) == AINPUT_EVENT_TYPE_MOTION &&
		(AInputEvent_getSource(event) & AINPUT_SOURCE_JOYSTICK) == AINPUT_SOURCE_JOYSTICK) {
		const auto axis = [&](int which) { return AMotionEvent_getAxisValue(event, which, 0); };
		const auto byte = [](float v) { return static_cast<std::uint8_t>(std::clamp(128.0f + v * 127.0f, 0.0f, 255.0f)); };
		const float x = axis(AMOTION_EVENT_AXIS_X), y = axis(AMOTION_EVENT_AXIS_Y);
		const float l = std::max(axis(AMOTION_EVENT_AXIS_LTRIGGER), axis(AMOTION_EVENT_AXIS_BRAKE));
		const float r = std::max(axis(AMOTION_EVENT_AXIS_RTRIGGER), axis(AMOTION_EVENT_AXIS_GAS));
		const float hx = axis(AMOTION_EVENT_AXIS_HAT_X), hy = axis(AMOTION_EVENT_AXIS_HAT_Y);
		leftX = byte(x);
		leftY = byte(y);
		rightX = byte(axis(AMOTION_EVENT_AXIS_Z));
		rightY = byte(axis(AMOTION_EVENT_AXIS_RZ));
		trigL = static_cast<std::uint8_t>(std::clamp(l, 0.0f, 1.0f) * 255.0f);
		trigR = static_cast<std::uint8_t>(std::clamp(r, 0.0f, 1.0f) * 255.0f);
		hat = (hx < -0.5f ? PAD_LEFT : hx > 0.5f ? PAD_RIGHT : 0u) | (hy < -0.5f ? PAD_UP : hy > 0.5f ? PAD_DOWN : 0u);
		if (hat || std::fabs(x) > 0.5f || std::fabs(y) > 0.5f || l > 0.5f || r > 0.5f) {
			remoteInHand = false;
		}
		note();
		return 1;
	}
	return 0;
}

void letGo()
{
	held = hat = 0;
	leftX = leftY = rightX = rightY = 128;
	trigL = trigR = 0;
	note();
}

void onCommand(android_app *a, int32_t command)
{
	switch (command) {
	case APP_CMD_INIT_WINDOW:
		if (a->window) {
			windowUp = true;
			if (windowBack) {
				windowBack(windowUser);
			}
		}
		break;
	case APP_CMD_TERM_WINDOW:
		// the glue lets the system take the window as soon as this returns
		if (windowUp && windowGone) {
			windowGone(windowUser);
		}
		windowUp = false;
		break;
	case APP_CMD_GAINED_FOCUS:
		focused = true;
		break;
	case APP_CMD_LOST_FOCUS:
		focused = false;
		letGo();
		break;
	default:
		break;
	}
}

[[noreturn]] void leave()
{
	// The program keeps much in statics: a next start must be a new process
	if (logFile) {
		std::fflush(logFile);
	}
	_exit(0);
}

// Reads what the system has sent; with no window, waits here until it is back
void pump()
{
	for (;;) {
		int events = 0;
		android_poll_source *source = nullptr;
		const int id = ALooper_pollOnce(windowUp ? 0 : -1, nullptr, &events, reinterpret_cast<void **>(&source));
		if (id >= 0 && source) {
			source->process(app, source);
		}
		if (app->destroyRequested) {
			leave();
		}
		if (id < 0 && windowUp) {
			return;
		}
	}
}

// ---- files ----

void makeFolders(const std::string &path)
{
	for (size_t i = path.find('/', home.size() + 1); i != std::string::npos; i = path.find('/', i + 1)) {
		mkdir(path.substr(0, i).c_str(), 0700);
	}
}

// The fonts, sounds and shaders come out of the package once for each version of it (files.txt lists them)
void unpack()
{
	AAssetManager *assets = app->activity->assetManager;
	const auto read = [&](const char *name) {
		std::string out;
		if (AAsset *a = AAssetManager_open(assets, name, AASSET_MODE_BUFFER)) {
			out.assign(static_cast<const char *>(AAsset_getBuffer(a)), static_cast<size_t>(AAsset_getLength(a)));
			AAsset_close(a);
		}
		return out;
	};
	const std::string list = read("files.txt"); // its first line is the stamp
	const std::string stampPath = home + "/app0/.stamp";
	const std::string stamp = list.substr(0, list.find('\n'));
	char have[128] = "";
	if (std::FILE *f = std::fopen(stampPath.c_str(), "rb")) {
		have[std::fread(have, 1, sizeof(have) - 1, f)] = 0;
		std::fclose(f);
	}
	if (stamp == have) {
		return;
	}
	int count = 0;
	bool good = !stamp.empty();
	for (size_t at = list.find('\n'); at != std::string::npos && at + 1 < list.size();) {
		const size_t end = list.find('\n', at + 1);
		const std::string name = list.substr(at + 1, end == std::string::npos ? end : end - at - 1);
		at = end;
		if (name.empty()) {
			continue;
		}
		const std::string body = read(name.c_str());
		const std::string path = home + "/app0/" + name;
		makeFolders(path);
		std::FILE *f = std::fopen(path.c_str(), "wb");
		good = f && std::fwrite(body.data(), 1, body.size(), f) == body.size() && good;
		if (f) {
			good = std::fclose(f) == 0 && good;
			count++;
		}
	}
	if (good) {
		if (std::FILE *f = std::fopen(stampPath.c_str(), "wb")) {
			std::fwrite(stamp.data(), 1, stamp.size(), f);
			std::fclose(f);
		}
	}
	say("%d files unpacked%s", count, good ? "" : ", not all of them");
}

// ---- sound ----

constexpr int kGrain = 256;
std::thread audioThread;
std::atomic<bool> audioRunning{ false };
audio_fill_fn fillStereo = nullptr;
void *fillUser = nullptr;
std::atomic<audio_fill_fn> fillEight{ nullptr };
std::atomic<audio_want_fn> wantChannels{ nullptr };
std::atomic<void *> eightUser{ nullptr };

std::atomic<float> soundDelay{ 0.0f };
std::atomic<bool> soundOff{ false }; // nothing is open: the film's sound goes out as it is (sound_pass.cpp)

// How far what is written is ahead of what is heard, by the output's own report
void measureDelay(AAudioStream *s, bool fresh)
{
	int64_t frame = 0, ns = 0;
	if (AAudioStream_getTimestamp(s, CLOCK_MONOTONIC, &frame, &ns) != AAUDIO_OK) {
		return;
	}
	const double heard = static_cast<double>(frame) + (now_seconds() - static_cast<double>(ns) / 1e9) * 48000.0;
	const double delay = (static_cast<double>(AAudioStream_getFramesWritten(s)) - heard) / 48000.0;
	if (delay > 0.0 && delay < 0.6) {
		const float was = soundDelay;
		soundDelay = fresh || was == 0.0f ? static_cast<float>(delay) : was + (static_cast<float>(delay) - was) * 0.1f;
	}
}

AAudioStream *openStream(int channels)
{
	AAudioStreamBuilder *b = nullptr;
	AAudioStream *s = nullptr;
	if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) {
		return nullptr;
	}
	AAudioStreamBuilder_setSampleRate(b, 48000);
	AAudioStreamBuilder_setChannelCount(b, channels);
	AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_I16);
	AAudioStreamBuilder_setUsage(b, AAUDIO_USAGE_MEDIA);
	AAudioStreamBuilder_setContentType(b, AAUDIO_CONTENT_TYPE_MOVIE);
	AAudioStreamBuilder_setBufferCapacityInFrames(b, kGrain * 16);
	aaudio_result_t r = AAudioStreamBuilder_openStream(b, &s);
	AAudioStreamBuilder_delete(b);
	if (r == AAUDIO_OK && (AAudioStream_getChannelCount(s) != channels || AAudioStream_getSampleRate(s) != 48000)) {
		r = AAUDIO_ERROR_INVALID_FORMAT;
	}
	if (r == AAUDIO_OK) {
		AAudioStream_setBufferSizeInFrames(s, kGrain * 8);
		r = AAudioStream_requestStart(s);
	}
	if (r != AAUDIO_OK) {
		say("audio: %d channels: %s", channels, AAudio_convertResultToText(r));
		if (s) {
			AAudioStream_close(s);
		}
		return nullptr;
	}
	say("audio: %d channels, 48 kHz", channels);
	return s;
}

void audioMain()
{
	pthread_setname_np(pthread_self(), "sound");
	std::vector<int16_t> grain(kGrain * 8);
	AAudioStream *stream = nullptr;
	int channels = 0;
	bool eightRefused = false;
	int grains = 0;
	while (audioRunning) {
		const audio_want_fn want = wantChannels;
		const int asked = want ? want(eightUser) : 2;
		if (asked == 0) {
			if (stream) {
				AAudioStream_requestStop(stream);
				AAudioStream_close(stream);
				stream = nullptr;
				channels = 0;
			}
			soundOff = true;
			usleep(10000);
			continue;
		}
		soundOff = false;
		const int wanted = !eightRefused && fillEight.load() && asked == 8 ? 8 : 2;
		if (!stream || wanted != channels) {
			if (stream) {
				AAudioStream_close(stream);
			}
			stream = openStream(wanted);
			if (!stream && wanted == 8) {
				eightRefused = true;
				continue;
			}
			channels = wanted;
			grains = 0;
			if (!stream) {
				usleep(500000);
				continue;
			}
		}
		if (!windowUp) {
			usleep(20000); // another app is in front: silence, and what plays waits
			continue;
		}
		if (channels == 8) {
			fillEight.load()(grain.data(), kGrain, eightUser);
		} else {
			fillStereo(grain.data(), kGrain, fillUser);
		}
		const aaudio_result_t r = AAudioStream_write(stream, grain.data(), kGrain, 1000000000);
		if (++grains % 16 == 0) {
			measureDelay(stream, grains < 64);
			if (grains == 512) {
				say("audio: heard %.0f ms after it is written", soundDelay * 1000.0f);
			}
		}
		if (r < 0) { // the output changed (the soundbar went off, another HDMI mode): open it again
			say("audio: %s", AAudio_convertResultToText(r));
			AAudioStream_close(stream);
			stream = nullptr;
			eightRefused = false;
			usleep(200000);
		}
	}
	if (stream) {
		AAudioStream_requestStop(stream);
		AAudioStream_close(stream);
	}
}

} // namespace

// ---- platform_android.h ----

ANativeWindow *android_window() { return app->window; }

void android_on_window(void (*gone)(void *), void (*back)(void *), void *user)
{
	windowGone = gone;
	windowBack = back;
	windowUser = user;
}

namespace
{
template <class Call> void withJava(Call call)
{
	JNIEnv *env = nullptr;
	JavaVM *vm = app->activity->vm;
	const bool attached = vm->GetEnv(reinterpret_cast<void **>(&env), JNI_VERSION_1_6) == JNI_OK;
	if (!attached && vm->AttachCurrentThread(&env, nullptr) != JNI_OK) {
		return;
	}
	const jobject activity = app->activity->clazz; // despite its name, the object
	const jclass type = env->GetObjectClass(activity);
	call(env, activity, type);
	if (env->ExceptionCheck()) {
		env->ExceptionDescribe();
		env->ExceptionClear();
	}
	env->DeleteLocalRef(type);
	if (!attached) {
		vm->DetachCurrentThread();
	}
}
} // namespace

JavaVM *android_vm() { return app->activity->vm; }
jobject android_activity() { return app->activity->clazz; }
void android_with_java(const std::function<void(JNIEnv *, jobject, jclass)> &call) { withJava(call); }
bool android_sound_off() { return soundOff || !audioRunning; }
bool android_in_front() { return windowUp; }

std::string android_video_decoder(const char *mime, int width, int height, int bits)
{
	std::string name;
	withJava([&](JNIEnv *env, jobject activity, jclass type) {
		if (const jmethodID m = env->GetMethodID(type, "videoDecoder", "(Ljava/lang/String;III)Ljava/lang/String;")) {
			const jstring kind = env->NewStringUTF(mime);
			const auto answer = static_cast<jstring>(env->CallObjectMethod(activity, m, kind, width, height, bits));
			if (answer && !env->ExceptionCheck()) {
				const char *text = env->GetStringUTFChars(answer, nullptr);
				name = text;
				env->ReleaseStringUTFChars(answer, text);
			}
			env->DeleteLocalRef(answer);
			env->DeleteLocalRef(kind);
		}
	});
	return name;
}

void android_video_shape(float aspect)
{
	withJava([&](JNIEnv *env, jobject activity, jclass type) {
		if (const jmethodID m = env->GetMethodID(type, "videoShape", "(F)V")) {
			env->CallVoidMethod(activity, m, static_cast<jfloat>(aspect));
		}
	});
}

int android_display_hdr()
{
	static std::atomic<int> known{ -1 };
	if (known < 0) {
		int bits = 0;
		withJava([&](JNIEnv *env, jobject activity, jclass type) {
			if (const jmethodID m = env->GetMethodID(type, "displayHdr", "()I")) {
				bits = env->CallIntMethod(activity, m);
			}
		});
		say("the display takes:%s%s%s%s", bits & 1 ? " HDR10" : "", bits & 2 ? " Dolby Vision" : "", bits & 4 ? " HLG" : "", bits ? "" : " SDR only");
		known = bits;
	}
	return known;
}

float android_match_refresh(float fps)
{
	float to = 0.0f;
	withJava([&](JNIEnv *env, jobject activity, jclass type) {
		if (const jmethodID m = env->GetMethodID(type, "matchRefresh", "(F)F")) {
			to = env->CallFloatMethod(activity, m, static_cast<jfloat>(fps));
		}
	});
	return to;
}

float android_refresh_rate()
{
	float rate = 0.0f;
	withJava([&](JNIEnv *env, jobject activity, jclass type) {
		if (const jmethodID m = env->GetMethodID(type, "refreshRate", "()F")) {
			rate = env->CallFloatMethod(activity, m);
		}
	});
	return rate;
}

extern "C" const char *android_path(const char *path, char *out, unsigned long size)
{
	// the console's folders, inside this app's own
	if (path && !home.empty()) {
		if (std::strncmp(path, "/data/jf-", 9) == 0) {
			std::snprintf(out, size, "%s/%s", home.c_str(), path + 6);
			return out;
		}
		if (std::strncmp(path, "/app0", 5) == 0 && (path[5] == '/' || path[5] == 0)) {
			std::snprintf(out, size, "%s%s", home.c_str(), path);
			return out;
		}
	}
	return path;
}

// ---- platform.h ----

extern "C" {

void platform_init(const char *) {}

void say(const char *format, ...)
{
	char line[1024];
	va_list args;
	va_start(args, format);
	std::vsnprintf(line, sizeof(line), format, args);
	va_end(args);
	__android_log_write(ANDROID_LOG_INFO, "Mortalfin", line);
	const std::lock_guard<std::mutex> guard(logLock);
	if (logFile) {
		std::fprintf(logFile, "%9.3f %s\n", now_seconds(), line);
		std::fflush(logFile);
	}
}

double now_seconds(void)
{
	timespec t{};
	clock_gettime(CLOCK_MONOTONIC, &t);
	return static_cast<double>(t.tv_sec) + static_cast<double>(t.tv_nsec) / 1e9;
}

bool platform_remote(void) { return remoteInHand; }

double platform_sound_delay(void) { return soundDelay; }

int platform_play_pause(void)
{
	const int was = playPause;
	playPause = 0;
	return was;
}

void platform_keep_awake(bool on)
{
	static bool now = false;
	if (on != now) {
		now = on;
		ANativeActivity_setWindowFlags(app->activity, on ? AWINDOW_FLAG_KEEP_SCREEN_ON : 0, on ? 0 : AWINDOW_FLAG_KEEP_SCREEN_ON);
	}
}

bool pad_open(void) { return true; }

void pad_poll(struct pad *pad)
{
	readings.clear();
	pump();
	if (readings.empty()) {
		note();
	}
	const auto stick = [](std::uint8_t v) {
		const float f = (static_cast<float>(v) - 128.0f) / 127.0f;
		return std::fabs(f) < 0.16f ? 0.0f : std::clamp(f, -1.0f, 1.0f);
	};
	const std::uint32_t now = held | hat;
	pad->held = now;
	pad->pressed = now & ~lastHeld;
	lastHeld = now;
	pad->left_x = stick(leftX);
	pad->left_y = stick(leftY);
	pad->right_x = stick(rightX);
	pad->right_y = stick(rightY);
	pad->l2 = static_cast<float>(trigL) / 255.0f;
	pad->r2 = static_cast<float>(trigR) / 255.0f;
}

int pad_readings(const struct pad_reading **out)
{
	*out = readings.data();
	return static_cast<int>(readings.size());
}

uint32_t pad_players(void) { return 1; }
bool pad_player(int player, struct pad *pad)
{
	(void)player;
	std::memset(pad, 0, sizeof(*pad));
	return false;
}
int pad_player_readings(int player, const struct pad_reading **out)
{
	if (player == 0) {
		return pad_readings(out);
	}
	*out = nullptr;
	return 0;
}
void pad_vibrate(float, float) {}
void pad_player_vibrate(int, float, float) {}
void pad_light_bar(uint8_t, uint8_t, uint8_t) {}
void pad_player_light_bar(int, uint8_t, uint8_t, uint8_t) {}

bool audio_start(audio_fill_fn fill, void *user)
{
	if (audioThread.joinable() || !fill) {
		return false;
	}
	fillStereo = fill;
	fillUser = user;
	audioRunning = true;
	audioThread = std::thread(audioMain);
	return true;
}

void audio_stop(void)
{
	audioRunning = false;
	if (audioThread.joinable()) {
		audioThread.join();
	}
}

void audio_set_surround(audio_fill_fn fill8, audio_want_fn want, void *user)
{
	eightUser = user;
	fillEight = fill8;
	wantChannels = want;
}

} // extern "C"

void android_main(android_app *state)
{
	app = state;
	app->onAppCmd = onCommand;
	app->onInputEvent = onInput;
	home = app->activity->internalDataPath;
	mkdir(home.c_str(), 0700);
	if (app->activity->externalDataPath) {
		// Android/data/<package>/files/mortalfin.log: this start's, and the one before it
		const std::string log = std::string(app->activity->externalDataPath) + "/mortalfin.log";
		std::rename(log.c_str(), (log + ".old").c_str());
		logFile = std::fopen(log.c_str(), "w");
	}
	// What the program writes to standard error joins the log
	int ends[2];
	if (pipe(ends) == 0) {
		dup2(ends[1], STDERR_FILENO);
		dup2(ends[1], STDOUT_FILENO);
		close(ends[1]);
		setvbuf(stderr, nullptr, _IOLBF, 0);
		std::thread([fd = ends[0]] {
			if (std::FILE *f = fdopen(fd, "r")) {
				char line[1024];
				while (std::fgets(line, sizeof(line), f)) {
					line[std::strcspn(line, "\r\n")] = 0;
					if (line[0]) {
						say("%s", line);
					}
				}
			}
		}).detach();
	}
	say("Mortalfin %s for Android TV, Android API %d", JF_APP_VERSION, app->activity->sdkVersion);
	unpack();
	pump(); // until there is a window
	const int status = mortalfin_main();
	say("ended with %d", status);
	if (status != 0) {
		usleep(300000); // the log's last lines
	}
	android_on_window(nullptr, nullptr, nullptr);
	ANativeActivity_finish(app->activity);
	for (;;) { // the system says when it is done with the activity; pump then leaves
		windowUp = false;
		int events = 0;
		android_poll_source *source = nullptr;
		if (ALooper_pollOnce(2000, nullptr, &events, reinterpret_cast<void **>(&source)) >= 0 && source) {
			source->process(app, source);
		} else {
			leave();
		}
		if (app->destroyRequested) {
			leave();
		}
	}
}
