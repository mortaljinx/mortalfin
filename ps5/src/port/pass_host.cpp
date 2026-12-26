// jfpass on the PC, for tests: an output that takes what JF_PASS_FORMATS says (jfpass::Codec bits), keeps real time, and
// writes what it is given to JF_PASS_FILE. JF_PASS_RAW: no bursts. JF_PASS_BREAK: it goes away once, after so many seconds.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "jf_pass.h"
extern "C" {
#include "platform.h"
}
#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace jfpass
{
int formats()
{
	const char *e = std::getenv("JF_PASS_FORMATS");
	return e ? std::atoi(e) : 0;
}
bool takesBursts(Codec) { return !std::getenv("JF_PASS_RAW"); }

struct Sink::Impl {
	std::FILE *f{ nullptr };
	double rate{ 0.0 }, written{ 0.0 }, played{ 0.0 }, since{ 0.0 };
	bool on{ false };
	double now() const { return std::min(written, played + (on ? now_seconds() - since : 0.0)); }
};
Sink::Sink() : impl_(new Impl()) {}
Sink::~Sink()
{
	close();
	delete impl_;
}
bool Sink::open(Codec codec, bool)
{
	close();
	impl_->rate = burstRate(codec);
	impl_->written = impl_->played = 0.0;
	impl_->on = false;
	const char *name = std::getenv("JF_PASS_FILE");
	impl_->f = std::fopen(name ? name : "/dev/null", "ab");
	return impl_->f != nullptr;
}
void Sink::close()
{
	if (impl_->f) {
		std::fclose(impl_->f);
		impl_->f = nullptr;
	}
}
int Sink::write(const std::uint8_t *data, int size)
{
	Impl &s = *impl_;
	static double broke = std::getenv("JF_PASS_BREAK") ? std::atof(std::getenv("JF_PASS_BREAK")) : 0.0;
	if (broke > 0.0 && s.now() > broke) {
		broke = 0.0;
		return -1;
	}
	const int room = static_cast<int>((0.25 - (s.written - s.now())) * s.rate) / 16 * 16;
	const int n = std::max(0, std::min(room, size));
	std::fwrite(data, 1, static_cast<size_t>(n), s.f);
	s.written += n / s.rate;
	return n;
}
void Sink::play(bool on)
{
	impl_->played = impl_->now();
	impl_->since = now_seconds();
	impl_->on = on;
}
void Sink::flush()
{
	play(false);
	impl_->written = impl_->played = 0.0;
}
bool Sink::heard(double *seconds, double *at)
{
	*seconds = impl_->now();
	*at = now_seconds();
	return impl_->written > 0.0;
}
bool Sink::inFront() const { return true; }
} // namespace jfpass
