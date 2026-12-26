// What the sign-in pages and Settings have in common: the backdrop, the cards and the small pictures on them.
// Needs kit.hpp before it.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

namespace jfstyle {
using hui::gfx::Align;
using hui::gfx::Color;
using hui::gfx::DrawList;
using hui::gfx::Rect;

inline constexpr Color white{ 1.0f, 1.0f, 1.0f, 1.0f };
inline constexpr Color ink{ 0.04f, 0.045f, 0.085f, 1.0f };
inline constexpr Color purple{ 0.67f, 0.36f, 0.76f, 1.0f };
inline constexpr Color ember{ 1.0f, 0.42f, 0.12f, 1.0f }; // the logo's
inline constexpr Color green{ 0.36f, 0.85f, 0.56f, 1.0f };

// Night blue with two slow lights in it. alpha below 1 lets the library through a little
inline void backdrop(DrawList &list, float clock, float alpha)
{
	list.gradient_rect(Rect{ 0, 0, 1920, 1080 }, 0.0f, Color{ 0.055f, 0.058f, 0.125f, alpha }, Color{ 0.018f, 0.018f, 0.042f, alpha });
	const float a = std::sin(clock * 0.21f), b = std::cos(clock * 0.17f);
	list.glow(Rect{ 120.0f + 60.0f * a, 820.0f + 30.0f * b, 260.0f, 120.0f }, 60.0f, 620.0f, ember.with_alpha(0.24f * alpha));
	list.glow(Rect{ 1450.0f + 70.0f * b, 60.0f + 30.0f * a, 260.0f, 120.0f }, 60.0f, 680.0f, purple.with_alpha(0.32f * alpha));
}

// One row or key: frosted, or white and lifted while it is chosen
inline void card(DrawList &list, const Rect &r, float round, bool on, float strength = 1.0f)
{
	if (on) {
		list.shadow(Rect{ r.x, r.y + 10.0f, r.w, r.h }, round, 26.0f, Color{ 0, 0, 0, 0.45f });
		list.glow(r, round, 22.0f, purple.with_alpha(0.34f));
		list.rounded_rect(r, round, Color{ 1, 1, 1, 0.97f });
		return;
	}
	list.rounded_rect(r, round, white.with_alpha(0.055f * strength));
	list.gradient_rect(r, round, white.with_alpha(0.05f * strength), white.with_alpha(0.0f));
	list.bordered_rect(r, round, Color{ 0, 0, 0, 0 }, 1.5f, white.with_alpha(0.10f * strength));
}

inline void chip(DrawList &list, const hui::ui::Fonts &fonts, const char *text, float right, float cy, const Color &colour, bool on)
{
	const float w = fonts.semibold.measure(text, 19) + 34.0f;
	const Rect r{ right - w, cy - 18.0f, w, 36.0f };
	list.rounded_rect(r, 18.0f, colour.with_alpha(on ? 0.9f : 0.2f));
	hui::ui::text(list, fonts.semibold, text, r.cx(), cy + 6.5f, 19, on ? ink : hui::gfx::mix(colour, white, 0.35f), Align::center);
}

// A person: the first letter on a colour of their own
inline void initial(DrawList &list, const hui::ui::Fonts &fonts, const std::string &name, float cx, float cy, float radius, const Color *own = nullptr)
{
	std::uint32_t h = 2166136261u;
	for (const char c : name) {
		h = (h ^ static_cast<unsigned char>(c)) * 16777619u;
	}
	static const Color colours[] = { { 0.67f, 0.36f, 0.76f, 1 }, { 0.24f, 0.55f, 0.88f, 1 }, { 0.91f, 0.42f, 0.24f, 1 }, { 0.18f, 0.66f, 0.55f, 1 },
		{ 0.85f, 0.31f, 0.48f, 1 }, { 0.80f, 0.60f, 0.18f, 1 } };
	list.circle(cx, cy, radius, own ? *own : colours[h % 6]);
	const char letter[2] = { name.empty() ? '?' : static_cast<char>(name[0] >= 'a' && name[0] <= 'z' ? name[0] - 32 : name[0]), 0 };
	if (static_cast<unsigned char>(letter[0]) < 128) {
		hui::ui::text(list, fonts.semibold, letter, cx, cy + radius * 0.36f, radius * 1.02f, white, Align::center);
	}
}

enum class Icon { none, server, search, type, code, back, person };

inline void icon(DrawList &list, Icon what, float cx, float cy, const Color &c)
{
	switch (what) {
	case Icon::server:
		for (const float dy : { -9.0f, 9.0f }) {
			list.bordered_rect(Rect{ cx - 17.0f, cy + dy - 7.5f, 34.0f, 15.0f }, 5.0f, Color{ 0, 0, 0, 0 }, 2.5f, c);
			list.circle(cx - 9.0f, cy + dy, 2.4f, c);
		}
		break;
	case Icon::search:
		list.ring(cx - 3.0f, cy - 3.0f, 11.5f, 3.0f, c);
		list.line(cx + 6.0f, cy + 6.0f, cx + 15.0f, cy + 15.0f, 3.5f, c);
		break;
	case Icon::type:
		list.bordered_rect(Rect{ cx - 18.0f, cy - 12.0f, 36.0f, 24.0f }, 5.0f, Color{ 0, 0, 0, 0 }, 2.5f, c);
		for (int i = 0; i < 4; i++) {
			list.circle(cx - 10.5f + 7.0f * static_cast<float>(i), cy - 4.0f, 1.8f, c);
		}
		list.rounded_rect(Rect{ cx - 8.0f, cy + 3.0f, 16.0f, 3.0f }, 1.5f, c);
		break;
	case Icon::code:
		list.bordered_rect(Rect{ cx - 10.0f, cy - 17.0f, 20.0f, 34.0f }, 5.0f, Color{ 0, 0, 0, 0 }, 2.5f, c);
		list.circle(cx, cy + 11.0f, 2.0f, c);
		break;
	case Icon::back:
		list.line(cx - 12.0f, cy, cx + 13.0f, cy, 3.5f, c);
		list.line(cx - 12.0f, cy, cx - 2.0f, cy - 10.0f, 3.5f, c);
		list.line(cx - 12.0f, cy, cx - 2.0f, cy + 10.0f, 3.5f, c);
		break;
	case Icon::person:
		list.circle(cx, cy - 7.0f, 7.5f, c);
		list.rounded_rect(Rect{ cx - 14.0f, cy + 4.0f, 28.0f, 13.0f }, 6.5f, c);
		break;
	case Icon::none: break;
	}
}

// Words that take the lines they need; the baseline after the last one
inline float paragraph(DrawList &list, const hui::ui::FontRef &font, const std::string &text, float x, float y, float size, float width, float gap, const Color &c)
{
	std::string line;
	size_t at = 0;
	while (at < text.size()) {
		const size_t end = std::min(text.find(' ', at), text.size());
		const std::string word = text.substr(at, end - at);
		at = end + 1;
		const std::string longer = line.empty() ? word : line + " " + word;
		if (!line.empty() && font.measure(longer.c_str(), size) > width) {
			hui::ui::text(list, font, line.c_str(), x, y, size, c);
			y += gap;
			line = word;
		} else {
			line = longer;
		}
	}
	if (!line.empty()) {
		hui::ui::text(list, font, line.c_str(), x, y, size, c);
		y += gap;
	}
	return y;
}

inline float ease(float from, float to, float rate, float dt) { return from + (to - from) * (1.0f - std::exp(-rate * dt)); }
} // namespace jfstyle
