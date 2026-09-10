#pragma once

#include "types.h"

struct Config;

// Simple static-only wrapper around ncurses
// All methods are static; initialize() must be called before use.
// The library registers an automatic cleanup on process exit.
class Screen {
public:
	// Initialize ncurses; safe to call multiple times (no-op after first).
	static void initialize();

	// Cleanup ncurses; typically called automatically on exit.
	static void cleanup();

	// Get current screen size.
	static Size get_size();

	// Clear the screen.
	static void clear();

	// Show or hide the cursor.
	static void show_cursor(bool show);

	// Move cursor to (x, y): x is column, y is row (0-based).
	static void goto_xy(int x, int y);

	// Print text at current cursor location.
	static void print(const char* text);

	// Print text at current cursor location.
	static void print(char c);

	// Draw a rectangle (outline) at given Rect.
	static void draw_rect(const Rect& r, int line_set_index=0);

	// Draw a horizontal line with tee connectors at a given row inside a rect.
	static void draw_hline(const Rect& enclosing_rect, int y, int line_set_index=0);

	// Refresh to update the physical screen.
	static void refresh();

	// Get a character (blocking by default).
	static int get_key();

	// Get a human-readable name for a key code.
	static const char* get_key_name(int key);

	// Enable or disable input echoing.
	static void set_echo(bool enabled);

	// Set colors (foreground/background) using ncurses color pair index.
	// Use set_color_pair after initialize() (which calls start_color()).
	static void set_color_pair(short pairIndex);

	// Define a color pair (pairIndex, fg, bg). Safe to call multiple times.
	static void define_color_pair(short pairIndex, short fg, short bg);

	// (Re)define every configurable pair from `cfg`. Takes effect on the next
	// refresh, so it doubles as the live preview for Settings > Colors.
	static void apply_colors(const Config& cfg);

	// Number of colours the terminal supports (8, 16, 256...). Only
	// meaningful after initialize(); -1 before that.
	static int color_count();

	// Enable or disable mouse event reporting. When enabled, mouse events
	// arrive through get_key() as a sentinel value; check with is_mouse_key()
	// and then call get_mouse_event() to read the details.
	static void enable_mouse(bool on);
	static bool is_mouse_key(int key);
	static MouseEvent get_mouse_event();

	// True when get_key() returns the terminal-resize sentinel. After this,
	// call get_size() to obtain the new dimensions.
	static bool is_resize_key(int key);

	// Set the timeout (in ms) that get_key() blocks for input. -1 disables
	// the timeout (the call blocks indefinitely). When a timeout is set and
	// no input arrives, get_key() returns a negative value and callers should
	// treat that as a no-op tick.
	static void set_input_timeout(int ms);
};

