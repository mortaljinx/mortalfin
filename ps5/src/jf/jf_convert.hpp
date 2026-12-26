// When the server converts a film (transcodes it) instead of sending the file as it is: what the person chose in Settings,
// what this device can take, and the request that says both to Jellyfin. The server decides, and does the work with
// whatever its own settings give it (Quick Sync, NVENC, VAAPI, or its processor).
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "jf_hwdec.h"

namespace jfconv
{
enum class Mode { automatic, always, off };

inline std::string small(const char *path)
{
	char b[32] = {};
	if (FILE *f = std::fopen(path, "rb")) {
		const size_t n = std::fread(b, 1, sizeof(b) - 1, f);
		b[n] = 0;
		std::fclose(f);
	}
	return b;
}

inline Mode mode()
{
	const std::string t = small("/data/jf-convert");
	return t.rfind("off", 0) == 0 ? Mode::off : t.rfind("always", 0) == 0 ? Mode::always : Mode::automatic;
}

// The most the picture and sound together may take, in megabits a second; 0: as the file is
inline int megabits() { return std::max(0, std::atoi(small("/data/jf-quality").c_str())); }

inline std::string condition(const char *kind, const char *what, const std::string &value)
{
	return std::string("{\"Condition\":\"") + kind + "\",\"Property\":\"" + what + "\",\"Value\":\"" + value + "\",\"IsRequired\":false}";
}

// The device's side of it. burn: picture subtitles are to be drawn into the film, so none is said to be shown here
inline std::string profile(long long bits, bool burn)
{
	struct Kind {
		const char *codec;
		int soft; // the widest picture the processor keeps up with, when no decoder chip takes it
	};
#if defined(PS5_HOST_REFERENCE)
	constexpr int softAv1 = 1920;
#else
	constexpr int softAv1 = 3840; // the console's processor is given a try at it; a film it cannot keep up with is converted then
#endif
	static const Kind kinds[] = { { "h264", 1920 }, { "hevc", 1920 }, { "av1", softAv1 }, { "vp9", 1920 }, { "vp8", 1920 },
		{ "mpeg2video", 1920 }, { "mpeg4", 1920 }, { "vc1", 1920 }, { "vvc", 1280 } };
	std::string rules;
	bool hevc = false;
	for (const Kind &k : kinds) {
		std::string list;
		const auto add = [&](const std::string &c) { list += (list.empty() ? "" : ",") + c; };
		const bool deep = std::strcmp(k.codec, "hevc") == 0 || std::strcmp(k.codec, "av1") == 0 || std::strcmp(k.codec, "vp9") == 0;
		const bool uhd = jfhw::Decoder::takes(k.codec, 3840, 2160, deep ? 10 : 8);
		if (!uhd) {
			add(condition("LessThanEqual", "Width", std::to_string(k.soft)));
		}
		if (std::strcmp(k.codec, "hevc") == 0) {
			hevc = jfhw::Decoder::takes("hevc", 1920, 1080, 8);
			if (!jfhw::Decoder::takesDolby()) {
				add(condition("NotEquals", "VideoRangeType", "DOVI")); // profile 5: there is no ordinary picture in it
			}
		}
		if (!list.empty()) {
			rules += std::string(rules.empty() ? "" : ",") + "{\"Type\":\"Video\",\"Codec\":\"" + k.codec + "\",\"Conditions\":[" + list + "]}";
		}
	}
	std::string subs;
	for (const char *f : { "srt", "subrip", "ass", "ssa", "vtt", "webvtt", "mov_text", "ttml", "text", "smi", "sub", "microdvd", "pgssub", "pgs", "dvdsub", "vobsub", "dvbsub" }) {
		const bool picture = std::strstr(f, "pgs") || std::strstr(f, "dvd") || std::strstr(f, "dvb") || std::strstr(f, "vob");
		if (picture && burn) {
			continue;
		}
		for (const char *how : { "Embed", "External" }) {
			subs += std::string(subs.empty() ? "" : ",") + "{\"Format\":\"" + f + "\",\"Method\":\"" + how + "\"}";
		}
	}
	const std::string most = std::to_string(bits);
	return "{\"Name\":\"Mortalfin\",\"MaxStreamingBitrate\":" + most + ",\"MaxStaticBitrate\":" + most +
		",\"DirectPlayProfiles\":[{\"Type\":\"Video\"}],\"TranscodingProfiles\":[{\"Container\":\"ts\",\"Type\":\"Video\",\"VideoCodec\":\"" +
		(hevc ? "hevc,h264" : "h264") +
		"\",\"AudioCodec\":\"ac3,eac3,aac,mp3\",\"Protocol\":\"hls\",\"Context\":\"Streaming\",\"MaxAudioChannels\":\"6\",\"MinSegments\":1}],"
		"\"CodecProfiles\":[" + rules + "],\"SubtitleProfiles\":[" + subs + "]}";
}

// audio, subtitle: the server's stream numbers; audio below 0 leaves it to the server, subtitle -1 is none
inline std::string request(const std::string &userId, const std::string &source, bool convert, int audio, int subtitle)
{
	const int most = megabits();
	// as the file is, unless it is converted: then no more than a home network carries with ease
	const long long bits = most > 0 ? most * 1000000LL : convert ? 80000000LL : 1000000000LL;
	std::string body = "{\"UserId\":\"" + userId + "\",\"MaxStreamingBitrate\":" + std::to_string(bits);
	if (!source.empty()) {
		body += ",\"MediaSourceId\":\"" + source + "\"";
	}
	if (audio >= 0) {
		body += ",\"AudioStreamIndex\":" + std::to_string(audio);
	}
	body += ",\"SubtitleStreamIndex\":" + std::to_string(subtitle);
	body += ",\"AutoOpenLiveStream\":true,\"EnableTranscoding\":true,\"EnableDirectStream\":true,\"EnableDirectPlay\":" + std::string(convert ? "false" : "true");
	if (convert) {
		body += ",\"AllowVideoStreamCopy\":false"; // it is asked for because the picture as it is will not do
	}
	return body + ",\"DeviceProfile\":" + profile(bits, subtitle >= 0) + "}";
}

inline const char *engineName(const std::string &type)
{
	return type == "qsv" ? "Quick Sync" : type == "nvenc" ? "NVENC" : type == "vaapi" ? "VAAPI" : type == "amf" ? "AMF"
		: type == "videotoolbox" ? "VideoToolbox" : type == "rkmpp" ? "RKMPP" : type == "v4l2m2m" ? "V4L2" : type == "none" ? "processor" : "";
}
} // namespace jfconv
