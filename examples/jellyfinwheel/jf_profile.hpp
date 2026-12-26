// Settings: opened from the profile picture at the end of the tabs. The account, then a page for each subject. Needs kit.hpp and jf_gate.h before it.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "jf_style.hpp"

namespace jfprofile {

inline std::string readText(const char *path)
{
	std::string out;
	if (FILE *f = std::fopen(path, "rb")) {
		char buf[160];
		const size_t n = std::fread(buf, 1, sizeof(buf) - 1, f);
		out.assign(buf, n);
		std::fclose(f);
	}
	while (!out.empty() && (out.back() == '\n' || out.back() == '\r' || out.back() == ' ')) {
		out.pop_back();
	}
	return out;
}

inline void writeText(const char *path, const std::string &text)
{
	if (FILE *f = std::fopen(path, "wb")) {
		std::fwrite(text.data(), 1, text.size(), f);
		std::fclose(f);
	}
}

inline bool fileExists(const char *path)
{
	if (FILE *f = std::fopen(path, "rb")) {
		std::fclose(f);
		return true;
	}
	return false;
}

// The program's version: 1.<the stage of the last update>
inline const char *version()
{
#ifdef JF_APP_VERSION
	return JF_APP_VERSION;
#else
	return "dev";
#endif
}

// Seerr on or off (the Discover tab). Not chosen yet: on when Seerr has been set up before
inline bool &seerrFlag()
{
	static bool value = false;
	static bool loaded = false;
	if (!loaded) {
		loaded = true;
		const std::string choice = readText("/data/jf-seerr-on");
		value = choice.empty() ? true : choice[0] == '1';
	}
	return value;
}
inline bool seerrEnabled() { return seerrFlag(); }
inline void setSeerrEnabled(bool on)
{
	seerrFlag() = on;
	writeText("/data/jf-seerr-on", on ? "1" : "0");
}

struct Language {
	const char *name;
	const char *code; // ISO 639-2, as files tag their tracks ("" = the file's own pick)
};
inline const Language *languages(int *count)
{
	static const Language list[] = { { "Auto", "" }, { "English", "eng" }, { "French", "fre" }, { "German", "ger" },
		{ "Spanish", "spa" }, { "Italian", "ita" }, { "Portuguese", "por" }, { "Dutch", "dut" }, { "Japanese", "jpn" },
		{ "Korean", "kor" }, { "Chinese", "chi" }, { "Russian", "rus" }, { "Polish", "pol" }, { "Swedish", "swe" } };
	*count = static_cast<int>(sizeof(list) / sizeof(list[0]));
	return list;
}
inline int languageIndex(const std::string &code)
{
	int n = 0;
	const Language *l = languages(&n);
	for (int i = 0; i < n; i++) {
		if (code == l[i].code) {
			return i;
		}
	}
	return 0;
}

// Settings > Appearance, for the wheel and the player
inline void loadLook()
{
	::jf::Look &l = ::jf::look();
	l.critics = readText("/data/jf-show-critics") != "0";
	l.viewers = readText("/data/jf-show-viewers") != "0";
	l.qr = readText("/data/jf-show-qr") != "0";
}

// What the player asks when a film starts
struct PlayPrefs {
	int intro{ 0 }, outro{ 0 }; // 0 a button, 1 by itself, 2 nothing
	int steps{ 0 };             // the buttons beside play: 0 chapters, else seconds
	int resumeBack{ 0 };        // seconds to go back when a film is resumed
	bool matchColour{ true };   // the play button takes the logo's colour
	int subColour{ 0 };         // 0 white, 1 yellow, 2 grey, 3 cyan
	bool subBox{ false };
};
inline int skipMode(const char *path)
{
	const std::string t = readText(path);
	return t == "auto" ? 1 : t == "off" ? 2 : 0;
}
inline PlayPrefs playPrefs()
{
	PlayPrefs p;
	p.intro = skipMode("/data/jf-skip-intro");
	p.outro = skipMode("/data/jf-skip-outro");
	p.steps = std::max(0, std::min(120, std::atoi(readText("/data/jf-skip-steps").c_str())));
	p.resumeBack = std::max(0, std::min(120, std::atoi(readText("/data/jf-resume-back").c_str())));
	p.matchColour = readText("/data/jf-play-match") != "0";
	p.subColour = std::max(0, std::min(3, std::atoi(readText("/data/jf-sub-colour").c_str())));
	p.subBox = readText("/data/jf-sub-box") == "1";
	return p;
}

class Menu
{
  public:
	enum Result { none = 0, signOut = 1, switchServer = 2 };

	bool is_open() const { return open_ || fade_ > 0.01f; }

	void open()
	{
		open_ = true;
		cat_ = account;
		row_ = 0;
		inRows_ = false;
		scroll_ = 0.0f;
		char buf[128];
		jf_gate_auth_text(2, buf, sizeof(buf));
		name_ = buf;
		jf_gate_auth_text(1, buf, sizeof(buf));
		server_ = buf;
		load();
		sure_ = -1;
	}
	// Back from the Seerr sign-in: at the row it was opened from
	void openDiscover()
	{
		open();
		cat_ = discover;
		inRows_ = true;
		const std::vector<Row> list = rows(cat_);
		for (size_t i = 0; i < list.size(); i++) {
			row_ = list[i].id == asked_ ? static_cast<int>(i) : row_;
		}
	}

	// Returns a Result when the person chose something that changes the account
	template <class Feedback>
	int update(const hui::InputFrame &in, float dt, Feedback &fb)
	{
		clock_ += dt;
		fade_ = jfstyle::ease(fade_, open_ ? 1.0f : 0.0f, 14.0f, dt);
		scroll_ = jfstyle::ease(scroll_, scrollTo_, 16.0f, dt);
		if (!open_) {
			return none;
		}
		if (in.nav != hui::Direction::none || in.is_pressed(hui::Action::back)) {
			sure_ = -1;
		}
		if (in.is_pressed(hui::Action::back)) {
			fb.play(hui::audio::Cue::back);
			if (inRows_) {
				inRows_ = false;
			} else {
				open_ = false;
			}
			return none;
		}
		const int step = in.nav == hui::Direction::right ? 1 : in.nav == hui::Direction::left ? -1 : 0;
		const int turn = in.nav == hui::Direction::down ? 1 : in.nav == hui::Direction::up ? -1 : 0;
		const bool press = in.is_pressed(hui::Action::confirm);
		if (!inRows_) {
			if (turn != 0) {
				cat_ = wrap(cat_ + turn, catCount);
				row_ = 0;
				scroll_ = scrollTo_ = 0.0f;
				fb.play(hui::audio::Cue::focus);
			} else if ((press || step > 0) && cat_ != about) {
				inRows_ = true;
				row_ = 0;
				fb.play(hui::audio::Cue::open);
			}
			return none;
		}
		const std::vector<Row> list = rows(cat_);
		const int count = static_cast<int>(list.size());
		if (turn != 0) {
			row_ = wrap(row_ + turn, count);
			fb.play(hui::audio::Cue::focus);
			return none;
		}
		row_ = std::min(row_, count - 1);
		const Row &r = list[static_cast<size_t>(row_)];
		if (step < 0 && r.kind != 1) {
			inRows_ = false;
			fb.play(hui::audio::Cue::back);
			return none;
		}
		if ((!press && step == 0) || r.kind == 0 || (r.kind == 2 && !press)) {
			return none;
		}
		if ((r.id == leave || r.id == seerrForget) && sure_ != r.id) {
			sure_ = r.id;
			fb.play(hui::audio::Cue::focus);
			return none;
		}
		sure_ = -1;
		return change(r.id, step != 0 ? step : 1, press, fb);
	}

	void draw(hui::gfx::DrawList &list, const hui::ui::Fonts &fonts) const
	{
		using hui::gfx::Align;
		using hui::gfx::Color;
		using hui::gfx::Rect;
		if (fade_ < 0.01f) {
			return;
		}
		const Color white{ 1, 1, 1, 1 };
		list.push_opacity(std::min(1.0f, fade_ * 1.3f));
		jfstyle::backdrop(list, clock_, 1.0f);
		const float in = (1.0f - fade_) * 50.0f;

		// ---- who, and the subjects ----
		const float lx = 130.0f - in, lw = 420.0f;
		const float r = 38.0f, fx = lx + r, fy = 178.0f;
		if (::jf::profileTexture()) {
			const float aspect = std::max(0.1f, ::jf::profileAspect());
			const Rect uv = aspect >= 1.0f ? Rect{ 0.0f, (1.0f - 1.0f / aspect) * 0.5f, 1.0f, 1.0f / aspect } : Rect{ (1.0f - aspect) * 0.5f, 0.0f, aspect, 1.0f };
			list.image(::jf::profileTexture(), Rect{ fx - r, fy - r, 2.0f * r, 2.0f * r }, uv, white, r);
		} else {
			jfstyle::initial(list, fonts, name_, fx, fy, r, &jfstyle::purple); // as at the end of the tabs
		}
		const std::string who(fonts.semibold.font->fit(name_.empty() ? "Profile" : name_.c_str(), 32, lw - 100.0f));
		hui::ui::text(list, fonts.semibold, who.c_str(), lx + 96.0f, server_.empty() ? 189.0f : 174.0f, 32, white);
		const std::string where(fonts.regular.font->fit(server_.c_str(), 22, lw - 100.0f));
		hui::ui::text(list, fonts.regular, where.c_str(), lx + 96.0f, 205.0f, 22, white.with_alpha(0.5f));
		float y = 280.0f;
		for (int i = 0; i < catCount; i++) {
			const Rect box{ lx - 8.0f, y, lw, 72.0f };
			const bool here = i == cat_, focused = here && !inRows_;
			if (focused) {
				jfstyle::card(list, box, 24.0f, true);
			} else if (here) {
				list.rounded_rect(box, 24.0f, white.with_alpha(0.12f));
			}
			hui::ui::text(list, fonts.semibold, catName(i), box.x + 32.0f, box.y + 47.0f, 31, focused ? jfstyle::ink : white.with_alpha(here ? 1.0f : 0.62f));
			y += 82.0f;
		}

		// ---- the page ----
		const float rx = 650.0f + in, rw = 1140.0f;
		hui::ui::text(list, fonts.display, catName(cat_), rx + 4.0f, 196.0f, 58, white);
		hui::ui::text(list, fonts.regular, catAbout(cat_), rx + 4.0f, 240.0f, 25, white.with_alpha(0.52f));
		if (cat_ == about) {
			drawAbout(list, fonts, rx + 4.0f, 280.0f, rw);
		} else {
			constexpr float top = 282.0f, bottom = 990.0f, rowH = 98.0f, pitch = 108.0f;
			const std::vector<Row> all = rows(cat_);
			const float full = pitch * static_cast<float>(all.size()) - (pitch - rowH), room = bottom - top;
			scrollTo_ = full <= room || !inRows_ ? 0.0f : std::clamp(pitch * static_cast<float>(row_) + rowH * 0.5f - room * 0.5f, 0.0f, full - room);
			list.push_clip(Rect{ rx - 50.0f, top - 24.0f, rw + 100.0f, room + 40.0f });
			for (int i = 0; i < static_cast<int>(all.size()); i++) {
				const Row &row = all[static_cast<size_t>(i)];
				const Rect box{ rx, top + pitch * static_cast<float>(i) - scroll_, rw, rowH };
				if (box.y > bottom + 20.0f || box.y + rowH < top - 24.0f) {
					continue;
				}
				const bool on = inRows_ && i == row_;
				jfstyle::card(list, box, 26.0f, on);
				const Color text = on ? jfstyle::ink : white;
				const float cy = box.y + rowH * 0.5f, right = box.x + rw - 34.0f;
				float used = 0.0f;
				if (row.toggle >= 0) {
					const Rect sw{ right - 74.0f, cy - 20.0f, 74.0f, 40.0f };
					const bool yes = row.toggle == 1;
					list.rounded_rect(sw, 20.0f, yes ? jfstyle::purple : text.with_alpha(on ? 0.22f : 0.16f));
					list.circle(yes ? sw.x + sw.w - 20.0f : sw.x + 20.0f, cy, 15.0f, white);
					used = 74.0f;
				} else if (!row.value.empty()) {
					const std::string value(fonts.semibold.font->fit(row.value.c_str(), 27, rw * 0.42f));
					const float vw = fonts.semibold.measure(value.c_str(), 27);
					const float pad = row.kind == 1 && on ? 34.0f : 0.0f;
					hui::ui::text(list, fonts.semibold, value.c_str(), right - pad, cy + 9.5f, 27, text.with_alpha(on ? 0.9f : 0.75f), Align::right);
					if (pad > 0.0f) {
						list.triangle(Rect{ right - 15.0f, cy - 8.0f, 16.0f, 16.0f }, jfstyle::purple, 0.0f, 1.5707963f);
						list.triangle(Rect{ right - pad - vw - 34.0f, cy - 8.0f, 16.0f, 16.0f }, jfstyle::purple, 0.0f, -1.5707963f);
					}
					used = vw + 2.0f * pad;
				} else if (row.kind == 2) {
					hui::ui::text(list, fonts.regular, ">", right, cy + 10.0f, 29, text.with_alpha(0.5f), Align::right);
					used = 24.0f;
				}
				hui::ui::text(list, fonts.semibold, row.label.c_str(), box.x + 34.0f, row.hint.empty() ? cy + 10.0f : cy - 5.0f, 30, text);
				const std::string hint(fonts.regular.font->fit(row.hint.c_str(), 22, rw - 68.0f - used - 40.0f));
				hui::ui::text(list, fonts.regular, hint.c_str(), box.x + 34.0f, cy + 28.0f, 22, text.with_alpha(0.56f));
			}
			list.pop_clip();
		}
		const char *keys = !::jfremote::active() ? (inRows_ ? "Left / Right change      Circle back" : "Cross open      Circle close")
			: inRows_ ? "Left / Right  change      Back  to the list" : "OK  open      Back  close";
		hui::ui::text(list, fonts.regular, keys, rx + rw, 1040.0f, 23, white.with_alpha(0.45f), Align::right);
		list.pop_opacity();
	}

  private:
	enum Cat { account, playback, sound, subtitles, appearance, discover, about, catCount };
	static const char *catName(int c)
	{
		static const char *const names[catCount] = { "Account", "Playback", "Sound", "Subtitles", "Appearance", "Discover", "About" };
		return names[c];
	}
	static const char *catAbout(int c)
	{
		static const char *const words[catCount] = { "Who is signed in, and where", "How films and episodes play", "What reaches your TV or soundbar",
			"Which subtitles show, and how they look", "What is on the screen", "Browse and request through Seerr", "" };
		return words[c];
	}
	enum Id { switchTo, leave, nextEpisode, intro, outro, steps, resumeBack, hdr, convert, quality, output, delay, langAudio, subMode, langSub, subSize, subColour,
		subBox, critics, viewers, qr, matchColour, seerrOn, seerrAddress, seerrAccount, seerrForget };
	struct Row {
		int id{ 0 };
		std::string label, value, hint;
		int kind{ 0 };    // 0 shows a fact, 1 changes with left / right (or OK), 2 does something on OK
		int toggle{ -1 }; // 0 or 1: a switch in place of the value
	};

	bool open_{ false };
	float fade_{ 0.0f }, clock_{ 0.0f }, scroll_{ 0.0f };
	mutable float scrollTo_{ 0.0f };
	int cat_{ 0 }, row_{ 0 };
	bool inRows_{ false };
	int audio_{ 0 }, delay_{ 0 }, langAudio_{ 0 }, subMode_{ 0 }, langSub_{ 0 }, subSize_{ 1 }, hdr_{ 0 };
	bool autoNext_{ true }, seerr_{ false };
	int convert_{ 0 }, quality_{ 0 };
	static constexpr int qualityCount = 9;
	static constexpr int qualities[qualityCount] = { 0, 80, 60, 40, 25, 15, 10, 6, 3 }; // megabits a second, 0: as the file is
	static constexpr int stepCount = 5, backCount = 5;
	static constexpr int stepList[stepCount] = { 0, 10, 15, 30, 60 };
	static constexpr int backList[backCount] = { 0, 5, 10, 20, 30 };
	PlayPrefs play_;
	std::string name_, server_, seerrAddress_;
	bool seerrSession_{ false };
	int sure_{ -1 };  // this row was pressed once: what it does cannot be undone, so it takes a second press
	int asked_{ -1 }; // the Seerr row that opened the sign-in

	void load()
	{
		const std::string mode = readText("/data/jf-audio-mode");
		audio_ = mode.rfind("pcm", 0) == 0 ? 2 : mode.rfind("bit", 0) == 0 ? 1 : 0;
		delay_ = std::max(0, std::min(500, std::atoi(readText("/data/jf-audio-delay").c_str())));
		langAudio_ = languageIndex(readText("/data/jf-lang-audio"));
		langSub_ = languageIndex(readText("/data/jf-lang-sub"));
		const std::string sm = readText("/data/jf-sub-mode");
		subMode_ = sm == "on" ? 2 : sm == "auto" ? 1 : 0;
		const std::string ss = readText("/data/jf-sub-size");
		subSize_ = ss == "s" ? 0 : ss == "l" ? 2 : 1;
		autoNext_ = !fileExists("/data/jf-no-autoplay");
		const int gain = std::atoi(readText("/data/jf-hdr-gain").c_str());
		hdr_ = gain >= 100 ? std::min(20, (gain - 100 + 2) / 5) : 0;
		const std::string cv = readText("/data/jf-convert");
		convert_ = cv == "always" ? 1 : cv == "off" ? 2 : 0;
		const int most = std::atoi(readText("/data/jf-quality").c_str());
		quality_ = 0;
		for (int i = 0; i < qualityCount; i++) {
			quality_ = qualities[i] == most ? i : quality_;
		}
		play_ = playPrefs();
		loadLook();
		seerr_ = seerrEnabled();
		seerrAddress_ = readText("/data/jf-seerr");
		seerrSession_ = !readText("/data/jf-seerr-cookie").empty();
	}

	static int wrap(int value, int count) { return ((value % count) + count) % count; }
	// The next of a list of numbers after the one in use
	static int turned(const int *list, int count, int now, int by)
	{
		int at = 0;
		for (int i = 0; i < count; i++) {
			at = list[i] == now ? i : at;
		}
		return list[wrap(at + by, count)];
	}

	std::vector<Row> rows(int cat) const
	{
		static const char *const modes[3] = { "Auto", "Bitstream", "PCM" };
		static const char *const subModes[3] = { "Off", "Auto", "On" };
		static const char *const sizes[3] = { "Small", "Medium", "Large" };
		static const char *const colours[4] = { "White", "Yellow", "Grey", "Cyan" };
		static const char *const skips[3] = { "Show a button", "Skip by itself", "Off" };
		int n = 0;
		const Language *lang = languages(&n);
		std::vector<Row> out;
		switch (cat) {
		case account:
			out.push_back({ switchTo, "Switch server or user", "", "Your other servers, a search of the network, or a new address. Back returns here.", 2 });
			out.push_back({ leave, "Sign out", sure_ == leave ? "Sure?" : "", sure_ == leave ? ::jfremote::words("Press Cross again to sign out.") : "Forgets this sign-in on this device.", 2 });
			break;
		case playback:
			out.push_back({ nextEpisode, "Next episode automatically", "", "An episode that ends goes on to the next one.", 1, autoNext_ ? 1 : 0 });
			out.push_back({ intro, "Intros", skips[play_.intro], "For shows where your server knows where the intro is.", 1 });
			out.push_back({ outro, "End credits", skips[play_.outro], "Skipping an episode's credits goes on to the next one.", 1 });
			out.push_back({ steps, "Buttons beside play", play_.steps == 0 ? std::string("Chapters") : std::to_string(play_.steps) + " seconds",
				"Jump by chapter, or by a number of seconds.", 1 });
			out.push_back({ resumeBack, "Go back a little on resume", play_.resumeBack == 0 ? std::string("Off") : std::to_string(play_.resumeBack) + " seconds",
				"Picks a film up just before where you left it.", 1 });
			{
				static const char *const convertModes[3] = { "Auto", "Always", "Off" };
				out.push_back({ convert, "Server conversion", convertModes[convert_], "Auto: your server converts only what this device cannot play.", 1 });
				out.push_back({ quality, "Streaming quality", quality_ == 0 ? std::string("Original") : std::to_string(qualities[quality_]) + " Mbps",
					convert_ == 2 ? "Has no effect while Server conversion is Off." : "Films above this are converted down to it, for slow connections.", 1 });
			}
			out.push_back({ hdr, "HDR brightness", hdr_ == 0 ? std::string("As mastered") : "+" + std::to_string(hdr_ * 5) + "%",
				::jfremote::words("Where HDR films start. L1 / R1 change it while a film plays."), 1 });
			break;
		case sound:
			out.push_back({ output, "Sound output", modes[audio_], "Auto sends Dolby and DTS untouched when your soundbar takes them.", 1 });
			out.push_back({ delay, "Soundbar delay", std::to_string(delay_) + " ms", "Raise it if voices come after the lips move.", 1 });
			out.push_back({ langAudio, "Audio language", lang[langAudio_].name, "The sound track a film starts with. Auto uses the file's own pick.", 1 });
			break;
		case subtitles:
			out.push_back({ subMode, "Subtitles", subModes[subMode_], "Auto shows them when the sound is in another language.", 1 });
			out.push_back({ langSub, "Subtitle language", lang[langSub_].name, "The language they are picked in.", 1 });
			out.push_back({ subSize, "Size", sizes[subSize_], "On a wide film they sit in the black bar.", 1 });
			out.push_back({ subColour, "Colour", colours[play_.subColour], "Blu-ray and DVD picture subtitles keep their own.", 1 });
			out.push_back({ subBox, "Dark box behind the words", "", "Easier to read over a bright picture.", 1, play_.subBox ? 1 : 0 });
			break;
		case appearance:
			out.push_back({ critics, "Critic scores", "", "The Rotten Tomatoes percentage.", 1, ::jf::look().critics ? 1 : 0 });
			out.push_back({ viewers, "Viewer ratings", "", "The stars, and marks out of ten.", 1, ::jf::look().viewers ? 1 : 0 });
			out.push_back({ matchColour, "Play button matches the film", "", "Takes its colour from the logo of what is playing.", 1, play_.matchColour ? 1 : 0 });
			out.push_back({ qr, "Code to scan", "", "The square in the corner that opens a title's page on your phone.", 1, ::jf::look().qr ? 1 : 0 });
			break;
		case discover:
			out.push_back({ seerrOn, "Discover tab", "", "Browse and request films and shows through Seerr.", 1, seerr_ ? 1 : 0 });
			out.push_back({ seerrAddress, "Seerr address", seerrAddress_.empty() ? std::string("Not set") : seerrAddress_, "Your password is asked for after a new address. Back changes nothing.", 2 });
			out.push_back({ seerrAccount, "Seerr account", seerrSession_ ? "Signed in" : "Not signed in", seerrSession_ ? "Signs in again. Back keeps the sign-in you have." : "Seerr uses your Jellyfin account.", 2 });
			out.push_back({ seerrForget, "Disconnect", sure_ == seerrForget ? "Sure?" : "", sure_ == seerrForget ? ::jfremote::words("Press Cross again to disconnect.") : "Forgets the Seerr sign-in on this device.", 2 });
			break;
		default: break;
		}
		return out;
	}

	template <class Feedback>
	int change(int id, int by, bool press, Feedback &fb)
	{
		static const char *const skipWords[3] = { "button", "auto", "off" };
		int n = 0;
		const Language *lang = languages(&n);
		auto flip = [&](bool &value, const char *path) {
			value = !value;
			writeText(path, value ? "1" : "0");
		};
		hui::audio::Cue cue = hui::audio::Cue::tab;
		switch (id) {
		case switchTo:
			open_ = false;
			fb.play(hui::audio::Cue::open);
			return switchServer;
		case leave:
			open_ = false;
			fb.play(hui::audio::Cue::open);
			return signOut;
		case nextEpisode:
			autoNext_ = !autoNext_;
			if (autoNext_) {
				std::remove("/data/jf-no-autoplay");
			} else {
				writeText("/data/jf-no-autoplay", "1");
			}
			break;
		case intro:
			play_.intro = wrap(play_.intro + by, 3);
			writeText("/data/jf-skip-intro", skipWords[play_.intro]);
			break;
		case outro:
			play_.outro = wrap(play_.outro + by, 3);
			writeText("/data/jf-skip-outro", skipWords[play_.outro]);
			break;
		case steps:
			play_.steps = turned(stepList, stepCount, play_.steps, by);
			writeText("/data/jf-skip-steps", std::to_string(play_.steps));
			break;
		case resumeBack:
			play_.resumeBack = turned(backList, backCount, play_.resumeBack, by);
			writeText("/data/jf-resume-back", std::to_string(play_.resumeBack));
			break;
		case hdr:
			hdr_ = !press ? std::max(0, std::min(20, hdr_ + by)) : (hdr_ + 1) % 21;
			writeText("/data/jf-hdr-gain", std::to_string(100 + 5 * hdr_));
			cue = hui::audio::Cue::tick;
			break;
		case convert:
			convert_ = wrap(convert_ + by, 3);
			writeText("/data/jf-convert", convert_ == 0 ? "auto" : convert_ == 1 ? "always" : "off");
			break;
		case quality:
			quality_ = wrap(quality_ + by, qualityCount);
			writeText("/data/jf-quality", std::to_string(qualities[quality_]));
			break;
		case output:
			audio_ = wrap(audio_ + by, 3);
			writeText("/data/jf-audio-mode", audio_ == 0 ? "auto" : audio_ == 1 ? "bitstream" : "pcm");
			break;
		case delay:
			delay_ = std::max(0, std::min(500, delay_ + 10 * by));
			writeText("/data/jf-audio-delay", std::to_string(delay_));
			cue = hui::audio::Cue::tick;
			break;
		case langAudio:
			langAudio_ = wrap(langAudio_ + by, n);
			writeText("/data/jf-lang-audio", lang[langAudio_].code);
			break;
		case subMode:
			subMode_ = wrap(subMode_ + by, 3);
			writeText("/data/jf-sub-mode", subMode_ == 0 ? "off" : subMode_ == 1 ? "auto" : "on");
			break;
		case langSub:
			langSub_ = wrap(langSub_ + by, n);
			writeText("/data/jf-lang-sub", lang[langSub_].code);
			break;
		case subSize:
			subSize_ = wrap(subSize_ + by, 3);
			writeText("/data/jf-sub-size", subSize_ == 0 ? "s" : subSize_ == 1 ? "m" : "l");
			break;
		case subColour:
			play_.subColour = wrap(play_.subColour + by, 4);
			writeText("/data/jf-sub-colour", std::to_string(play_.subColour));
			break;
		case subBox: flip(play_.subBox, "/data/jf-sub-box"); break;
		case critics: flip(::jf::look().critics, "/data/jf-show-critics"); break;
		case viewers: flip(::jf::look().viewers, "/data/jf-show-viewers"); break;
		case qr: flip(::jf::look().qr, "/data/jf-show-qr"); break;
		case matchColour: flip(play_.matchColour, "/data/jf-play-match"); break;
		case seerrOn:
			seerr_ = !seerr_;
			setSeerrEnabled(seerr_);
			break;
		case seerrAddress:
		case seerrAccount:
			if (!seerr_) {
				seerr_ = true;
				setSeerrEnabled(true);
			}
			::jf::discoverEnabled() = true;
			asked_ = id;
			::jf::discoverGo() = id == seerrAddress ? 1 : 2; // the Discover tab opens at the address or the password
			open_ = false;
			cue = hui::audio::Cue::open;
			break;
		case seerrForget:
			writeText("/data/jf-seerr-cookie", "");
			::jf::discoverGo() = 3;
			seerrSession_ = false;
			cue = hui::audio::Cue::back;
			break;
		default: return none;
		}
		fb.play(cue);
		return none;
	}

	void drawAbout(hui::gfx::DrawList &list, const hui::ui::Fonts &fonts, float x, float y, float w) const
	{
		using hui::gfx::Align;
		using hui::gfx::Color;
		const Color white{ 1, 1, 1, 1 };
		hui::ui::text(list, fonts.display, "Mortalfin", x, y + 40.0f, 60, white);
		char line[160];
		std::snprintf(line, sizeof(line), "Version %s    built %s %s", version(), __DATE__, __TIME__);
		hui::ui::text(list, fonts.regular, line, x, y + 90.0f, 28, white.with_alpha(0.7f));
		hui::ui::text(list, fonts.semibold, "SOFTWARE UPDATES", x, y + 160.0f, 16, white.with_alpha(0.5f), Align::left, 3.0f);
		hui::ui::text(list, fonts.regular, 
#ifdef JF_ANDROID
			"New versions are installed over this one. Your settings and sign-ins stay."
#else
			"Updates arrive as a new build from your computer (build, then deploy)."
#endif
			, x, y + 196.0f, 26,
			white.with_alpha(0.85f));
#ifndef JF_ANDROID
		hui::ui::text(list, fonts.regular, "Close the app on the console first, then deploy.", x, y + 232.0f, 26, white.with_alpha(0.6f));
#endif
		hui::ui::text(list, fonts.semibold, "CREDITS", x, y + 304.0f, 16, white.with_alpha(0.5f), Align::left, 3.0f);
		static const char *const credits[] = {
			"Jellyfin: the media server this app talks to (jellyfin.org)",
			"Seerr: requests and discovery (the Discover tab)",
			"FFmpeg and dav1d: video and sound decoding",
#ifdef JF_ANDROID
			"Vulkan: drawing",
#else
			"Vulkan and the PS5 payload SDK: drawing and running on the console",
#endif
			"hui: the interface kit behind the wheel, the buttons and the glass",
			"stb_image, json-c: pictures and data",
		};
		float cy = y + 340.0f;
		for (const char *c : credits) {
			hui::ui::text(list, fonts.regular, c, x, cy, 24, white.with_alpha(0.8f));
			cy += 40.0f;
		}
		(void)w;
	}
};

} // namespace jfprofile
