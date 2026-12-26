/* The console's hardware video decoder (sceVideodec2) for the film player: H.264 and HEVC (Main, Main10) up to 4K.
 * One decoder per film, used from the video thread only. A film it cannot take stays with the software decoder.
 * Every log line starts with HWDEC. */
#pragma once

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/frame.h>
}

#include <memory>

namespace jfhw
{
// A picture the decoder keeps and puts on the display itself, behind the program's own drawing (Android). The console's
// decoder gives pixels instead and never makes one. Let go of without show(), it is never seen.
struct Picture
{
	virtual ~Picture() = default;
	virtual void show(double at) = 0; // on now_seconds()'s clock
};

// When the display shows its next frames: for giving the decoder's own pictures their times. Used on one thread only.
class Beat
{
public:
	Beat();
	~Beat();
	Beat(const Beat &) = delete;
	Beat &operator=(const Beat &) = delete;
	void wait(int ms);
	double last() const;   // on now_seconds()'s clock
	double period() const; // seconds, 0 while unknown

private:
	struct Impl;
	Impl *impl_;
};

class Decoder
{
public:
	Decoder();
	~Decoder();
	Decoder(const Decoder &) = delete;
	Decoder &operator=(const Decoder &) = delete;

	// Brings the decoder up for the stream ctx describes. false: use the software decoder (the reason is in klog).
	bool open(const AVCodecContext *ctx);
	bool active() const;
	// One compressed packet; a null packet means the end of the file and drains what is still inside.
	// false: the decoder has failed and the software decoder must take over.
	bool send(const AVPacket *pkt);
	// The next picture in display order, as an NV12 (8-bit) or P010 (10-bit) frame whose planes stay in the decoder's
	// memory until eight more pictures have come out. true: *fr is filled.
	bool receive(AVFrame *fr);
	// A seek: forget everything in flight and start again at the next key frame.
	void flush();
	void close();

	// The decoder had to start afresh (Android: another app was in front): the film must seek to where it is.
	bool takeRestart();
	// The picture in a frame from receive(), when it is one the decoder shows itself; else null
	static std::shared_ptr<Picture> pictureOf(const AVFrame *fr);
	bool dolbyVision() const; // the picture goes out as Dolby Vision
	// Asks for a refresh rate that suits the film (0: the usual one again). The rate the display is changing to, 0 when it stays.
	static double matchRefresh(double fps);
	static double refreshRate();
	// Whether a decoder chip here takes this codec (FFmpeg's name for it) at this size and depth
	static bool takes(const char *codec, int width, int height, int bits);
	static bool takesDolby(); // Dolby Vision, decoder and display both
	static bool displayTakesHdr(); // of those pictures: HDR10 reaches the display as it is

private:
	struct Impl;
	Impl *impl_;
};
} // namespace jfhw
