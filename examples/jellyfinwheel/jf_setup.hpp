// The sign-in pages: find or type a server, then sign in as a profile, with a password, or with Quick Connect.
// Drawn over the loading screen while the gate waits for a session (jf_gate_auth_state() is 1 or 2).
// Needs kit.hpp (hui::) and jf_gate.h before it.
#pragma once
#include <string>
#include <vector>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <algorithm>
#include "jf_qr.hpp"
#include "jf_style.hpp"

namespace jfsetup {

struct Cell {
	std::string label;
	char ch{ 0 };    // the character it types, or 0 for a control
	int control{ 0 }; // 1 shift, 2 symbols, 3 space, 4 delete, 5 done
	int col{ 0 }, span{ 1 };
};

class Screen
{
  public:
	enum class Page { servers, signin, quick };
	enum class Purpose { address, user, password };

	// One frame: reads the pad, talks to the gate through jf_gate_auth_*
	template <class Feedback>
	void update(const hui::InputFrame &in, float dt, Feedback &fb)
	{
		clock_ += dt;
		refresh(dt);
		const int state = jf_gate_auth_state();
		busy_ = jf_gate_auth_busy() != 0;
		if (!started_ && state != 0) {
			started_ = true;
			page_ = state == 2 && !chooseOnStart_ ? Page::signin : Page::servers;
			choosing_ = chooseOnStart_;
			chooseOnStart_ = false;
			if (page_ == Page::servers) {
				jf_gate_auth_discover();
			}
			rebuildMenu();
		}
		if (!started_) {
			return;
		}
		// The server was accepted while the person was on the first page
		if (state == 2 && page_ == Page::servers && !keyboardOpen_ && !choosing_ && !waiting_) {
			page_ = Page::signin;
			rebuildMenu();
		}
		if (state == 1 && page_ != Page::servers && !keyboardOpen_) {
			page_ = Page::servers;
			rebuildMenu();
		}
		if (waiting_ && !busy_) {
			waiting_ = false;
			char now[256];
			jf_gate_auth_text(0, now, sizeof(now));
			message_ = now;
			if (!message_.empty()) {
				fb.play(hui::audio::Cue::error);
			} else if (choosing_ && jf_gate_auth_state() == 2) {
				choosing_ = false;
				page_ = Page::signin;
				sel_ = 0;
				rebuildMenu();
			}
		}
		if (busy_ || waiting_) {
			return;
		}
		if (keyboardOpen_) {
			keyboard(in, fb);
			return;
		}
		if (page_ == Page::quick) {
			quick(in, fb);
			return;
		}
		menu(in, fb);
	}

	// Switch server: the pages open on the server chooser, with a way back to the server that is already set
	void chooseServer() { chooseOnStart_ = true; }

	void draw(hui::gfx::DrawList &list, const hui::ui::Fonts &fonts) const
	{
		using hui::gfx::Color;
		using hui::gfx::Rect;
		using hui::gfx::Align;
		const Color white{ 1, 1, 1, 1 };
		jfstyle::backdrop(list, clock_, 1.0f);
		if (!started_) {
			hui::ui::text(list, fonts.display, "Connecting ...", 960.0f, 560.0f, 48, white.with_alpha(0.55f + 0.3f * std::sin(clock_ * 3.0f)), Align::center);
			return;
		}
		if (keyboardOpen_ && !busy_ && !waiting_) {
			const std::string who = purpose_ == Purpose::password && !user_.empty() ? "Password for " + user_ : std::string();
			const char *heading = purpose_ == Purpose::address ? "Server address" : purpose_ == Purpose::user ? "User name" : who.empty() ? "Password" : who.c_str();
			hui::ui::text(list, fonts.display, heading, 960.0f, 190.0f, 60, white, Align::center);
			const char *under = purpose_ == Purpose::address ? "An address like 192.168.1.10:8096, or a name like https://films.example.com" : serverName_.c_str();
			hui::ui::text(list, fonts.regular, under, 960.0f, 244.0f, 26, white.with_alpha(0.55f), Align::center);
			drawKeyboard(list, fonts);
			return;
		}
		// The left side says where you are; the right side is what there is to choose
		const float lx = 150.0f, lw = 600.0f;
		hui::ui::text(list, fonts.semibold, "MORTALFIN", lx + 3.0f, 372.0f, 20, jfstyle::ember, Align::left, 6.0f);
		const char *heading = page_ == Page::servers ? "Choose a server" : page_ == Page::quick ? "Quick Connect" : "Who is watching?";
		hui::ui::text(list, fonts.display, heading, lx, 452.0f, 68, white);
		std::string about;
		if (page_ == Page::servers) {
			about = "Pick a server you have used before, one found on your network, or type its address.";
		} else if (page_ == Page::quick) {
			about = "Sign in without typing a password: approve this TV from a phone or computer.";
		} else {
			about = serverName_.empty() ? std::string("Choose who you are on this server.") : "Signing in to " + serverName_ + ".";
		}
		float y = jfstyle::paragraph(list, fonts.regular, about, lx, 512.0f, 29, lw, 42.0f, white.with_alpha(0.62f));
		if (!message_.empty() && !busy_ && !waiting_) {
			y = jfstyle::paragraph(list, fonts.semibold, message_, lx, y + 26.0f, 27, lw, 38.0f, Color{ 1.0f, 0.56f, 0.50f, 1.0f });
		}
		const Color amber{ 1.0f, 0.78f, 0.35f, 0.85f };
		if (certOff_) {
			y = jfstyle::paragraph(list, fonts.regular, "Certificate check is OFF (/data/jf-tls-insecure): https servers are not verified.", lx, y + 26.0f, 22, lw, 32.0f, amber);
		}
		if (plain_ && page_ == Page::signin) {
			jfstyle::paragraph(list, fonts.regular, "This server does not use encryption (http). That is normal at home; away from home, Quick Connect or https is safer.", lx, y + 26.0f, 22, lw, 32.0f, amber);
		}
		if (busy_ || waiting_) {
			for (int i = 0; i < 3; i++) {
				const float a = 0.5f + 0.5f * std::sin(clock_ * 5.0f - static_cast<float>(i) * 0.9f);
				list.circle(1280.0f + 44.0f * static_cast<float>(i), 540.0f, 11.0f, white.with_alpha(0.2f + 0.7f * a));
			}
			return;
		}
		if (page_ == Page::quick) {
			drawQuick(list, fonts);
			return;
		}
		drawMenu(list, fonts);
	}

  private:
	struct Item {
		std::string label, detail;
		int kind{ 0 }; // servers: 1 found server, 2 type an address, 3 back, 5 used before, 6 search; sign-in: 1 profile, 2 other user, 3 quick connect, 4 change server
		std::string host; // for a server used before: as it is typed
		int port{ 8096 };
		jfstyle::Icon icon{ jfstyle::Icon::none };
		std::string section, tag, userId;
		bool current{ false };
	};

	Page page_{ Page::servers };
	Purpose purpose_{ Purpose::address };
	bool started_{ false }, busy_{ false }, waiting_{ false }, keyboardOpen_{ false };
	bool choosing_{ false }, chooseOnStart_{ false }; // choosing another server while one is already set
	float clock_{ 0.0f }, refreshIn_{ 0.0f };
	std::vector<Item> items_;
	int sel_{ 0 };
	mutable float scroll_{ 0.0f };
	std::string message_, serverName_, quickCode_, quickUrl_;
	mutable std::string qrText_;
	mutable jfqr::Code qrCode_;
	int quickState_{ 0 };
	bool plain_{ false }, certOff_{ false }; // the server is reached without encryption / the certificate check is off
	int searching_{ 0 };
	size_t foundCount_{ 0 };

	// keyboard
	std::string text_, user_, address_{ "192.168.1." };
	bool showText_{ false };
	int kbPage_{ 0 }; // 0 lower, 1 upper, 2 symbols
	int kbRow_{ 1 }, kbCol_{ 0 };
	std::vector<std::vector<Cell>> rows_;

	void refresh(float dt)
	{
		refreshIn_ -= dt;
		if (refreshIn_ > 0.0f) {
			return;
		}
		refreshIn_ = 0.2f;
		char buf[256];
		jf_gate_auth_text(0, buf, sizeof(buf));
		message_ = buf;
		jf_gate_auth_text(1, buf, sizeof(buf));
		serverName_ = buf;
		jf_gate_auth_text(3, buf, sizeof(buf));
		quickCode_ = buf;
		jf_gate_auth_text(4, buf, sizeof(buf));
		quickUrl_ = buf;
		plain_ = quickUrl_.rfind("http://", 0) == 0;
		certOff_ = jf_gate_tls_insecure() != 0;
		quickState_ = jf_gate_auth_quick_state();
		searching_ = jf_gate_auth_discover_state();
		if (started_ && page_ == Page::servers && !keyboardOpen_) {
			char n[8], h[8];
			int p = 0;
			const size_t count = static_cast<size_t>(jf_gate_auth_found(0, n, 1, h, 1, &p));
			if (count != foundCount_) {
				foundCount_ = count;
				rebuildMenu();
			}
		}
	}

	void rebuildMenu()
	{
		using jfstyle::Icon;
		// What was chosen stays chosen when servers are found above it
		const bool had = sel_ < static_cast<int>(items_.size());
		const Item before = had ? items_[static_cast<size_t>(sel_)] : Item();
		items_.clear();
		if (page_ == Page::servers) {
			std::vector<std::string> known;
			JfGateKept k;
			const int kept = jf_gate_auth_kept(-1, nullptr);
			for (int i = 0; i < kept; i++) {
				jf_gate_auth_kept(i, &k);
				Item it;
				it.label = k.name[0] ? k.name : k.server;
				it.detail = (k.user[0] ? std::string(k.user) + "  \xC2\xB7  " : std::string()) + k.server;
				it.kind = 5;
				it.host = k.server;
				it.userId = k.user_id;
				it.icon = Icon::server;
				it.section = "YOUR SERVERS";
				it.current = k.current != 0;
				it.tag = k.current ? "In use" : k.signed_in ? "Signed in" : "";
				items_.push_back(it);
				known.push_back(k.server);
			}
			char name[128], host[64];
			int port = 8096;
			const int count = jf_gate_auth_found(-1, name, sizeof(name), host, sizeof(host), &port);
			for (int i = 0; i < count && i < 12; i++) {
				jf_gate_auth_found(i, name, sizeof(name), host, sizeof(host), &port);
				Item it;
				it.label = name[0] ? name : host;
				it.detail = std::string(host) + ":" + std::to_string(port);
				if (std::find(known.begin(), known.end(), it.detail) != known.end()) {
					continue;
				}
				it.kind = 1;
				it.host = host;
				it.port = port;
				it.icon = Icon::server;
				it.section = "FOUND ON YOUR NETWORK";
				items_.push_back(it);
			}
			Item look;
			look.label = "Search the network";
			look.kind = 6;
			look.icon = Icon::search;
			look.section = "ADD A SERVER";
			items_.push_back(look);
			Item typed;
			typed.label = "Type the address";
			typed.detail = "For a server away from home, or one the search misses";
			typed.kind = 2;
			typed.icon = Icon::type;
			typed.section = "ADD A SERVER";
			items_.push_back(typed);
		} else if (page_ == Page::signin) {
			char name[128];
			const int count = jf_gate_auth_users(-1, name, sizeof(name));
			for (int i = 0; i < count; i++) {
				jf_gate_auth_users(i, name, sizeof(name));
				Item it;
				it.label = name;
				it.kind = 1;
				it.section = "PEOPLE";
				items_.push_back(it);
			}
			if (jf_gate_auth_quick_available() == 1) {
				Item quick;
				quick.label = "Quick Connect";
				quick.detail = "Approve from your phone, with no password to type";
				quick.kind = 3;
				quick.icon = Icon::code;
				quick.section = "OTHER WAYS";
				items_.push_back(quick);
			}
			Item other;
			other.label = count > 0 ? "Another user" : "User name and password";
			other.kind = 2;
			other.icon = Icon::person;
			other.section = "OTHER WAYS";
			items_.push_back(other);
			Item back;
			back.label = "Change server";
			back.kind = 4;
			back.icon = Icon::server;
			back.section = "OTHER WAYS";
			items_.push_back(back);
		}
		if (had) {
			for (size_t i = 0; i < items_.size(); i++) {
				const Item &it = items_[i];
				if (it.kind == before.kind && it.host == before.host && it.userId == before.userId && it.label == before.label) {
					sel_ = static_cast<int>(i);
				}
			}
		}
		sel_ = std::clamp(sel_, 0, std::max(0, static_cast<int>(items_.size()) - 1));
	}

	// The server chooser, from anywhere
	void toServers()
	{
		page_ = Page::servers;
		choosing_ = true;
		message_.clear();
		items_.clear();
		sel_ = 0;
		foundCount_ = 0;
		jf_gate_auth_discover();
		rebuildMenu();
	}

	template <class Feedback>
	void menu(const hui::InputFrame &in, Feedback &fb)
	{
		if (in.nav == hui::Direction::up && sel_ > 0) {
			sel_--;
			fb.play(hui::audio::Cue::focus);
		} else if (in.nav == hui::Direction::down && sel_ + 1 < static_cast<int>(items_.size())) {
			sel_++;
			fb.play(hui::audio::Cue::focus);
		}
		if (page_ == Page::servers && in.is_pressed(hui::Action::west)) {
			jf_gate_auth_discover(); // Square: look again
			fb.play(hui::audio::Cue::tab);
		}
		if (page_ == Page::servers && in.is_pressed(hui::Action::north) && !items_.empty() && items_[static_cast<size_t>(sel_)].kind == 5 &&
			!items_[static_cast<size_t>(sel_)].current) {
			const Item gone = items_[static_cast<size_t>(sel_)]; // Triangle: take it off the list
			jf_gate_auth_forget_kept(gone.host.c_str(), gone.userId.c_str());
			fb.play(hui::audio::Cue::back);
			rebuildMenu();
			return;
		}
		if (page_ == Page::servers && in.is_pressed(hui::Action::back)) {
			leaveChooser(fb);
			return;
		}
		if (page_ == Page::signin && in.is_pressed(hui::Action::back)) {
			fb.play(hui::audio::Cue::back);
			toServers();
			return;
		}
		if (!in.is_pressed(hui::Action::confirm) || items_.empty()) {
			return;
		}
		const Item &it = items_[static_cast<size_t>(sel_)];
		fb.play(hui::audio::Cue::open);
		message_.clear();
		if (page_ == Page::servers) {
			if (it.kind == 6) {
				jf_gate_auth_discover();
				return;
			}
			if (it.kind == 5) {
				waiting_ = true;
				choosing_ = true;
				jf_gate_auth_use_kept(it.host.c_str(), it.userId.c_str());
				return;
			}
			if (it.kind == 1) {
				choosing_ = true;
				address_ = it.host + ":" + std::to_string(it.port);
				waiting_ = true;
				jf_gate_auth_server(it.host.c_str(), it.port);
			} else {
				openKeyboard(Purpose::address, address_);
			}
			return;
		}
		switch (it.kind) {
		case 1:
			user_ = it.label;
			openKeyboard(Purpose::password, "");
			break;
		case 2:
			openKeyboard(Purpose::user, user_);
			break;
		case 3:
			page_ = Page::quick;
			jf_gate_auth_quick_start();
			break;
		case 4:
			toServers();
			break;
		}
	}

	// Back from the chooser: to the server that was in use, still signed in; else to the sign-in page of the one that is set
	template <class Feedback>
	void leaveChooser(Feedback &fb)
	{
		JfGateKept k;
		const int kept = jf_gate_auth_kept(-1, nullptr);
		for (int i = 0; i < kept; i++) {
			jf_gate_auth_kept(i, &k);
			if (k.current) {
				fb.play(hui::audio::Cue::back);
				waiting_ = true;
				message_.clear();
				jf_gate_auth_use_kept(k.server, k.user_id);
				return;
			}
		}
		if (jf_gate_auth_state() != 2) {
			fb.play(hui::audio::Cue::error);
			return;
		}
		fb.play(hui::audio::Cue::back);
		choosing_ = false;
		message_.clear();
		page_ = Page::signin;
		sel_ = 0;
		rebuildMenu();
	}

	template <class Feedback>
	void quick(const hui::InputFrame &in, Feedback &fb)
	{
		if (in.is_pressed(hui::Action::back)) {
			fb.play(hui::audio::Cue::back);
			jf_gate_auth_quick_cancel();
			page_ = Page::signin;
			rebuildMenu();
		}
	}

	void openKeyboard(Purpose p, const std::string &initial)
	{
		purpose_ = p;
		text_ = initial;
		keyboardOpen_ = true;
		showText_ = p != Purpose::password;
		kbPage_ = 0;
		kbRow_ = 1;
		kbCol_ = 0;
		buildKeys();
	}

	void buildKeys()
	{
		static const char *const lower[4] = { "1234567890", "qwertyuiop", "asdfghjkl-", "zxcvbnm._:" };
		static const char *const upper[4] = { "1234567890", "QWERTYUIOP", "ASDFGHJKL-", "ZXCVBNM._:" };
		static const char *const sym[4] = { "!@#$%^&*()", "-_=+[]{};:", "'\"<>,.?/\\|", "~`@#.:/_-+" };
		const char *const *set = kbPage_ == 0 ? lower : kbPage_ == 1 ? upper : sym;
		rows_.assign(5, {});
		for (int r = 0; r < 4; r++) {
			for (int c = 0; c < 10; c++) {
				Cell cell;
				cell.ch = set[r][c];
				cell.label = std::string(1, cell.ch);
				cell.col = c;
				rows_[static_cast<size_t>(r)].push_back(cell);
			}
		}
		auto control = [&](const char *label, int kind, int col, int span) {
			Cell cell;
			cell.label = label;
			cell.control = kind;
			cell.col = col;
			cell.span = span;
			rows_[4].push_back(cell);
		};
		control(kbPage_ == 1 ? "abc" : "ABC", 1, 0, 2);
		control(kbPage_ == 2 ? "abc" : "#+=", 2, 2, 2);
		control("space", 3, 4, 3);
		control("delete", 4, 7, 2);
		control("done", 5, 9, 1);
		kbRow_ = std::min(kbRow_, 4);
		kbCol_ = std::min(kbCol_, 9);
	}

	int keyAt(int row, int col) const
	{
		const auto &r = rows_[static_cast<size_t>(row)];
		int best = 0, bestDistance = 99;
		for (int i = 0; i < static_cast<int>(r.size()); i++) {
			if (col >= r[static_cast<size_t>(i)].col && col < r[static_cast<size_t>(i)].col + r[static_cast<size_t>(i)].span) {
				return i;
			}
			const int d = std::abs(r[static_cast<size_t>(i)].col - col);
			if (d < bestDistance) {
				bestDistance = d;
				best = i;
			}
		}
		return best;
	}

	template <class Feedback>
	void finishKeyboard(Feedback &fb)
	{
		fb.play(hui::audio::Cue::open);
		keyboardOpen_ = false;
		if (purpose_ == Purpose::address) {
			address_ = text_;
			// an address, a name, or https://name (the program looks names up and does the TLS itself)
			std::string host = text_;
			std::string scheme;
			if (host.rfind("https://", 0) == 0) {
				scheme = "https://";
				host = host.substr(8);
			} else if (host.rfind("http://", 0) == 0) {
				scheme = "http://";
				host = host.substr(7);
			}
			while (!host.empty() && host.back() == '/') {
				host.pop_back();
			}
			int port = scheme == "https://" ? 443 : scheme == "http://" ? 80 : 8096;
			const size_t colon = host.rfind(':');
			if (colon != std::string::npos) {
				const int typed = std::atoi(host.c_str() + colon + 1);
				host = host.substr(0, colon);
				if (typed > 0 && typed <= 65535) {
					port = typed;
				}
			}
			host = scheme + host;
			waiting_ = true;
			jf_gate_auth_server(host.c_str(), port);
		} else if (purpose_ == Purpose::user) {
			user_ = text_;
			if (user_.empty()) {
				return;
			}
			openKeyboard(Purpose::password, "");
		} else {
			waiting_ = true;
			jf_gate_auth_password(user_.c_str(), text_.c_str());
			text_.clear();
		}
	}

	template <class Feedback>
	void keyboard(const hui::InputFrame &in, Feedback &fb)
	{
		if (in.is_pressed(hui::Action::back)) {
			fb.play(hui::audio::Cue::back);
			keyboardOpen_ = false;
			text_.clear();
			return;
		}
		if (in.is_pressed(hui::Action::west) && !text_.empty()) {
			text_.pop_back();
			fb.play(hui::audio::Cue::tick);
		}
		if (in.is_pressed(hui::Action::north) && text_.size() < 120) {
			text_ += ' ';
			fb.play(hui::audio::Cue::tick);
		}
		if (in.is_pressed(hui::Action::page_next)) {
			kbPage_ = kbPage_ == 1 ? 0 : 1;
			buildKeys();
			fb.play(hui::audio::Cue::tab);
		}
		if (in.is_pressed(hui::Action::page_prev)) {
			kbPage_ = kbPage_ == 2 ? 0 : 2;
			buildKeys();
			fb.play(hui::audio::Cue::tab);
		}
		if (in.is_pressed(hui::Action::l3) && purpose_ == Purpose::password) {
			showText_ = !showText_;
		}
		if (in.nav != hui::Direction::none) {
			const auto &row = rows_[static_cast<size_t>(kbRow_)];
			const int idx = keyAt(kbRow_, kbCol_);
			const Cell &now = row[static_cast<size_t>(idx)];
			if (in.nav == hui::Direction::left) {
				kbCol_ = row[static_cast<size_t>(idx > 0 ? idx - 1 : static_cast<int>(row.size()) - 1)].col;
			} else if (in.nav == hui::Direction::right) {
				kbCol_ = row[static_cast<size_t>(idx + 1 < static_cast<int>(row.size()) ? idx + 1 : 0)].col;
			} else if (in.nav == hui::Direction::up) {
				kbRow_ = kbRow_ > 0 ? kbRow_ - 1 : 4;
			} else if (in.nav == hui::Direction::down) {
				kbRow_ = kbRow_ < 4 ? kbRow_ + 1 : 0;
			}
			(void)now;
			fb.play(hui::audio::Cue::focus);
		}
		if (!in.is_pressed(hui::Action::confirm)) {
			return;
		}
		const Cell &cell = rows_[static_cast<size_t>(kbRow_)][static_cast<size_t>(keyAt(kbRow_, kbCol_))];
		switch (cell.control) {
		case 0:
			if (text_.size() < 120) {
				text_ += cell.ch;
			}
			fb.play(hui::audio::Cue::tick);
			break;
		case 1:
			kbPage_ = kbPage_ == 1 ? 0 : 1;
			buildKeys();
			break;
		case 2:
			kbPage_ = kbPage_ == 2 ? 0 : 2;
			buildKeys();
			break;
		case 3:
			text_ += ' ';
			fb.play(hui::audio::Cue::tick);
			break;
		case 4:
			if (!text_.empty()) {
				text_.pop_back();
			}
			fb.play(hui::audio::Cue::tick);
			break;
		case 5:
			finishKeyboard(fb);
			break;
		}
	}

	void drawMenu(hui::gfx::DrawList &list, const hui::ui::Fonts &fonts) const
	{
		using hui::gfx::Color;
		using hui::gfx::Rect;
		const Color white{ 1, 1, 1, 1 };
		constexpr float x = 890.0f, w = 880.0f, rowH = 96.0f, pitch = 108.0f, head = 58.0f, top = 130.0f, bottom = 950.0f;
		// where each stands, with the headings between
		std::vector<float> at(items_.size());
		float h = 0.0f;
		for (size_t i = 0; i < items_.size(); i++) {
			if (i == 0 || items_[i].section != items_[i - 1].section) {
				h += i == 0 ? head - 20.0f : head;
			}
			at[i] = h;
			h += pitch;
		}
		const float room = bottom - top;
		float want = h < room ? -(room - h) * 0.5f : 0.0f; // a short list stands in the middle
		if (h > room && !items_.empty()) {
			want = std::clamp(at[static_cast<size_t>(sel_)] + rowH * 0.5f - room * 0.5f, 0.0f, h - room);
		}
		scroll_ += (want - scroll_) * (std::fabs(want - scroll_) > 600.0f ? 1.0f : 0.2f);
		list.push_clip(Rect{ x - 60.0f, top - 20.0f, w + 120.0f, room + 40.0f });
		for (size_t i = 0; i < items_.size(); i++) {
			const Item &it = items_[i];
			const float y = top + at[i] - scroll_;
			if (i == 0 || it.section != items_[i - 1].section) {
				hui::ui::text(list, fonts.semibold, it.section.c_str(), x + 6.0f, y - 18.0f, 17, white.with_alpha(0.45f), hui::gfx::Align::left, 3.5f);
			}
			const Rect box{ x, y, w, rowH };
			const bool on = static_cast<int>(i) == sel_;
			jfstyle::card(list, box, 26.0f, on);
			const Color text = on ? jfstyle::ink : white;
			const float cx = box.x + 62.0f, cy = box.y + rowH * 0.5f;
			if (it.icon == jfstyle::Icon::none) {
				jfstyle::initial(list, fonts, it.label, cx, cy, 29.0f);
			} else {
				list.circle(cx, cy, 29.0f, text.with_alpha(on ? 0.08f : 0.07f));
				jfstyle::icon(list, it.icon, cx, cy, text.with_alpha(0.85f));
			}
			std::string detail = it.detail;
			if (it.kind == 6) {
				detail = searching_ == 1 ? "Looking ..." : foundCount_ > 0 ? "Look again" : searching_ == 2 ? "None found. Is it on, and on this network?" : "Finds Jellyfin servers at home";
				if (searching_ == 1) {
					const float turn = clock_ * 5.0f;
					list.arc(box.x + w - 50.0f, cy, 14.0f, 3.5f, turn, 4.2f, text.with_alpha(0.7f));
				}
			}
			const float tw = w - 120.0f - (it.tag.empty() ? 40.0f : 190.0f);
			const std::string label(fonts.semibold.font->fit(it.label.c_str(), 33, tw));
			hui::ui::text(list, fonts.semibold, label.c_str(), box.x + 116.0f, detail.empty() ? cy + 11.0f : cy - 2.0f, 33, text);
			if (!detail.empty()) {
				const std::string small(fonts.regular.font->fit(detail.c_str(), 23, tw));
				hui::ui::text(list, fonts.regular, small.c_str(), box.x + 116.0f, cy + 30.0f, 23, text.with_alpha(0.58f));
			}
			if (!it.tag.empty()) {
				jfstyle::chip(list, fonts, it.tag.c_str(), box.x + w - 28.0f, cy, it.current ? jfstyle::green : jfstyle::purple, on);
			}
		}
		list.pop_clip();
		if (page_ == Page::servers) {
			::jfremote::offer("Search again", hui::Action::west);
			const bool canForget = !items_.empty() && items_[static_cast<size_t>(sel_)].kind == 5 && !items_[static_cast<size_t>(sel_)].current;
			if (canForget) {
				::jfremote::offer("Forget this server", hui::Action::north);
			}
			const char *line = ::jfremote::active() ? (canForget ? "OK  choose      Hold OK  more      Back  return" : "OK  choose      Back  return")
				: canForget ? "Cross choose      Square search      Triangle forget      Circle back" : "Cross choose      Square search      Circle back";
			hui::ui::text(list, fonts.regular, line, 1770.0f, 1026.0f, 23, white.with_alpha(0.45f), hui::gfx::Align::right);
		} else {
			hui::ui::text(list, fonts.regular, ::jfremote::active() ? "OK  choose      Back  servers" : "Cross choose      Circle servers", 1770.0f, 1026.0f, 23,
				white.with_alpha(0.45f), hui::gfx::Align::right);
		}
	}

	void drawQr(hui::gfx::DrawList &list, const hui::gfx::Rect &box, const std::string &url) const
	{
		using hui::gfx::Color;
		using hui::gfx::Rect;
		if (qrText_ != url) {
			qrCode_ = jfqr::encode(url);
			qrText_ = url;
		}
		if (qrCode_.size <= 0) {
			return;
		}
		list.rounded_rect(box, 22.0f, Color{ 1, 1, 1, 1 });
		const int n = qrCode_.size;
		const int px = std::max(1, static_cast<int>(std::floor(box.w / static_cast<float>(n + 6))));
		const float side = static_cast<float>(px * n);
		const float ox = box.x + (box.w - side) * 0.5f;
		const float oy = box.y + (box.h - side) * 0.5f;
		for (int row = 0; row < n; ++row) {
			int col = 0;
			while (col < n) {
				if (!qrCode_.dark(col, row)) {
					++col;
					continue;
				}
				int end = col;
				while (end < n && qrCode_.dark(end, row)) {
					++end;
				}
				list.rounded_rect(Rect{ ox + static_cast<float>(col * px), oy + static_cast<float>(row * px),
										static_cast<float>((end - col) * px), static_cast<float>(px) },
					0.0f, Color{ 0, 0, 0, 1 });
				col = end;
			}
		}
	}

	void drawQuick(hui::gfx::DrawList &list, const hui::ui::Fonts &fonts) const
	{
		using hui::gfx::Color;
		using hui::gfx::Align;
		const Color white{ 1, 1, 1, 1 };
		const float x = 890.0f, w = 880.0f, cx = x + w * 0.5f;
		if (quickState_ == 1 && !quickCode_.empty()) {
			// the code, a card to each digit
			const float n = static_cast<float>(quickCode_.size()), gap = 14.0f, dw = std::min(120.0f, (w - gap * (n - 1.0f)) / n);
			float at = cx - (dw * n + gap * (n - 1.0f)) * 0.5f;
			for (const char c : quickCode_) {
				const hui::gfx::Rect box{ at, 210.0f, dw, 150.0f };
				jfstyle::card(list, box, 24.0f, false, 1.8f);
				const char digit[2] = { c, 0 };
				hui::ui::text(list, fonts.display, digit, box.cx(), box.y + 106.0f, 88, white, Align::center);
				at += dw + gap;
			}
			hui::ui::text(list, fonts.regular, "On a phone or computer signed in to Jellyfin, open your", cx, 424.0f, 28, white.with_alpha(0.75f), Align::center);
			hui::ui::text(list, fonts.regular, "profile > Quick Connect and type this code.", cx, 464.0f, 28, white.with_alpha(0.75f), Align::center);
			if (!quickUrl_.empty()) {
				drawQr(list, hui::gfx::Rect{ cx - 150.0f, 530.0f, 300.0f, 300.0f }, quickUrl_);
				hui::ui::text(list, fonts.regular, "Or scan this to open that page on your phone.", cx, 884.0f, 26, white.with_alpha(0.6f), Align::center);
			}
		} else {
			hui::ui::text(list, fonts.regular, quickState_ == -1 ? ::jfremote::words("That did not work. Press Circle to go back.") : "Asking the server for a code ...",
				cx, 540.0f, 34, white.with_alpha(0.75f), Align::center);
		}
		hui::ui::text(list, fonts.regular, ::jfremote::words("Circle: back"), 1770.0f, 1026.0f, 23, white.with_alpha(0.45f), Align::right);
	}

	void drawKeyboard(hui::gfx::DrawList &list, const hui::ui::Fonts &fonts) const
	{
		using hui::gfx::Color;
		using hui::gfx::Rect;
		using hui::gfx::Align;
		// the text so far
		const Rect field{ 444.0f, 318.0f, 1032.0f, 88.0f };
		list.bordered_rect(field, 26.0f, Color{ 1, 1, 1, 0.07f }, 2.0f, jfstyle::purple.with_alpha(0.9f));
		std::string shown = text_;
		if (!showText_) {
			shown.assign(text_.size(), '*');
		}
		if (shown.size() > 34) {
			shown = shown.substr(shown.size() - 34);
		}
		hui::ui::text(list, fonts.semibold, shown.c_str(), field.x + 32.0f, field.y + 59.0f, 42, Color{ 1, 1, 1, 1 });
		const float width = shown.empty() ? 0.0f : fonts.semibold.measure(shown.c_str(), 42);
		const float blink = 0.5f + 0.5f * std::sin(clock_ * 7.0f);
		list.rounded_rect(Rect{ field.x + 36.0f + width, field.y + 22.0f, 3.0f, 44.0f }, 1.5f, Color{ 1, 1, 1, 0.35f + 0.55f * blink });
		// the keys
		const float kw = 96.0f, kh = 84.0f, gap = 8.0f;
		const float x0 = 960.0f - (10.0f * (kw + gap) - gap) * 0.5f;
		const float y0 = 470.0f;
		for (int r = 0; r < 5; r++) {
			for (const Cell &c : rows_[static_cast<size_t>(r)]) {
				const Rect box{ x0 + c.col * (kw + gap), y0 + r * (kh + gap), c.span * kw + (c.span - 1) * gap, kh };
				const bool on = r == kbRow_ && &c == &rows_[static_cast<size_t>(r)][static_cast<size_t>(keyAt(kbRow_, kbCol_))];
				jfstyle::card(list, box, 20.0f, on, c.control ? 1.0f : 1.6f);
				if (c.control == 5 && !on) {
					list.rounded_rect(box, 20.0f, jfstyle::purple.with_alpha(0.6f));
				}
				hui::ui::text(list, fonts.semibold, c.label.c_str(), box.cx(), box.y + (c.control ? 52.0f : 55.0f), c.control ? 27 : 36,
					on ? jfstyle::ink : Color{ 1, 1, 1, 0.88f }, Align::center);
			}
		}
		if (purpose_ == Purpose::password) {
			::jfremote::offer("Show or hide password", hui::Action::l3);
		}
		const char *hint = ::jfremote::active() ? "OK  type      Back  cancel" : purpose_ == Purpose::password
			? "Cross type   Square delete   Triangle space   L1 symbols   R1 capitals   L3 show   Circle back"
			: "Cross type   Square delete   Triangle space   L1 symbols   R1 capitals   Circle back";
		hui::ui::text(list, fonts.regular, hint, 960.0f, 1000.0f, 24, Color{ 1, 1, 1, 0.5f }, Align::center);
	}
};

} // namespace jfsetup
