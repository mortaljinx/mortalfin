// jfpass on Android: an AudioTrack with an encoded format, by way of the activity (the system's C interface has none here).
// SPDX-License-Identifier: GPL-3.0-or-later
#include "jf_pass.h"
#include "platform.h"
#include "platform_android.h"

#include <jni.h>

#include <atomic>
#include <cstring>

#include <unistd.h>

namespace
{
// bits 0-5 are jfpass::Codec's; these say which carriers of IEC 61937 bursts the output opens
constexpr int kStereo48 = 64, kStereo192 = 128, kEight192 = 256;
std::atomic<int> lastAnswer{ 0 };

int ask()
{
	int bits = 0;
	android_with_java([&](JNIEnv *env, jobject activity, jclass type) {
		if (const jmethodID m = env->GetMethodID(type, "soundFormats", "()I")) {
			bits = env->CallIntMethod(activity, m);
		}
	});
	return bits;
}
} // namespace

namespace jfpass
{

int formats()
{
	int bits = ask();
	// The answer is empty for a moment while the display changes mode, as it does after a film
	for (int i = 0; i < 8 && (bits & 63) == 0 && (lastAnswer & 63) != 0; i++) {
		usleep(250000);
		bits = ask();
	}
	lastAnswer = bits;
	say("SOUND: the output takes:%s%s%s%s%s%s%s; bursts:%s%s%s%s", bits & ac3 ? " Dolby Digital" : "", bits & eac3 ? " Dolby Digital Plus" : "",
		bits & atmos ? " (with Atmos)" : "", bits & truehd ? " TrueHD" : "", bits & dts ? " DTS" : "", bits & dtshd ? " DTS-HD" : "",
		bits & 63 ? "" : " PCM only", bits & kStereo48 ? " 48 kHz x2" : "", bits & kStereo192 ? " 192 kHz x2" : "",
		bits & kEight192 ? " 192 kHz x8" : "", bits & (kStereo48 | kStereo192 | kEight192) ? "" : " none");
	return bits & 63;
}

bool takesBursts(Codec codec)
{
	return (lastAnswer & (codec == truehd || codec == dtshd ? kEight192 : codec == eac3 || codec == atmos ? kStereo192 : kStereo48)) != 0;
}

struct Sink::Impl {
	JavaVM *vm{ nullptr };
	JNIEnv *env{ nullptr };
	jobject activity{ nullptr };
	jmethodID open{ nullptr }, write{ nullptr }, control{ nullptr }, time{ nullptr };
	jlongArray times{ nullptr };
	jobject buffer{ nullptr };
	std::uint8_t *room{ nullptr };
	static constexpr int kRoom = 128 * 1024;
	bool attached{ false }, up{ false };
	int rate{ 48000 };

	bool fine()
	{
		if (env->ExceptionCheck()) {
			env->ExceptionDescribe();
			env->ExceptionClear();
			return false;
		}
		return true;
	}
};

Sink::Sink() : impl_(new Impl())
{
	Impl &s = *impl_;
	s.vm = android_vm();
	if (s.vm->GetEnv(reinterpret_cast<void **>(&s.env), JNI_VERSION_1_6) != JNI_OK) {
		s.attached = s.vm->AttachCurrentThread(&s.env, nullptr) == JNI_OK;
		if (!s.attached) {
			s.env = nullptr;
			return;
		}
	}
	s.activity = s.env->NewGlobalRef(android_activity());
	const jclass type = s.env->GetObjectClass(s.activity);
	s.open = s.env->GetMethodID(type, "soundOpen", "(IIII)Z");
	s.write = s.env->GetMethodID(type, "soundWrite", "(Ljava/nio/ByteBuffer;I)I");
	s.control = s.env->GetMethodID(type, "soundControl", "(I)V");
	s.time = s.env->GetMethodID(type, "soundTime", "([J)V");
	s.env->DeleteLocalRef(type);
	const jlongArray t = s.env->NewLongArray(3);
	s.times = static_cast<jlongArray>(s.env->NewGlobalRef(t));
	s.env->DeleteLocalRef(t);
	s.room = new std::uint8_t[Impl::kRoom];
	const jobject b = s.env->NewDirectByteBuffer(s.room, Impl::kRoom);
	s.buffer = s.env->NewGlobalRef(b);
	s.env->DeleteLocalRef(b);
	s.fine();
}

Sink::~Sink()
{
	Impl &s = *impl_;
	if (s.env) {
		close();
		s.env->DeleteGlobalRef(s.buffer);
		s.env->DeleteGlobalRef(s.times);
		s.env->DeleteGlobalRef(s.activity);
		if (s.attached) {
			s.vm->DetachCurrentThread();
		}
	}
	delete[] s.room;
	delete impl_;
}

bool Sink::open(Codec codec, bool bursts)
{
	Impl &s = *impl_;
	if (!s.env || !s.open) {
		return false;
	}
	close();
	// the ordinary output must be shut first: HDMI carries one or the other
	for (int i = 0; i < 200 && !android_sound_off(); i++) {
		usleep(5000);
	}
	// AudioFormat's numbers: ENCODING_AC3 5, E_AC3 6, DTS 7, DTS_HD 8, IEC61937 13, DOLBY_TRUEHD 14, E_AC3_JOC 18
	const bool eight = codec == truehd || codec == dtshd;
	int encoding = 13, mask = eight ? 0x18fc : 0xc; // CHANNEL_OUT_7POINT1_SURROUND, CHANNEL_OUT_STEREO
	s.rate = codec == ac3 || codec == dts ? 48000 : 192000;
	int bytes = static_cast<int>(burstRate(codec));
	if (!bursts) {
		encoding = codec == ac3 ? 5 : codec == eac3 ? 6 : codec == atmos ? 18 : codec == dts ? 7 : codec == dtshd ? 8 : 14;
		mask = eight ? 0x18fc : 0xfc; // 7.1, 5.1
		s.rate = 48000;
		bytes = codec == ac3 ? 80000 : codec == dts ? 192000 : eight ? 2250000 : 768000; // the most a second of it can be
	}
	s.up = s.env->CallBooleanMethod(s.activity, s.open, encoding, s.rate, mask, bytes);
	return s.fine() && s.up;
}

void Sink::close()
{
	Impl &s = *impl_;
	if (s.up) {
		s.env->CallVoidMethod(s.activity, s.control, 3);
		s.fine();
		s.up = false;
	}
}

int Sink::write(const std::uint8_t *data, int size)
{
	Impl &s = *impl_;
	if (!s.up) {
		return -1;
	}
	const int n = size < Impl::kRoom ? size : Impl::kRoom;
	std::memcpy(s.room, data, static_cast<size_t>(n));
	const int r = s.env->CallIntMethod(s.activity, s.write, s.buffer, n);
	if (!s.fine() || r < 0) {
		say("SOUND: the output went away (%d)", r);
		return -1;
	}
	return r;
}

void Sink::play(bool on)
{
	if (impl_->up) {
		impl_->env->CallVoidMethod(impl_->activity, impl_->control, on ? 1 : 0);
		impl_->fine();
	}
}

void Sink::flush()
{
	if (impl_->up) {
		impl_->env->CallVoidMethod(impl_->activity, impl_->control, 2);
		impl_->fine();
	}
}

bool Sink::heard(double *seconds, double *at)
{
	Impl &s = *impl_;
	if (!s.up) {
		return false;
	}
	s.env->CallVoidMethod(s.activity, s.time, s.times);
	if (!s.fine()) {
		return false;
	}
	jlong v[3] = {};
	s.env->GetLongArrayRegion(s.times, 0, 3, v);
	if (v[1] > 0) { // the frame heard, and when
		*seconds = static_cast<double>(v[0]) / s.rate;
		*at = static_cast<double>(v[1]) / 1e9;
		return true;
	}
	if (v[2] > 0) { // only how far it has got
		*seconds = static_cast<double>(v[2]) / s.rate;
		*at = now_seconds();
		return true;
	}
	return false;
}

bool Sink::inFront() const { return android_in_front(); }

} // namespace jfpass
