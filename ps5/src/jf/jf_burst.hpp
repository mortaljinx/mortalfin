// Compressed sound made ready for HDMI: FFmpeg's spdif muxer packs the packets into IEC 61937 bursts (TrueHD as MAT frames,
// DTS-HD as type IV), collected here in memory.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <vector>

extern "C" {
#include <libavformat/avformat.h>
#include <libavutil/opt.h>
}

namespace jfpass
{
class Burster
{
public:
	~Burster() { close(); }

	bool open(const AVCodecParameters *par, bool highRate)
	{
		close();
		if (avformat_alloc_output_context2(&fc_, nullptr, "spdif", nullptr) < 0) {
			return false;
		}
		AVStream *st = avformat_new_stream(fc_, nullptr);
		constexpr int size = 65536;
		std::uint8_t *room = static_cast<std::uint8_t *>(av_malloc(size));
		fc_->pb = room ? avio_alloc_context(room, size, 1, this, nullptr, take, nullptr) : nullptr;
		if (!st || !fc_->pb || avcodec_parameters_copy(st->codecpar, par) < 0) {
			close();
			return false;
		}
		st->codecpar->codec_tag = 0;
		st->time_base = AVRational{ 1, 1000 };
		if (par->codec_id == AV_CODEC_ID_DTS && highRate) {
			av_opt_set_int(fc_->priv_data, "dtshd_rate", 768000, 0);
		}
		if (avformat_write_header(fc_, nullptr) < 0) {
			close();
			return false;
		}
		ready_ = true;
		return true;
	}

	// Adds what the packet makes to out (some packets make nothing yet). false: it cannot be sent
	bool add(const AVPacket *pkt, std::vector<std::uint8_t> *out)
	{
		if (!ready_) {
			return false;
		}
		AVPacket *p = av_packet_clone(pkt);
		if (!p) {
			return false;
		}
		p->stream_index = 0;
		p->pts = p->dts = count_++;
		p->duration = 0;
		out_ = out;
		const int r = av_write_frame(fc_, p);
		avio_flush(fc_->pb);
		out_ = nullptr;
		av_packet_free(&p);
		return r >= 0;
	}

	void close()
	{
		if (fc_) {
			if (fc_->pb) {
				av_freep(&fc_->pb->buffer);
				avio_context_free(&fc_->pb);
			}
			avformat_free_context(fc_); // no trailer: it has none, and nothing is left inside
			fc_ = nullptr;
		}
		ready_ = false;
		count_ = 0;
	}

private:
#if LIBAVFORMAT_VERSION_MAJOR >= 61
	static int take(void *self, const std::uint8_t *data, int size)
#else
	static int take(void *self, std::uint8_t *data, int size)
#endif
	{
		if (std::vector<std::uint8_t> *out = static_cast<Burster *>(self)->out_) {
			out->insert(out->end(), data, data + size);
		}
		return size;
	}
	AVFormatContext *fc_{ nullptr };
	std::vector<std::uint8_t> *out_{ nullptr };
	std::int64_t count_{ 0 };
	bool ready_{ false };
};
} // namespace jfpass
