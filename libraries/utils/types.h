#pragma once

#include <cstddef>
#include <cstdint>
#include <ostream>
#include <algorithm>
#include <functional>
#include <memory>
#include <filesystem>
#include "xstring.h"
#include "serialization.h"

using std::filesystem::path;

// Integer 2D geometry primitives: Point, Size, Rect

struct Point {
	int x{0};
	int y{0};

	// Constructors
	constexpr Point() = default;
	constexpr Point(int x_, int y_) : x(x_), y(y_) {}

	// Unary operators
	constexpr Point operator+() const { return *this; }
	constexpr Point operator-() const { return Point{-x, -y}; }

	// Compound assignment (constexpr-friendly)
	constexpr Point& operator+=(const Point& rhs) { x += rhs.x; y += rhs.y; return *this; }
	constexpr Point& operator-=(const Point& rhs) { x -= rhs.x; y -= rhs.y; return *this; }
	constexpr Point& operator*=(int k) { x *= k; y *= k; return *this; }
	constexpr Point& operator/=(int k) { x /= k; y /= k; return *this; }

	// Equality
	friend constexpr bool operator==(const Point& a, const Point& b) { return a.x == b.x && a.y == b.y; }
	friend constexpr bool operator!=(const Point& a, const Point& b) { return !(a == b); }

	SERIALIZE_THIS
	{
		SERIALIZE(x);
		SERIALIZE(y);
	}
};

// Free operators for Point
inline constexpr Point operator+(Point a, const Point& b) { a += b; return a; }
inline constexpr Point operator-(Point a, const Point& b) { a -= b; return a; }
inline constexpr Point operator*(Point a, int k) { a *= k; return a; }
inline constexpr Point operator*(int k, Point a) { a *= k; return a; }
inline constexpr Point operator/(Point a, int k) { a /= k; return a; }
inline bool operator<(const Point& a, const Point& b) {
	if (a.y != b.y) return a.y < b.y;
	return a.x < b.x;
}
inline bool operator>(const Point& a, const Point& b)
{
	return b < a;
}

inline bool operator<=(const Point& a, const Point& b)
{
	return !(a > b);
}

inline bool operator>=(const Point& a, const Point& b)
{
	return !(a < b);
}

inline std::ostream& operator<<(std::ostream& os, const Point& p)
{
	return os << "Point(" << p.x << ", " << p.y << ")";
}

struct Size {
	int w{0};
	int h{0};

	constexpr Size() = default;
	constexpr Size(int w_, int h_) : w(w_), h(h_) {}

	// Normalization to non-negative
	void normalize_nonnegative() { if (w < 0) w = -w; if (h < 0) h = -h; }

	// Compound assignment (constexpr-friendly)
	constexpr Size& operator+=(const Size& rhs) { w += rhs.w; h += rhs.h; return *this; }
	constexpr Size& operator-=(const Size& rhs) { w -= rhs.w; h -= rhs.h; return *this; }
	constexpr Size& operator*=(int k) { w *= k; h *= k; return *this; }
	constexpr Size& operator/=(int k) { w /= k; h /= k; return *this; }

	friend constexpr bool operator==(const Size& a, const Size& b) { return a.w == b.w && a.h == b.h; }
	friend constexpr bool operator!=(const Size& a, const Size& b) { return !(a == b); }

	SERIALIZE_THIS
	{
		SERIALIZE(w);
		SERIALIZE(h);
	}
};

inline constexpr Size operator+(Size a, const Size& b) { a += b; return a; }
inline constexpr Size operator-(Size a, const Size& b) { a -= b; return a; }
inline constexpr Size operator*(Size a, int k) { a *= k; return a; }
inline constexpr Size operator*(int k, Size a) { a *= k; return a; }
inline constexpr Size operator/(Size a, int k) { a /= k; return a; }

inline std::ostream& operator<<(std::ostream& os, const Size& s) {
	return os << "Size(" << s.w << ", " << s.h << ")";
}

struct Rect {
	int x{0};
	int y{0};
	int w{0};
	int h{0};

	constexpr Rect() = default;
	constexpr Rect(int x_, int y_, int w_, int h_) : x(x_), y(y_), w(w_), h(h_) {}
	constexpr Rect(Point p, Size s) : x(p.x), y(p.y), w(s.w), h(s.h) {}

	// Derived properties
	constexpr int left() const { return x; }
	constexpr int top() const { return y; }
	constexpr int right() const { return x + w; }
	constexpr int bottom() const { return y + h; }
	constexpr Point origin() const { return Point{x, y}; }
	constexpr Size size() const { return Size{w, h}; }

	// Normalization: ensure w/h non-negative; adjust origin accordingly
	void normalize() {
		if (w < 0) { x += w; w = -w; }
		if (h < 0) { y += h; h = -h; }
	}

	// Geometry ops
	bool contains(Point p) const { return p.x >= left() && p.x < right() && p.y >= top() && p.y < bottom(); }
	bool contains(Rect r) const { return r.left() >= left() && r.top() >= top() && r.right() <= right() && r.bottom() <= bottom(); }
	bool intersects(Rect r) const { return !(r.right() <= left() || r.left() >= right() || r.bottom() <= top() || r.top() >= bottom()); }

	Rect intersection(Rect r) const {
		int nx = std::max(left(), r.left());
		int ny = std::max(top(), r.top());
		int nr = std::min(right(), r.right());
		int nb = std::min(bottom(), r.bottom());
		if (nr <= nx || nb <= ny) return Rect{}; // empty
		return Rect{nx, ny, nr - nx, nb - ny};
	}

	Rect united(Rect r) const {
		int nx = std::min(left(), r.left());
		int ny = std::min(top(), r.top());
		int nr = std::max(right(), r.right());
		int nb = std::max(bottom(), r.bottom());
		return Rect{nx, ny, nr - nx, nb - ny};
	}

	// Translations and resizing
	Rect translated(Point d) const { return Rect{x + d.x, y + d.y, w, h}; }
	Rect grown(Size s) const { return Rect{x-s.w, y-s.h, w + 2*s.w, h + 2*s.h}; }
	Rect shrinked(Size s) const { return Rect{x+s.w, y+s.h, w - 2*s.w, h - 2*s.h}; }

	// Compound assignment for translation and size change
	Rect& operator+=(Point d) { x += d.x; y += d.y; return *this; }
	Rect& operator-=(Point d) { x -= d.x; y -= d.y; return *this; }
	Rect& operator+=(Size s) { w += s.w; h += s.h; return *this; }
	Rect& operator-=(Size s) { w -= s.w; h -= s.h; return *this; }

	friend constexpr bool operator==(const Rect& a, const Rect& b) { return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h; }
	friend constexpr bool operator!=(const Rect& a, const Rect& b) { return !(a == b); }

	SERIALIZE_THIS
	{
		SERIALIZE(x);
		SERIALIZE(y);
		SERIALIZE(w);
		SERIALIZE(h);
	}
};

// Free operators for Rect
inline Rect operator+(Rect r, Point d) { r += d; return r; }
inline Rect operator-(Rect r, Point d) { r -= d; return r; }
inline Rect operator+(Rect r, Size s) { r += s; return r; }
inline Rect operator-(Rect r, Size s) { r -= s; return r; }

inline std::ostream& operator<<(std::ostream& os, const Rect& rc) {
	return os << "Rect(" << rc.x << ", " << rc.y << ", " << rc.w << ", " << rc.h << ")";
}

// Hash support for unordered_map/set
namespace std {
	template<> struct hash<Point> {
		size_t operator()(const Point& p) const noexcept {
			return (static_cast<size_t>(p.x) * 73856093u) ^ (static_cast<size_t>(p.y) * 19349663u);
		}
	};
	template<> struct hash<Size> {
		size_t operator()(const Size& s) const noexcept {
			return (static_cast<size_t>(s.w) * 83492791u) ^ (static_cast<size_t>(s.h) * 2654435761u);
		}
	};
	template<> struct hash<Rect> {
		size_t operator()(const Rect& r) const noexcept {
			size_t h1 = static_cast<size_t>(r.x) * 73856093u;
			size_t h2 = static_cast<size_t>(r.y) * 19349663u;
			size_t h3 = static_cast<size_t>(r.w) * 83492791u;
			size_t h4 = static_cast<size_t>(r.h) * 2654435761u;
			return ((h1 ^ h2) ^ (h3 << 1)) ^ (h4 << 2);
		}
	};
}



class ScreenBuffer;

struct MouseEvent
{
	enum Type
	{
		NONE,
		PRESS,
		RELEASE,
		DRAG,
		MOVE,
		WHEEL_UP,
		WHEEL_DOWN
	};
	Type type{NONE};
	int  button{0}; // 1 = left, 2 = middle, 3 = right; 0 if not a button event
	int  x{0};
	int  y{0};
	bool shift{false};
	bool ctrl{false};
	bool alt{false};
};

class Drawable
{
public:
	virtual ~Drawable() = default;
	virtual void draw(ScreenBuffer& buf) const = 0;
	virtual void place_cursor() const {}
	// True if this drawable wants the terminal cursor to be visible (and
	// positioned by place_cursor()). Most modals / windows return false.
	virtual bool wants_cursor() const { return false; }
	virtual void handle_key(int key) { (void)key; }
	// Returns true if the event was consumed.
	virtual bool handle_mouse(const MouseEvent& e) { (void)e; return false; }
};

typedef std::shared_ptr<Drawable> DrawablePtr;

class NamedObject
{
public:
	virtual ~NamedObject() = default;
	virtual xstring get_name() const = 0;
};

typedef std::shared_ptr<NamedObject> NamedObjectPtr;