#include "screen.h"
#include "config.h"

#include <ncurses.h>
#include <ncursesw/curses.h>
#include <atomic>
#include <cstdio>
#include <cstdlib>

static void init_line_sets();

namespace
{
	std::atomic<bool> g_initialized{false};

	void do_cleanup()
	{
		if (g_initialized.load())
		{
			endwin();
			g_initialized.store(false);
		}
	}
}

void Screen::initialize()
{
	bool expected = false;
	if (!g_initialized.compare_exchange_strong(expected, true))
	{
		// already initialized
		return;
	}

	// Ensure locale is set so ACS/Unicode line drawing works
	setlocale(LC_ALL, "");
	// Initialize ncurses
	initscr();
	raw();
	noecho();
	keypad(stdscr, TRUE);
	// ncurses defaults ESCDELAY to 1000ms — the time it waits for follow-up
	// bytes to recognise ESC-prefixed escape sequences (arrow keys, F-keys,
	// Alt+letter). 100 ms shaves the perceived lag on a bare Esc press while
	// keeping enough headroom for high-latency SSH sessions.
	set_escdelay(100);

	// Colors support — pair indices come from config.h (PAIR_TEXT etc.)
	if (has_colors())
	{
		start_color();
		const Config& cfg = get_config();
		init_pair(PAIR_TEXT,            cfg.text.fg,            cfg.text.bg);
		init_pair(PAIR_SELECTION,       cfg.selection.fg,       cfg.selection.bg);
		init_pair(PAIR_MENU_TITLE,      cfg.menu_title.fg,      cfg.menu_title.bg);
		init_pair(PAIR_MENU,            cfg.menu.fg,            cfg.menu.bg);
		init_pair(PAIR_MENU_HOTKEY,     cfg.menu_hotkey.fg,     cfg.menu_hotkey.bg);
		init_pair(PAIR_DIALOG,          cfg.dialog.fg,          cfg.dialog.bg);
		init_pair(PAIR_DIALOG_INPUT,    cfg.dialog_input.fg,    cfg.dialog_input.bg);
		init_pair(PAIR_BUTTON_NORMAL,   cfg.button_normal.fg,   cfg.button_normal.bg);
		init_pair(PAIR_BUTTON_FOCUSED,  cfg.button_focused.fg,  cfg.button_focused.bg);
		init_pair(PAIR_SHADOW,          cfg.shadow.fg,          cfg.shadow.bg);
		init_pair(PAIR_TARGET,          cfg.target.fg,          cfg.target.bg);
		init_pair(PAIR_ACTIVE_TARGET,   cfg.active_target.fg,   cfg.active_target.bg);
		init_pair(PAIR_SYNTAX_TYPE,      cfg.syntax_type.fg,      cfg.syntax_type.bg);
		init_pair(PAIR_SYNTAX_FUNCTION,  cfg.syntax_function.fg,  cfg.syntax_function.bg);
		init_pair(PAIR_SYNTAX_MACRO,     cfg.syntax_macro.fg,     cfg.syntax_macro.bg);
		init_pair(PAIR_SYNTAX_KEYWORD,   cfg.syntax_keyword.fg,   cfg.syntax_keyword.bg);
		init_pair(PAIR_SYNTAX_NAMESPACE, cfg.syntax_namespace.fg, cfg.syntax_namespace.bg);
		init_pair(PAIR_SYNTAX_MEMBER,    cfg.syntax_member.fg,    cfg.syntax_member.bg);
		init_pair(PAIR_SYNTAX_COMMENT,   cfg.syntax_comment.fg,   cfg.syntax_comment.bg);
		init_pair(PAIR_SYNTAX_STRING,    cfg.syntax_string.fg,    cfg.syntax_string.bg);
		init_pair(PAIR_SYNTAX_NUMBER,    cfg.syntax_number.fg,    cfg.syntax_number.bg);
		attron(COLOR_PAIR(PAIR_TEXT));
	}

	// Ensure cleanup on exit
	std::atexit(do_cleanup);

	init_line_sets();
}

void Screen::cleanup()
{
	do_cleanup();
}

Size Screen::get_size()
{
	int h, w;
	getmaxyx(stdscr, h, w);
	return Size{w, h};
}

void Screen::clear()
{
	::clear();
}

void Screen::show_cursor(bool show)
{
	if (show)
		curs_set(1);
	else
		curs_set(0);
}

void Screen::goto_xy(int x, int y)
{
	move(y, x);
	#ifndef NDEBUG
	refresh();
	#endif
}

void Screen::print(const char* text)
{
	addstr(text);
	#ifndef NDEBUG
	refresh();
	#endif
}

void Screen::print(char c)
{
	addch(c);
	#ifndef NDEBUG
	refresh();
	#endif
}

void Screen::refresh()
{
	::refresh();
}

int Screen::get_key()
{
	int ch = ::getch();
	// In many terminals (especially WSL), Alt+key is sent as ESC followed
	// by the key character. Detect this and encode as 160+letter_index to
	// match the Alt key range expected by handle_keyboard().
	if (ch == 27) // ESC
	{
		nodelay(stdscr, TRUE);
		int next = ::getch();
		nodelay(stdscr, FALSE);
		if (next != ERR)
		{
			if (next >= 'a' && next <= 'z')
				return 160 + (next - 'a' + 1);
			if (next >= 'A' && next <= 'Z')
				return 160 + (next - 'A' + 1);
			// For non-letter Alt combinations, push back and return ESC
			ungetch(next);
		}
	}
	return ch;
}

const char* Screen::get_key_name(int key)
{
	const char* name = ::keyname(key);
	if (name)
		return name;
	else
		return "Unknown";
}

void Screen::set_echo(bool enabled)
{
	if (enabled)
	{
		::echo();
	}
	else
	{
		::noecho();
	}
}

void Screen::set_color_pair(short pairIndex)
{
	attron(COLOR_PAIR(pairIndex));
}

void Screen::define_color_pair(short pairIndex, short fg, short bg)
{
	init_pair(pairIndex, fg, bg);
}

void Screen::enable_mouse(bool on)
{
	if (on)
	{
		mousemask(ALL_MOUSE_EVENTS | REPORT_MOUSE_POSITION, nullptr);
		// Many xterm-compatible terminals also need an explicit DECSET to
		// emit motion events while a button is held — without this, drags
		// arrive as a single press/release pair.
		std::printf("\033[?1003h");
		std::fflush(stdout);
		mouseinterval(0); // no synthesized clicks; we want raw press/release
	}
	else
	{
		mousemask(0, nullptr);
		std::printf("\033[?1003l");
		std::fflush(stdout);
	}
}

bool Screen::is_mouse_key(int key)
{
	return key == KEY_MOUSE;
}

bool Screen::is_resize_key(int key)
{
	return key == KEY_RESIZE;
}

void Screen::set_input_timeout(int ms)
{
	wtimeout(stdscr, ms);
}

MouseEvent Screen::get_mouse_event()
{
	MEVENT ev;
	MouseEvent out{};
	if (getmouse(&ev) != OK)
		return out;
	out.x = ev.x;
	out.y = ev.y;
	out.shift = (ev.bstate & BUTTON_SHIFT) != 0;
	out.ctrl  = (ev.bstate & BUTTON_CTRL)  != 0;
	out.alt   = (ev.bstate & BUTTON_ALT)   != 0;

	if (ev.bstate & BUTTON1_PRESSED)       { out.type = MouseEvent::PRESS;   out.button = 1; }
	else if (ev.bstate & BUTTON1_RELEASED) { out.type = MouseEvent::RELEASE; out.button = 1; }
	else if (ev.bstate & BUTTON3_PRESSED)  { out.type = MouseEvent::PRESS;   out.button = 3; }
	else if (ev.bstate & BUTTON3_RELEASED) { out.type = MouseEvent::RELEASE; out.button = 3; }
#if defined(BUTTON4_PRESSED)
	else if (ev.bstate & BUTTON4_PRESSED)  { out.type = MouseEvent::WHEEL_UP; }
#endif
#if defined(BUTTON5_PRESSED)
	else if (ev.bstate & BUTTON5_PRESSED)  { out.type = MouseEvent::WHEEL_DOWN; }
#endif
	else if (ev.bstate & REPORT_MOUSE_POSITION)
		out.type = MouseEvent::MOVE;
	return out;
}

struct LineSet
{
	cchar_t tl, tr, bl, br;		  // corners
	cchar_t h, v;					// horizontal / vertical
	cchar_t top_t, bottom_t;		 // tees
	cchar_t left_t, right_t;
	cchar_t cross;				   // + junction
};

static LineSet g_line_sets[2];

static void make_box_cchar(cchar_t* out,
						   wchar_t wc,
						   attr_t attrs = 0,
						   short color_pair = 0)
{
	wchar_t buf[2] = { wc, L'\0' };
	// last argument is for extended color info; usually nullptr
	if (setcchar(out, buf, attrs, color_pair, nullptr) == ERR)
	{
#ifndef NDEBUG
		std::cerr << "setcchar failed for char " << std::hex << static_cast<int>(wc) << std::dec << "\n";
#endif
	}
}

static void init_line_sets()
{
	static bool initialized = false;
	if (initialized)
		return;
	initialized = true;
	LineSet& s = g_line_sets[0];
	LineSet& d = g_line_sets[1];

	// Single-line: ┌ ┐ └ ┘ ─ │ ┬ ┴ ├ ┤ ┼
	make_box_cchar(&s.tl,	  L'┌');
	make_box_cchar(&s.tr,	  L'┐');
	make_box_cchar(&s.bl,	  L'└');
	make_box_cchar(&s.br,	  L'┘');
	make_box_cchar(&s.h,	   L'─');
	make_box_cchar(&s.v,	   L'│');
	make_box_cchar(&s.top_t,   L'┬');
	make_box_cchar(&s.bottom_t,L'┴');
	make_box_cchar(&s.left_t,  L'├');
	make_box_cchar(&s.right_t, L'┤');
	make_box_cchar(&s.cross,   L'┼');

	// Double-line: ╔ ╗ ╚ ╝ ═ ║ ╦ ╩ ╠ ╣ ╬
	make_box_cchar(&d.tl,	  L'╔');
	make_box_cchar(&d.tr,	  L'╗');
	make_box_cchar(&d.bl,	  L'╚');
	make_box_cchar(&d.br,	  L'╝');
	make_box_cchar(&d.h,	   L'═');
	make_box_cchar(&d.v,	   L'║');
	make_box_cchar(&d.top_t,   L'╦');
	make_box_cchar(&d.bottom_t,L'╩');
	make_box_cchar(&d.left_t,  L'╠');
	make_box_cchar(&d.right_t, L'╣');
	make_box_cchar(&d.cross,   L'╬');
}


void Screen::draw_rect(const Rect& r, int line_set_index)
{
	if (r.w <= 0 || r.h <= 0)
		return;

	init_line_sets();  // lazy init, safe to call every time

	int max_index = 2;
	if (line_set_index < 0 || line_set_index >= max_index)
		line_set_index = 0;

	const LineSet& ls = g_line_sets[line_set_index];

	int x0 = r.x;
	int y0 = r.y;
	int x1 = r.x + r.w - 1;
	int y1 = r.y + r.h - 1;

	if (x0 > x1 || y0 > y1)
		return;

	// Corners
	mvadd_wch(y0, x0, &ls.tl);
	mvadd_wch(y0, x1, &ls.tr);
	mvadd_wch(y1, x0, &ls.bl);
	mvadd_wch(y1, x1, &ls.br);

	// Horizontal edges
	if (x1 - x0 > 1) {
		int len = x1 - x0 - 1;
		mvhline_set(y0, x0 + 1, &ls.h, len);
		mvhline_set(y1, x0 + 1, &ls.h, len);
	}

	// Vertical edges
	if (y1 - y0 > 1) {
		int len = y1 - y0 - 1;
		mvvline_set(y0 + 1, x0, &ls.v, len);
		mvvline_set(y0 + 1, x1, &ls.v, len);
	}
	#ifndef NDEBUG
	refresh();
	#endif
}

void Screen::draw_hline(const Rect& r, int y, int line_set_index)
{
	if (r.w <= 2)
		return;

	init_line_sets();

	int max_index = 2;
	if (line_set_index < 0 || line_set_index >= max_index)
		line_set_index = 0;

	const LineSet& ls = g_line_sets[line_set_index];

	int x0 = r.x;
	int x1 = r.x + r.w - 1;

	mvadd_wch(y, x0, &ls.left_t);
	mvadd_wch(y, x1, &ls.right_t);
	if (x1 - x0 > 1)
		mvhline_set(y, x0 + 1, &ls.h, x1 - x0 - 1);

	#ifndef NDEBUG
	refresh();
	#endif
}
