// Everything that talks to the PS5's own system modules, standing in on every other system (the Linux reference build and
// the Android port): no hardware decoder yet, so films use FFmpeg's; no HDR output switch; no start-up probes.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "jf_hdrlab.h"
#include "jf_hwdec.h"

#include <cmath>

#if !defined(JF_ANDROID) // android/video_codec.cpp has the real one
namespace jfhw
{
struct Decoder::Impl
{
};
Decoder::Decoder() : impl_(nullptr) {}
Decoder::~Decoder() {}
bool Decoder::open(const AVCodecContext *) { return false; }
bool Decoder::active() const { return false; }
bool Decoder::send(const AVPacket *) { return false; }
bool Decoder::receive(AVFrame *) { return false; }
void Decoder::flush() {}
void Decoder::close() {}
bool Decoder::takeRestart() { return false; }
std::shared_ptr<Picture> Decoder::pictureOf(const AVFrame *) { return nullptr; }
bool Decoder::dolbyVision() const { return false; }
double Decoder::matchRefresh(double) { return 0.0; }
double Decoder::refreshRate() { return 0.0; }
struct Beat::Impl
{
};
Beat::Beat() : impl_(nullptr) {}
Beat::~Beat() {}
void Beat::wait(int) {}
double Beat::last() const { return 0.0; }
double Beat::period() const { return 0.0; }
bool Decoder::displayTakesHdr() { return false; }
bool Decoder::takes(const char *, int, int, int) { return false; }
bool Decoder::takesDolby() { return false; }
} // namespace jfhw
#endif

extern "C" {
bool jfhdr_wanted(void) { return false; }
int jfhdr_findHandle(void) { return -1; }
bool jfhdr_setOutput(int, bool, std::uint32_t, std::uint32_t) { return false; }
void jfhdr_logStatus(int, const char *) {}
void jfhdr_fill(std::uint32_t *, std::uint32_t, std::uint32_t, int) {}
const char *jfhdr_variantName(int) { return ""; }
double jfhdr_pqEncode(double nits)
{
	const double y = std::pow(std::fmax(nits, 0.0) / 10000.0, 0.1593017578125);
	return std::pow((0.8359375 + 18.8515625 * y) / (1.0 + 18.6875 * y), 78.84375);
}
int jf_vdec_probe(void) { return 0; }
int jf_audio_probe(void) { return 0; }
}

// The film player's compressed (bitstream) output is the console's AudioOutEx: refused here, so sound is decoded to PCM.
// The player declares these itself; only the C names matter.
extern "C" {
int sceAudioOutExConfigureOutput(...) { return -1; }
int sceAudioOutExClose(...) { return -1; }
int sceAudioOutOutput(...) { return -1; }
int sceAudioOutExOpen(...) { return -1; }
int sceAudioOutSysGetHdmiMonitorInfo(...) { return -1; }
}
