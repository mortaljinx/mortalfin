// jfhw::Decoder on Android: the device's video decoder (MediaCodec), drawing straight into the SurfaceView behind the
// program's window. A "picture" here is only a claim on one of the decoder's output buffers; showing it hands the buffer
// to the display at a given time. Every log line starts with HWDEC.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "jf_hwdec.h"
#include "platform.h"
#include "platform_android.h"

#include <android/choreographer.h>
#include <android/looper.h>
#include <android/native_window_jni.h>
#include <jni.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaFormat.h>

extern "C" {
#include <libavcodec/bsf.h>
#include <libavutil/dovi_meta.h>
#include <libavutil/mastering_display_metadata.h>
#include <libavutil/pixdesc.h>
}

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <unistd.h>

namespace
{

// ---- the decoder's end of it, shared with the pictures it has handed out ----
struct Core {
	std::mutex m;
	AMediaCodec *codec{ nullptr };
	unsigned epoch{ 0 }; // a flush or a stop takes every output buffer back
	bool lost{ false };  // the surface went away, and the decoder with it

	void stopLocked()
	{
		epoch++;
		if (codec) {
			AMediaCodec_stop(codec);
			AMediaCodec_delete(codec);
			codec = nullptr;
		}
	}
};

std::mutex surfaceLock; // taken before a Core's
std::condition_variable surfaceCv;
ANativeWindow *surface = nullptr;
std::weak_ptr<Core> current; // the decoder drawing into it

struct CodecPicture final : jfhw::Picture {
	std::shared_ptr<Core> core;
	unsigned epoch{ 0 };
	size_t index{ 0 };
	bool done{ false };

	void show(double at) override
	{
		const std::lock_guard<std::mutex> guard(core->m);
		if (!done && core->codec && core->epoch == epoch) {
			AMediaCodec_releaseOutputBufferAtTime(core->codec, index, static_cast<int64_t>(at * 1e9));
		}
		done = true;
	}
	~CodecPicture() override
	{
		const std::lock_guard<std::mutex> guard(core->m);
		if (!done && core->codec && core->epoch == epoch) {
			AMediaCodec_releaseOutputBuffer(core->codec, index, false);
		}
	}
};

void putHdr(AMediaFormat *f, const AVCodecContext *ctx)
{
	const auto side = [&](AVPacketSideDataType type) -> const std::uint8_t * {
		const AVPacketSideData *sd = av_packet_side_data_get(ctx->coded_side_data, ctx->nb_coded_side_data, type);
		return sd ? sd->data : nullptr;
	};
	const auto *master = reinterpret_cast<const AVMasteringDisplayMetadata *>(side(AV_PKT_DATA_MASTERING_DISPLAY_METADATA));
	const auto *light = reinterpret_cast<const AVContentLightMetadata *>(side(AV_PKT_DATA_CONTENT_LIGHT_LEVEL));
	if (!master && !light) {
		return; // the decoder reads what is in the stream itself
	}
	std::uint8_t info[25] = {};
	const auto put = [&](int at, double v) {
		const auto n = static_cast<std::uint16_t>(std::clamp(v + 0.5, 0.0, 65535.0));
		info[at] = static_cast<std::uint8_t>(n & 0xFF);
		info[at + 1] = static_cast<std::uint8_t>(n >> 8);
	};
	if (master && master->has_primaries) {
		for (int c = 0; c < 3; c++) {
			put(1 + c * 4, av_q2d(master->display_primaries[c][0]) * 50000.0);
			put(3 + c * 4, av_q2d(master->display_primaries[c][1]) * 50000.0);
		}
		put(13, av_q2d(master->white_point[0]) * 50000.0);
		put(15, av_q2d(master->white_point[1]) * 50000.0);
	}
	if (master && master->has_luminance) {
		put(17, av_q2d(master->max_luminance));
		put(19, av_q2d(master->min_luminance) * 10000.0);
	}
	if (light) {
		put(21, light->MaxCLL);
		put(23, light->MaxFALL);
	}
	AMediaFormat_setBuffer(f, "hdr-static-info", info, sizeof(info));
}

} // namespace

extern "C" JNIEXPORT void JNICALL Java_io_github_mortaljinx_mortalfin_MortalfinActivity_videoSurface(JNIEnv *env, jclass, jobject s)
{
	const std::lock_guard<std::mutex> guard(surfaceLock);
	if (const std::shared_ptr<Core> core = current.lock()) {
		const std::lock_guard<std::mutex> inner(core->m);
		if (core->codec) {
			core->stopLocked();
			core->lost = true;
		}
	}
	if (surface) {
		ANativeWindow_release(surface);
		surface = nullptr;
	}
	if (s) {
		surface = ANativeWindow_fromSurface(env, s);
	}
	surfaceCv.notify_all();
}

namespace jfhw
{

static const char *mimeOf(AVCodecID id)
{
	switch (id) {
	case AV_CODEC_ID_H264: return "video/avc";
	case AV_CODEC_ID_HEVC: return "video/hevc";
	case AV_CODEC_ID_AV1: return "video/av01";
	case AV_CODEC_ID_VP9: return "video/x-vnd.on2.vp9";
	case AV_CODEC_ID_VP8: return "video/x-vnd.on2.vp8";
	case AV_CODEC_ID_MPEG2VIDEO: return "video/mpeg2";
	case AV_CODEC_ID_MPEG4: return "video/mp4v-es";
	case AV_CODEC_ID_VC1: return "video/wvc1";
	default: return nullptr;
	}
}

struct Decoder::Impl {
	std::shared_ptr<Core> core{ std::make_shared<Core>() };
	AVCodecContext *ctx{ nullptr }; // a copy: what a new decoder must be told
	AVBSFContext *bsf{ nullptr };
	AVPacket *filtered{ nullptr };
	std::deque<AVPacket *> waiting; // not yet taken by the decoder
	bool endWaiting{ false }, ending{ false }; // the end of the file: to be sent; sent, and its last pictures still inside
	struct Out {
		size_t index;
		int64_t us;
	};
	std::deque<Out> ready;
	std::map<int64_t, int64_t> times; // microseconds given to the decoder -> the stream's own time
	bool open{ false }, failed{ false }, restarted{ false };
	bool dolby{ false }, noDolby{ false }; // the Dolby Vision decoder has it; it was tried and gave nothing
	long long sent{ 0 }, got{ 0 };

	~Impl() { shut(); }

	void drop()
	{
		for (AVPacket *&p : waiting) {
			av_packet_free(&p);
		}
		waiting.clear();
		ready.clear();
		times.clear();
		endWaiting = ending = false;
		sent = got = 0;
	}

	void shut()
	{
		{
			const std::lock_guard<std::mutex> guard(core->m);
			core->stopLocked();
		}
		drop();
		av_bsf_free(&bsf);
		av_packet_free(&filtered);
		avcodec_free_context(&ctx);
		open = false;
	}

	// The two that MediaCodec wants told apart from what the file carries: a VC-1 sequence header sits somewhere in it
	void codecData(AMediaFormat *f, const std::uint8_t *extra, int size) const
	{
		if (ctx->codec_id == AV_CODEC_ID_VC1) {
			int at = 0;
			while (at + 4 <= size && !(extra[at] == 0 && extra[at + 1] == 0 && extra[at + 2] == 1 && extra[at + 3] == 0x0F)) {
				at++;
			}
			if (at + 4 > size) {
				return; // it comes with the pictures
			}
			extra += at;
			size -= at;
		}
		AMediaFormat_setBuffer(f, "csd-0", extra, static_cast<size_t>(size));
	}

	bool startAs(const char *mime, int dolbyProfile, const char *decoder = nullptr)
	{
		std::unique_lock<std::mutex> guard(surfaceLock);
		if (!surfaceCv.wait_for(guard, std::chrono::seconds(2), [] { return surface != nullptr; })) {
			say("HWDEC: there is no surface to draw on");
			return false;
		}
		AMediaCodec *codec = decoder && *decoder ? AMediaCodec_createCodecByName(decoder) : AMediaCodec_createDecoderByType(mime);
		if (!codec) {
			say("HWDEC: no decoder here for %s", mime);
			return false;
		}
		AMediaFormat *f = AMediaFormat_new();
		AMediaFormat_setString(f, "mime", mime);
		AMediaFormat_setInt32(f, "width", ctx->width);
		AMediaFormat_setInt32(f, "height", ctx->height);
		AMediaFormat_setInt32(f, "max-input-size", std::max(2 << 20, ctx->width * ctx->height * 3 / 4));
		AMediaFormat_setInt32(f, "priority", 0);
		if (ctx->framerate.num > 0 && ctx->framerate.den > 0) {
			AMediaFormat_setFloat(f, "frame-rate", static_cast<float>(av_q2d(ctx->framerate)));
		}
		if (dolbyProfile > 0) {
			AMediaFormat_setInt32(f, "profile", 1 << dolbyProfile);
		}
		const AVCodecParameters *par = bsf ? bsf->par_out : nullptr;
		const std::uint8_t *extra = par ? par->extradata : ctx->extradata;
		const int extraSize = par ? par->extradata_size : ctx->extradata_size;
		if (extra && extraSize > 0 && ctx->codec_id != AV_CODEC_ID_VP9 && ctx->codec_id != AV_CODEC_ID_VP8) {
			codecData(f, extra, extraSize);
		}
		const bool pq = ctx->color_trc == AVCOL_TRC_SMPTE2084, hlg = ctx->color_trc == AVCOL_TRC_ARIB_STD_B67;
		if (pq || hlg) {
			AMediaFormat_setInt32(f, "color-standard", 6); // BT.2020
			AMediaFormat_setInt32(f, "color-transfer", pq ? 6 : 7);
			AMediaFormat_setInt32(f, "color-range", ctx->color_range == AVCOL_RANGE_JPEG ? 1 : 2);
			if (pq) {
				putHdr(f, ctx);
			}
		}
		media_status_t r = AMediaCodec_configure(codec, f, surface, nullptr, 0);
		if (r == AMEDIA_OK) {
			r = AMediaCodec_start(codec);
		}
		AMediaFormat_delete(f);
		char *name = nullptr;
		AMediaCodec_getName(codec, &name);
		say("HWDEC: %s, %s, %dx%d%s: %s", name ? name : "?", mime, ctx->width, ctx->height, pq ? " HDR10" : hlg ? " HLG" : "",
			r == AMEDIA_OK ? "started" : "refused");
		if (name) {
			AMediaCodec_releaseName(codec, name);
		}
		if (r != AMEDIA_OK) {
			AMediaCodec_delete(codec);
			return false;
		}
		const std::lock_guard<std::mutex> inner(core->m);
		core->epoch++;
		core->codec = codec;
		core->lost = false;
		current = core;
		return true;
	}

	bool start()
	{
		const char *mime = mimeOf(ctx->codec_id);
		if (!mime) {
			say("HWDEC: %s is not one it takes", avcodec_get_name(ctx->codec_id));
			return false;
		}
		const AVPixFmtDescriptor *shape = av_pix_fmt_desc_get(ctx->pix_fmt);
		const int bits = shape ? shape->comp[0].depth : 8;
		if (shape && (shape->log2_chroma_w != 1 || shape->log2_chroma_h != 1)) {
			say("HWDEC: %s is not a kind of picture these decoders take", shape->name);
			return false;
		}
		// The list says which chip takes it. "?": there is one, but not for this size or depth by its own account
		const std::string found = android_video_decoder(mime, ctx->width, ctx->height, bits);
		const bool sure = !found.empty() && found[0] != '?';
		say("HWDEC: %s %dx%d %d-bit: %s", avcodec_get_name(ctx->codec_id), ctx->width, ctx->height, bits, found.empty() ? "no decoder chip" : found.c_str());
		// Lists have been wrong about sizes for the everyday kinds: those are tried. Of the others only a plain yes will do
		const bool everyday = ctx->codec_id == AV_CODEC_ID_HEVC || ctx->codec_id == AV_CODEC_ID_VP9 || (ctx->codec_id == AV_CODEC_ID_H264 && bits <= 8);
		dolby = false;
		// Profile 5 has no ordinary picture in it: only a Dolby Vision decoder gets its colours right
		if (ctx->codec_id == AV_CODEC_ID_HEVC) {
			if (const AVPacketSideData *sd = av_packet_side_data_get(ctx->coded_side_data, ctx->nb_coded_side_data, AV_PKT_DATA_DOVI_CONF)) {
				const auto *dv = reinterpret_cast<const AVDOVIDecoderConfigurationRecord *>(sd->data);
				const bool display = (android_display_hdr() & 2) != 0;
				say("HWDEC: Dolby Vision profile %d, the display %s it", dv->dv_profile, display ? "takes" : "does not take");
				if (!noDolby && (dv->dv_profile == 5 || ((dv->dv_profile == 7 || dv->dv_profile == 8) && display)) &&
					startAs("video/dolby-vision", dv->dv_profile)) {
					dolby = true;
					return true;
				}
			}
		}
		return sure ? startAs(mime, 0, found.c_str()) : everyday && !found.empty() && startAs(mime, 0, found.c_str() + 1);
	}

	// Gives the decoder what it will take, and collects what it has finished. Never waits: the screen needs the lock too.
	void pump()
	{
		const std::lock_guard<std::mutex> guard(core->m);
		if (!core->codec || failed) {
			return;
		}
		while (!waiting.empty() || endWaiting) {
			const ssize_t in = AMediaCodec_dequeueInputBuffer(core->codec, 0);
			if (in < 0) {
				if (in != AMEDIACODEC_INFO_TRY_AGAIN_LATER) {
					say("HWDEC: input: error %d", static_cast<int>(in));
					failed = true;
				}
				break;
			}
			if (waiting.empty()) {
				AMediaCodec_queueInputBuffer(core->codec, static_cast<size_t>(in), 0, 0, 0, AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM);
				endWaiting = false;
				ending = true;
				break;
			}
			AVPacket *p = waiting.front();
			waiting.pop_front();
			size_t room = 0;
			std::uint8_t *to = AMediaCodec_getInputBuffer(core->codec, static_cast<size_t>(in), &room);
			const bool fits = to && static_cast<size_t>(p->size) <= room;
			if (fits) {
				std::memcpy(to, p->data, static_cast<size_t>(p->size));
			} else {
				say("HWDEC: a packet of %d bytes does not fit in %zu", p->size, room);
				failed = true;
			}
			const int64_t own = p->pts != AV_NOPTS_VALUE ? p->pts : p->dts;
			const int64_t us = own != AV_NOPTS_VALUE ? av_rescale_q(own, ctx->pkt_timebase, AVRational{ 1, 1000000 }) : 0;
			times[us] = own;
			AMediaCodec_queueInputBuffer(core->codec, static_cast<size_t>(in), 0, fits ? static_cast<size_t>(p->size) : 0,
				static_cast<uint64_t>(us), 0);
			sent++;
			av_packet_free(&p);
		}
		for (;;) {
			AMediaCodecBufferInfo info{};
			const ssize_t out = AMediaCodec_dequeueOutputBuffer(core->codec, &info, 0);
			if (out >= 0) {
				if (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) {
					AMediaCodec_releaseOutputBuffer(core->codec, static_cast<size_t>(out), false);
					ending = false;
					break;
				}
				if (got++ == 0) {
					say("HWDEC: the first picture is out, after %lld packets", sent);
				}
				ready.push_back({ static_cast<size_t>(out), info.presentationTimeUs });
			} else if (out == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED || out == AMEDIACODEC_INFO_OUTPUT_BUFFERS_CHANGED) {
				if (out == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) {
					AMediaFormat *f = AMediaCodec_getOutputFormat(core->codec);
					say("HWDEC: %s", AMediaFormat_toString(f));
					AMediaFormat_delete(f);
				}
			} else {
				if (out != AMEDIACODEC_INFO_TRY_AGAIN_LATER) {
					say("HWDEC: output: error %d", static_cast<int>(out));
					failed = true;
				}
				break;
			}
		}
	}
};

Decoder::Decoder() : impl_(new Impl()) {}
Decoder::~Decoder() { delete impl_; }

bool Decoder::open(const AVCodecContext *ctx)
{
	close();
	Impl &d = *impl_;
	if (const std::string off = "/data/jf-hw-off"; access(off.c_str(), F_OK) == 0) {
		say("HWDEC: %s exists, decoding in software", off.c_str());
		return false;
	}
	AVCodecParameters *par = avcodec_parameters_alloc();
	d.ctx = avcodec_alloc_context3(nullptr);
	d.filtered = av_packet_alloc();
	bool good = par && d.ctx && d.filtered && avcodec_parameters_from_context(par, ctx) >= 0 &&
		avcodec_parameters_to_context(d.ctx, par) >= 0;
	if (good) {
		d.ctx->pkt_timebase = ctx->pkt_timebase.num > 0 ? ctx->pkt_timebase : AVRational{ 1, 1000 };
		d.ctx->framerate = ctx->framerate;
		const char *name = ctx->codec_id == AV_CODEC_ID_H264 ? "h264_mp4toannexb" : ctx->codec_id == AV_CODEC_ID_HEVC ? "hevc_mp4toannexb"
			: ctx->codec_id == AV_CODEC_ID_MPEG4 ? "mpeg4_unpack_bframes" : nullptr;
		if (name) { // MP4 and MKV keep the sizes of the pieces in front of them; the decoder wants start codes
			const AVBitStreamFilter *filter = av_bsf_get_by_name(name);
			good = filter && av_bsf_alloc(filter, &d.bsf) >= 0 && avcodec_parameters_copy(d.bsf->par_in, par) >= 0;
			if (good) {
				d.bsf->time_base_in = d.ctx->pkt_timebase;
				good = av_bsf_init(d.bsf) >= 0;
			}
		}
	}
	avcodec_parameters_free(&par);
	d.failed = d.restarted = d.noDolby = false;
	d.open = good && d.start();
	if (d.open) {
		double aspect = static_cast<double>(d.ctx->width) / std::max(1, d.ctx->height);
		if (d.ctx->sample_aspect_ratio.num > 0 && d.ctx->sample_aspect_ratio.den > 0) {
			aspect *= av_q2d(d.ctx->sample_aspect_ratio);
		}
		android_video_shape(static_cast<float>(aspect));
	} else {
		d.shut();
	}
	return d.open;
}

bool Decoder::active() const { return impl_->open; }

bool Decoder::send(const AVPacket *pkt)
{
	Impl &d = *impl_;
	if (!d.open || d.failed) {
		return false;
	}
	bool lost;
	{
		const std::lock_guard<std::mutex> guard(d.core->m);
		lost = d.core->lost;
	}
	if (lost) { // another app was in front
		d.drop();
		{
			const std::lock_guard<std::mutex> guard(surfaceLock);
			if (!surface) {
				return true; // still is
			}
		}
		if (!d.start()) {
			return false;
		}
		if (d.bsf) {
			av_bsf_flush(d.bsf);
		}
		d.restarted = true;
		return true;
	}
	if (!pkt) {
		d.endWaiting = true;
	} else if (!d.bsf) {
		if (AVPacket *p = av_packet_clone(pkt)) {
			d.waiting.push_back(p);
		}
	} else if (av_packet_ref(d.filtered, pkt) >= 0) {
		if (av_bsf_send_packet(d.bsf, d.filtered) < 0) {
			av_packet_unref(d.filtered);
		}
		while (av_bsf_receive_packet(d.bsf, d.filtered) >= 0) {
			if (AVPacket *p = av_packet_clone(d.filtered)) {
				d.waiting.push_back(p);
			}
			av_packet_unref(d.filtered);
		}
	}
	d.pump();
	// the decoder is full: wait until it has room, or a picture for whoever called
	for (int i = 0; i < 700 && d.waiting.size() > 2 && d.ready.empty() && !d.failed; i++) {
		usleep(3000);
		d.pump();
		const std::lock_guard<std::mutex> guard(d.core->m);
		if (d.core->lost) {
			break;
		}
	}
	if (d.dolby && ((d.got == 0 && d.sent > 90) || d.failed)) {
		say("HWDEC: the Dolby Vision decoder gives nothing, going on with the HDR10 picture");
		{
			const std::lock_guard<std::mutex> guard(d.core->m);
			d.core->stopLocked();
		}
		d.drop();
		d.noDolby = true;
		d.failed = false;
		if (!d.start()) {
			return false;
		}
		if (d.bsf) {
			av_bsf_flush(d.bsf);
		}
		d.restarted = true;
		return true;
	}
	if (d.got == 0 && d.sent > 200) {
		say("HWDEC: %lld packets in and no picture", d.sent);
		d.failed = true;
	}
	return !d.failed;
}

bool Decoder::takeRestart()
{
	const bool was = impl_->restarted;
	impl_->restarted = false;
	return was;
}

bool Decoder::receive(AVFrame *fr)
{
	Impl &d = *impl_;
	if (!d.open) {
		return false;
	}
	if (d.ready.empty()) {
		d.pump();
		for (int i = 0; i < 100 && (d.endWaiting || d.ending) && d.ready.empty() && !d.failed; i++) {
			usleep(5000);
			d.pump();
		}
	}
	if (d.ready.empty()) {
		return false;
	}
	const Impl::Out out = d.ready.front();
	d.ready.pop_front();
	auto *box = new std::shared_ptr<Picture>;
	{
		auto pic = std::make_shared<CodecPicture>();
		const std::lock_guard<std::mutex> guard(d.core->m);
		pic->core = d.core;
		pic->epoch = d.core->epoch;
		pic->index = out.index;
		if (!d.core->codec) {
			pic->done = true;
		}
		*box = pic;
	}
	av_frame_unref(fr);
	fr->buf[0] = av_buffer_create(reinterpret_cast<std::uint8_t *>(box), sizeof(*box),
		[](void *, std::uint8_t *data) { delete reinterpret_cast<std::shared_ptr<Picture> *>(data); }, nullptr, 0);
	fr->data[0] = reinterpret_cast<std::uint8_t *>(box);
	fr->format = AV_PIX_FMT_MEDIACODEC;
	fr->width = d.ctx->width;
	fr->height = d.ctx->height;
	fr->sample_aspect_ratio = d.ctx->sample_aspect_ratio;
	fr->color_trc = d.ctx->color_trc;
	fr->best_effort_timestamp = AV_NOPTS_VALUE;
	if (const auto at = d.times.find(out.us); at != d.times.end()) {
		fr->best_effort_timestamp = at->second;
		d.times.erase(d.times.begin(), at); // decoded in order: nothing earlier is still to come
		d.times.erase(at);
	}
	return true;
}

void Decoder::flush()
{
	Impl &d = *impl_;
	d.drop();
	if (d.bsf) {
		av_bsf_flush(d.bsf);
	}
	const std::lock_guard<std::mutex> guard(d.core->m);
	if (d.core->codec) {
		d.core->epoch++;
		if (AMediaCodec_flush(d.core->codec) != AMEDIA_OK) {
			say("HWDEC: flush failed");
			d.failed = true;
		}
	}
}

void Decoder::close() { impl_->shut(); }

std::shared_ptr<Picture> Decoder::pictureOf(const AVFrame *fr)
{
	return fr->format == AV_PIX_FMT_MEDIACODEC && fr->data[0] ? *reinterpret_cast<const std::shared_ptr<Picture> *>(fr->data[0]) : nullptr;
}

bool Decoder::dolbyVision() const { return impl_->open && impl_->dolby; }

double Decoder::matchRefresh(double fps)
{
	const float to = android_match_refresh(static_cast<float>(fps));
	if (fps > 0.0) {
		say("HWDEC: %.3f pictures a second, the display %s %.3f Hz", fps, to > 0.0f ? "goes to" : "stays at", to > 0.0f ? to : android_refresh_rate());
	}
	return to;
}

double Decoder::refreshRate() { return android_refresh_rate(); }

// The display's beat, from the system's own frame callbacks, heard on a thread of its own. On some devices a change of the
// HDMI mode (a film's refresh rate, HDR) loses a callback, and then none ever comes again on that thread: so a silent thread
// is replaced by another one. Until callbacks come, the display's stated rate gives the beat; pictures spaced evenly on that
// are still spaced evenly.
struct Ear { // one listening thread's
	AChoreographer *source{ nullptr };
	std::mutex m;
	double last{ 0.0 }, period{ 0.0 }, heard{ 0.0 };
	int odd{ 0 };
	long long ticks{ 0 };
	std::atomic<bool> stop{ false };

	static void tick(int64_t ns, void *user)
	{
		Ear &e = *static_cast<Ear *>(user);
		const double t = static_cast<double>(ns) / 1e9;
		{
			const std::lock_guard<std::mutex> guard(e.m);
			if (e.last > 0.0 && t > e.last) {
				const double gap = t - e.last;
				const double n = e.period > 0.0 ? std::round(gap / e.period) : 0.0;
				if (n >= 1.0 && std::fabs(gap / n - e.period) < e.period * 0.05) {
					e.period += (gap / n - e.period) * 0.05;
					e.odd = 0;
				} else if (gap < 0.06 && (e.period <= 0.0 || ++e.odd >= 4)) {
					e.period = gap; // another refresh rate
					e.odd = 0;
				}
			}
			e.last = t;
			e.heard = now_seconds();
			e.ticks++;
		}
		if (!e.stop) {
			AChoreographer_postFrameCallback64(e.source, tick, user);
		}
	}
	void listen(double rate)
	{
		{
			const std::lock_guard<std::mutex> guard(m);
			period = rate > 20.0 && rate < 250.0 ? 1.0 / rate : 0.0;
			heard = now_seconds();
		}
		ALooper_prepare(0);
		source = AChoreographer_getInstance();
		if (source) {
			AChoreographer_postFrameCallback64(source, tick, this);
		}
		while (!stop) {
			if (ALooper_pollOnce(50, nullptr, nullptr, nullptr) == ALOOPER_POLL_ERROR) {
				usleep(20000);
			}
		}
	}
};

struct Beat::Impl {
	std::thread keeper;
	std::atomic<bool> stop{ false };
	mutable std::mutex m;
	double last{ 0.0 }, period{ 0.0 };

	void run()
	{
		// An ear is left behind when its thread ends: a callback cannot be taken back, and would still point at it
		Ear *ear = nullptr;
		std::thread listener;
		const auto hang = [&] {
			if (listener.joinable()) {
				ear->stop = true;
				listener.join();
			}
		};
		const auto begin = [&](double rate) {
			hang();
			ear = new Ear();
			listener = std::thread([ear, rate] { ear->listen(rate); });
		};
		double rate = android_refresh_rate(), rateAt = now_seconds(), base = rateAt;
		int silent = 0, state = -1;
		begin(rate);
		while (!stop) {
			usleep(5000);
			const double now = now_seconds();
			double l, p, heard;
			long long ticks;
			{
				const std::lock_guard<std::mutex> guard(ear->m);
				l = ear->last;
				p = ear->period;
				heard = ear->heard > 0.0 ? ear->heard : now;
				ticks = ear->ticks;
			}
			if (now - rateAt > 1.0) {
				rateAt = now;
				rate = android_refresh_rate();
			}
			const bool hears = ticks > 3 && now - heard < 0.5 && p > 0.004 && p < 0.06;
			if (state != (hears ? 1 : 0) && (hears || now - heard > 0.5)) {
				state = hears ? 1 : 0;
				say(hears ? "BEAT: the display's own frames, %.3f Hz" : "BEAT: no frame callbacks; the display says %.3f Hz", hears ? 1.0 / p : rate);
			}
			{
				const std::lock_guard<std::mutex> guard(m);
				if (hears) {
					last = base = l;
					period = p;
				} else {
					last = base;
					period = rate > 20.0 && rate < 250.0 ? 1.0 / rate : 0.0;
				}
			}
			if (now - heard > (silent < 5 ? 1.0 : 10.0)) {
				silent++;
				say("BEAT: listening again (%d)", silent);
				begin(rate);
			}
		}
		hang();
	}
};

Beat::Beat() : impl_(new Impl())
{
	impl_->keeper = std::thread([this] { impl_->run(); });
}

Beat::~Beat()
{
	impl_->stop = true;
	impl_->keeper.join();
	delete impl_;
}

void Beat::wait(int ms) { usleep(static_cast<useconds_t>(ms) * 1000); }
double Beat::last() const
{
	const std::lock_guard<std::mutex> guard(impl_->m);
	return impl_->last;
}
double Beat::period() const
{
	const std::lock_guard<std::mutex> guard(impl_->m);
	return impl_->period;
}

bool Decoder::takes(const char *codec, int width, int height, int bits)
{
	const AVCodecDescriptor *d = avcodec_descriptor_get_by_name(codec);
	const char *mime = d ? mimeOf(d->id) : nullptr;
	const std::string found = mime ? android_video_decoder(mime, width, height, bits) : std::string();
	return !found.empty() && found[0] != '?';
}

bool Decoder::takesDolby() { return (android_display_hdr() & 2) != 0 && !android_video_decoder("video/dolby-vision", 1920, 1080, 8).empty(); }

bool Decoder::displayTakesHdr() { return (android_display_hdr() & 1) != 0; }

} // namespace jfhw
