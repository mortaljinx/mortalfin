// Sound that leaves as it is in the file, for the soundbar or receiver to decode (Dolby Digital, Dolby Digital Plus, TrueHD,
// DTS, DTS-HD, with the Atmos or DTS:X in them). The system's end of it: what the output takes, and an output to write to.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>

namespace jfpass
{
enum Codec { ac3 = 1, eac3 = 2, atmos = 4, dts = 8, dtshd = 16, truehd = 32 }; // atmos: Dolby Digital Plus with Atmos, by name

// What is connected takes: Codec bits. Asked afresh each time: people switch soundbars on after the film is chosen.
int formats();
// Whether the system carries it inside IEC 61937 bursts (how HDMI carries it anyway), or else wants the bare packets
bool takesBursts(Codec codec);

// The bytes of a second of bursts: the HDMI link's own pace, whatever the sound's bit rate
constexpr double burstRate(Codec codec) { return codec == truehd || codec == dtshd ? 3072000.0 : codec == eac3 || codec == atmos ? 768000.0 : 192000.0; }

// Used from one thread, which makes it and ends it
class Sink
{
public:
	Sink();
	~Sink();
	Sink(const Sink &) = delete;
	Sink &operator=(const Sink &) = delete;
	bool open(Codec codec, bool bursts);
	void close();
	// The bytes taken: 0 when it is full, -1 when the output has gone
	int write(const std::uint8_t *data, int size);
	void play(bool on);
	void flush(); // forgets what is in it; its position is 0 again
	// Seconds of the sound heard since open or flush, and when that was, on now_seconds()'s clock
	bool heard(double *seconds, double *at);
	bool inFront() const; // false: another app is on the screen, and this one keeps quiet

private:
	struct Impl;
	Impl *impl_;
};
} // namespace jfpass
