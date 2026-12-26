// A plain TV remote (d-pad, OK, Back) standing in for the controller.
//
// The screens are written for a DualSense: Triangle, Square, L1/R1, OPTIONS and the touch pad each do something. A remote
// has none of them. So each legend a screen draws is also read here: what the d-pad, OK and Back do stays on the legend,
// and everything else goes in a short menu that holding OK (or the remote's menu key) opens. Picking a line there presses
// that button for the screen. A screen that draws a legend therefore needs nothing of its own to work with a remote.
//
// With active() false (the console, or a game controller in hand) every call passes straight through.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/input.hpp"
#include "gfx/draw_list.hpp"
#include "ui/fonts.hpp"
#include "ui/glyphs.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace jfremote
{

struct Entry {
	std::string label;
	hui::Action action{ hui::Action::count };
};

struct State {
	bool active{ false };
	std::vector<Entry> seen;    // what the legends of the frame being drawn offer
	std::vector<Entry> entries; // what the last whole frame offered, or the open menu's lines
	bool open{ false };
	bool openedByHold{ false }; // OK is still down from the hold that opened it
	int cursor{ 0 };
	float light{ 0.0f }, shown{ 0.0f };
	bool pressing{ false };
	float heldFor{ 0.0f };
};

inline State &state()
{
	static State s;
	return s;
}
inline bool active() { return state().active; }
inline void setActive(bool on)
{
	State &s = state();
	if (s.active != on) {
		s = State();
		s.active = on;
	}
}

constexpr float kHold = 0.45f; // seconds of OK that open the menu

inline hui::Action actionOf(hui::ui::Button b)
{
	using hui::Action;
	using hui::ui::Button;
	switch (b) {
	case Button::square: return Action::west;
	case Button::triangle: return Action::north;
	case Button::l1: return Action::page_prev;
	case Button::r1: return Action::page_next;
	case Button::l2: return Action::jump_prev;
	case Button::r2: return Action::jump_next;
	case Button::options: return Action::menu;
	case Button::touchpad: return Action::touch;
	case Button::right_stick: return Action::r3;
	default: return Action::count;
	}
}

// One more line for this frame's menu
inline void offer(const char *label, hui::Action action)
{
	State &s = state();
	if (!s.active || action == hui::Action::count) {
		return;
	}
	for (Entry &e : s.seen) {
		if (e.action == action) {
			e.label = label;
			return;
		}
	}
	s.seen.push_back({ label, action });
}

// A sentence that names controller buttons, in the remote's words. The result stays valid.
inline const char *words(const char *text)
{
	if (!active()) {
		return text;
	}
	static std::mutex m;
	static std::map<std::string, std::string> known;
	const std::lock_guard<std::mutex> guard(m);
	const auto at = known.find(text);
	if (at != known.end()) {
		return at->second.c_str();
	}
	static const char *const swaps[][2] = { { "Press R3 to", "Hold OK and pick MDBList to" }, { "Press Cross", "Press OK" }, { "Hold Cross", "Hold OK" },
		{ "Cross or Right", "OK or Right" }, { "Press Circle", "Press Back" }, { "Circle:", "Back:" }, { "Square:", "Hold OK:" },
		{ "Options:", "Hold OK:" }, { "Cross  ", "OK  " }, { "Circle  ", "Back  " }, { "L1 / R1 change it", "Hold OK to change it" },
		{ "press Triangle on", "hold OK on" } };
	std::string out = text;
	for (const auto &swap : swaps) {
		for (size_t i = out.find(swap[0]); i != std::string::npos; i = out.find(swap[0], i + std::strlen(swap[1]))) {
			out.replace(i, std::strlen(swap[0]), swap[1]);
		}
	}
	return known.emplace(text, out).first->second.c_str();
}

// What is on top has its own buttons: nothing below it may be offered
inline void forget() { state().seen.clear(); }

// The controller's frame in, the frame the screen sees out. Once a frame, before anything reads the input.
inline hui::InputFrame filter(hui::InputFrame in, float dt)
{
	State &s = state();
	if (!s.active) {
		return in;
	}
	const std::uint32_t ok = hui::action_bit(hui::Action::confirm);
	const std::uint32_t menu = hui::action_bit(hui::Action::menu);
	if (!s.open) {
		s.entries.swap(s.seen);
	}
	s.seen.clear();
	hui::InputFrame idle{};
	idle.connected = in.connected;
	if (in.focus_lost) {
		s.pressing = false;
	}
	if (s.open) {
		if (s.openedByHold && !(in.held & ok)) {
			s.openedByHold = false;
		} else if (!s.openedByHold && (in.pressed & ok)) {
			const hui::Action action = s.entries[static_cast<size_t>(s.cursor)].action;
			s.open = false;
			idle.pressed = idle.held = hui::action_bit(action);
			return idle;
		}
		const int n = static_cast<int>(s.entries.size());
		if (in.nav == hui::Direction::down) {
			s.cursor = std::min(s.cursor + 1, n - 1);
		} else if (in.nav == hui::Direction::up) {
			s.cursor = std::max(s.cursor - 1, 0);
		}
		if (in.pressed & (hui::action_bit(hui::Action::back) | menu)) {
			s.open = false;
		}
		return idle;
	}
	auto openMenu = [&](bool byHold) {
		s.open = true;
		s.openedByHold = byHold;
		s.pressing = false;
		s.cursor = 0;
		s.light = 0.0f;
	};
	if ((in.pressed & menu) && !s.entries.empty()) {
		openMenu(false);
		return idle;
	}
	if (s.pressing) {
		s.heldFor += dt;
		if (!(in.held & ok)) { // let go in time: an ordinary press
			s.pressing = false;
			in.pressed |= ok;
		} else if (s.heldFor >= kHold) {
			if (!s.entries.empty()) {
				openMenu(true);
				return idle;
			}
			s.pressing = false;
			in.pressed |= ok;
		}
	} else if ((in.pressed & ok) && (in.held & ok) && !s.entries.empty()) {
		// wait to see whether it is held; a screen with nothing more to offer gets it at once
		s.pressing = true;
		s.heldFor = 0.0f;
		in.pressed &= ~ok;
	}
	return in;
}

// ---- drawing ----

inline float keyWidth(const hui::ui::Fonts &fonts, const char *key, float size)
{
	return std::max(size, fonts.semibold.measure(key, size * 0.46f) + size * 0.7f);
}

inline void drawKey(hui::gfx::DrawList &list, const hui::ui::Fonts &fonts, const hui::ui::GlyphStyle &style, const char *key, float x,
	float cy, float size)
{
	const float w = keyWidth(fonts, key, size);
	list.bordered_rect({ x, cy - size * 0.5f, w, size }, size * 0.5f, style.body, 1.5f, style.edge);
	hui::ui::text(list, fonts.semibold, key, x + w * 0.5f, cy + size * 0.165f, size * 0.46f, style.ink, hui::gfx::Align::center);
}

struct Part {
	const char *key; // null: the d-pad's glyph
	std::string label;
};

// Splits a legend: the remote's own keys are returned, the rest offered to the menu
inline std::vector<Part> split(const hui::ui::Hint *hints, int count, std::vector<Entry> *more)
{
	std::vector<Part> parts;
	std::vector<Entry> steps; // the paired buttons (letter, skip) come last: they are pressed least
	for (int i = 0; i < count; i++) {
		const hui::ui::Hint &h = hints[i];
		if (h.button == hui::ui::Button::dpad) {
			parts.push_back({ nullptr, h.label });
		} else if (h.button == hui::ui::Button::cross) {
			parts.push_back({ "OK", h.label });
		} else if (h.button == hui::ui::Button::circle) {
			parts.push_back({ "BACK", h.label });
		} else if (h.button == hui::ui::Button::l2 && std::string(h.label) == "Scrub") {
			continue; // the triggers' pull; a remote has the seek bar and its own rewind and fast-forward keys
		} else if (h.second != hui::ui::Button::none) {
			const std::string label = h.label;
			const bool letter = label == "Letter", jump = label == "Jump" || label == "Scrub";
			steps.push_back({ letter ? "Previous letter" : jump ? "Skip back" : label + " down", actionOf(h.button) });
			steps.push_back({ letter ? "Next letter" : jump ? "Skip forward" : label + " up", actionOf(h.second) });
		} else if (actionOf(h.button) != hui::Action::count) {
			const Entry e{ h.label, actionOf(h.button) };
			more->insert(e.action == hui::Action::touch ? more->begin() : more->end(), e); // Search first
		}
	}
	more->insert(more->end(), steps.begin(), steps.end());
	if (!more->empty()) {
		parts.push_back({ "HOLD OK", "More" });
	}
	return parts;
}

constexpr float kIconGap = 12.0f;

inline float widthOf(const hui::ui::Fonts &fonts, const std::vector<Part> &parts, const hui::ui::HintLayout &layout)
{
	const hui::ui::FontRef &face = layout.font ? *layout.font : fonts.regular;
	float total = 0.0f;
	for (const Part &p : parts) {
		total += (p.key ? keyWidth(fonts, p.key, layout.size) : hui::ui::button_width(hui::ui::Button::dpad, layout.size)) + kIconGap +
			face.measure(p.label.c_str(), layout.text_size) + layout.item_gap;
	}
	return parts.empty() ? 0.0f : total - layout.item_gap;
}

inline float measureHints(const hui::ui::Fonts &fonts, const hui::ui::Hint *hints, int count, const hui::ui::HintLayout &layout = {})
{
	if (!active()) {
		return hui::ui::measure_hints(fonts, hints, count, layout);
	}
	std::vector<Entry> more;
	return widthOf(fonts, split(hints, count, &more), layout);
}

// Stands where hui::ui::draw_hints would
inline float drawHints(hui::gfx::DrawList &list, const hui::ui::Fonts &fonts, const hui::ui::GlyphStyle &style, const hui::ui::Hint *hints,
	int count, float x, bool rightAlign, const hui::ui::HintLayout &layout = {})
{
	if (!active()) {
		return hui::ui::draw_hints(list, fonts, style, hints, count, x, rightAlign, layout);
	}
	std::vector<Entry> more;
	const std::vector<Part> parts = split(hints, count, &more);
	const hui::ui::FontRef &face = layout.font ? *layout.font : fonts.regular;
	const float total = widthOf(fonts, parts, layout);
	float cursor = rightAlign ? x - total : x;
	const size_t before = list.instances().size();
	for (const Part &p : parts) {
		if (p.key) {
			drawKey(list, fonts, style, p.key, cursor, layout.cy, layout.size);
			cursor += keyWidth(fonts, p.key, layout.size);
		} else {
			hui::ui::draw_button(list, fonts, style, hui::ui::Button::dpad, cursor, layout.cy, layout.size);
			cursor += hui::ui::button_width(hui::ui::Button::dpad, layout.size);
		}
		cursor += kIconGap;
		hui::ui::text(list, face, p.label.c_str(), cursor, layout.cy + layout.text_size * 0.35f, layout.text_size, style.label);
		cursor += face.measure(p.label.c_str(), layout.text_size) + layout.item_gap;
	}
	// A legend that has faded out belongs to a page that is covered: it offers nothing
	bool visible = false;
	for (size_t i = before; i < list.instances().size() && !visible; i++) {
		visible = std::max(list.instances()[i].color_top[3], list.instances()[i].border_color[3]) > 0.3f;
	}
	if (visible) {
		for (const Entry &e : more) {
			offer(e.label.c_str(), e.action);
		}
	}
	return total;
}

// The menu, over everything the screen drew
inline void draw(hui::gfx::DrawList &list, const hui::ui::Fonts &fonts, float dt)
{
	using hui::gfx::Color;
	State &s = state();
	const float ease = 1.0f - std::exp(-16.0f * dt);
	s.shown += ((s.active && s.open ? 1.0f : 0.0f) - s.shown) * ease;
	if (s.shown < 0.01f || s.entries.empty()) {
		return;
	}
	s.light += (static_cast<float>(s.cursor) - s.light) * (1.0f - std::exp(-22.0f * dt));
	const Color white{ 1.0f, 1.0f, 1.0f, 1.0f }, ink{ 0.04f, 0.045f, 0.08f, 1.0f };
	const int n = static_cast<int>(s.entries.size());
	const float rowH = 68.0f, w = 460.0f, h = 40.0f + rowH * static_cast<float>(n);
	const float x = 1920.0f - 96.0f - w + (1.0f - s.shown) * 60.0f, y = 960.0f - h;
	list.push_opacity(s.shown);
	list.rounded_rect({ 0.0f, 0.0f, 1920.0f, 1080.0f }, 0.0f, Color{ 0.0f, 0.0f, 0.0f, 0.5f });
	list.shadow({ x, y + 14.0f, w, h }, 30.0f, 40.0f, Color{ 0.0f, 0.0f, 0.0f, 0.5f });
	list.bordered_rect({ x, y, w, h }, 30.0f, Color{ 0.035f, 0.04f, 0.075f, 0.97f }, 1.5f, white.with_alpha(0.2f));
	const hui::gfx::Rect bar{ x + 20.0f, y + 20.0f + rowH * s.light + 3.0f, w - 40.0f, rowH - 6.0f };
	list.glow(bar, 31.0f, 18.0f, white.with_alpha(0.22f));
	list.rounded_rect(bar, 31.0f, white);
	for (int i = 0; i < n; i++) {
		const float near = std::clamp(1.0f - std::fabs(static_cast<float>(i) - s.light) * 1.6f, 0.0f, 1.0f);
		hui::ui::text(list, fonts.semibold, s.entries[static_cast<size_t>(i)].label.c_str(), x + 52.0f,
			y + 20.0f + rowH * (static_cast<float>(i) + 0.5f) + 10.0f, 28, hui::gfx::mix(white.with_alpha(0.85f), ink, near));
	}
	list.pop_opacity();
}

} // namespace jfremote
