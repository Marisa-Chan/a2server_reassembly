#ifndef CORE_GEOM_H
#define CORE_GEOM_H

#include <algorithm>
#include <cstdint>

struct Point;
struct Rect;

struct Size {
    int32_t cx = 0;
    int32_t cy = 0;

    constexpr Size() = default;
    constexpr Size(int32_t init_cx, int32_t init_cy) : cx(init_cx), cy(init_cy) {}
    constexpr explicit Size(uint32_t dw)
        : cx(static_cast<int16_t>(dw & 0xFFFFu)),
          cy(static_cast<int16_t>((dw >> 16) & 0xFFFFu)) {}
    inline Size(Point pt);

#ifdef _WINDEF_
    Size(const SIZE& s) : cx(static_cast<int32_t>(s.cx)), cy(static_cast<int32_t>(s.cy)) {}
    operator SIZE() const {
        SIZE s;
        s.cx = this->cx;
        s.cy = this->cy;
        return s;
    }
#endif

    constexpr bool operator==(Size other) const {
        return this->cx == other.cx && this->cy == other.cy;
    }

    constexpr bool operator!=(Size other) const {
        return !(*this == other);
    }

    void operator+=(Size other) {
        this->cx += other.cx;
        this->cy += other.cy;
    }

    void operator-=(Size other) {
        this->cx -= other.cx;
        this->cy -= other.cy;
    }

    constexpr Size operator+(Size other) const {
        return Size(this->cx + other.cx, this->cy + other.cy);
    }

    constexpr Size operator-(Size other) const {
        return Size(this->cx - other.cx, this->cy - other.cy);
    }

    constexpr Size operator-() const {
        return Size(-this->cx, -this->cy);
    }
};

struct Point {
    int32_t x = 0;
    int32_t y = 0;

    constexpr Point() = default;
    constexpr Point(int32_t init_x, int32_t init_y) : x(init_x), y(init_y) {}
    constexpr Point(Size sz) : x(sz.cx), y(sz.cy) {}
    constexpr explicit Point(uint32_t dw)
        : x(static_cast<int16_t>(dw & 0xFFFFu)),
          y(static_cast<int16_t>((dw >> 16) & 0xFFFFu)) {}

#ifdef _WINDEF_
    Point(const POINT& p) : x(static_cast<int32_t>(p.x)), y(static_cast<int32_t>(p.y)) {}
    operator POINT() const {
        POINT p;
        p.x = this->x;
        p.y = this->y;
        return p;
    }
#endif

    void Offset(int32_t x_offset, int32_t y_offset) {
        this->x += x_offset;
        this->y += y_offset;
    }

    void Offset(Point pt) {
        this->x += pt.x;
        this->y += pt.y;
    }

    void Offset(Size sz) {
        this->x += sz.cx;
        this->y += sz.cy;
    }

    constexpr bool operator==(Point other) const {
        return this->x == other.x && this->y == other.y;
    }

    constexpr bool operator!=(Point other) const {
        return !(*this == other);
    }

    void operator+=(Size sz) {
        this->x += sz.cx;
        this->y += sz.cy;
    }

    void operator-=(Size sz) {
        this->x -= sz.cx;
        this->y -= sz.cy;
    }

    void operator+=(Point other) {
        this->x += other.x;
        this->y += other.y;
    }

    void operator-=(Point other) {
        this->x -= other.x;
        this->y -= other.y;
    }

    constexpr Point operator+(Size sz) const {
        return Point(this->x + sz.cx, this->y + sz.cy);
    }

    constexpr Point operator-(Size sz) const {
        return Point(this->x - sz.cx, this->y - sz.cy);
    }

    constexpr Point operator+(Point other) const {
        return Point(this->x + other.x, this->y + other.y);
    }

    constexpr Size operator-(Point other) const {
        return Size(this->x - other.x, this->y - other.y);
    }

    constexpr Point operator-() const {
        return Point(-this->x, -this->y);
    }
};

inline Size::Size(Point pt) : cx(pt.x), cy(pt.y) {}

struct Rect {
    int32_t left = 0;
    int32_t top = 0;
    int32_t right = 0;
    int32_t bottom = 0;

    constexpr Rect() = default;
    constexpr Rect(int32_t l, int32_t t, int32_t r, int32_t b) : left(l), top(t), right(r), bottom(b) {}
    constexpr Rect(Point top_left, Size sz)
        : left(top_left.x), top(top_left.y), right(top_left.x + sz.cx), bottom(top_left.y + sz.cy) {}
    constexpr Rect(Point top_left, Point bottom_right)
        : left(top_left.x), top(top_left.y), right(bottom_right.x), bottom(bottom_right.y) {}
    explicit Rect(const Rect* src)
        : left(src != nullptr ? src->left : 0),
          top(src != nullptr ? src->top : 0),
          right(src != nullptr ? src->right : 0),
          bottom(src != nullptr ? src->bottom : 0) {}

#ifdef _WINDEF_
    Rect(const RECT& r)
        : left(static_cast<int32_t>(r.left)),
          top(static_cast<int32_t>(r.top)),
          right(static_cast<int32_t>(r.right)),
          bottom(static_cast<int32_t>(r.bottom)) {}
    explicit Rect(const RECT* r)
        : left(r != nullptr ? static_cast<int32_t>(r->left) : 0),
          top(r != nullptr ? static_cast<int32_t>(r->top) : 0),
          right(r != nullptr ? static_cast<int32_t>(r->right) : 0),
          bottom(r != nullptr ? static_cast<int32_t>(r->bottom) : 0) {}
    operator RECT() const {
        RECT r;
        r.left = this->left;
        r.top = this->top;
        r.right = this->right;
        r.bottom = this->bottom;
        return r;
    }
#endif

    constexpr int32_t Width() const {
        return this->right - this->left;
    }

    constexpr int32_t Height() const {
        return this->bottom - this->top;
    }

    constexpr Size GetSize() const {
        return Size(this->right - this->left, this->bottom - this->top);
    }

    constexpr Point TopLeft() const {
        return Point(this->left, this->top);
    }

    constexpr Point BottomRight() const {
        return Point(this->right, this->bottom);
    }

    constexpr Point CenterPoint() const {
        return Point((this->left + this->right) / 2, (this->top + this->bottom) / 2);
    }

    constexpr bool IsRectEmpty() const {
        return this->left >= this->right || this->top >= this->bottom;
    }

    constexpr bool IsRectNull() const {
        return this->left == 0 && this->top == 0 && this->right == 0 && this->bottom == 0;
    }

    constexpr bool PtInRect(Point pt) const {
        return pt.x >= this->left && pt.x < this->right && pt.y >= this->top && pt.y < this->bottom;
    }

    void SetRect(int32_t l, int32_t t, int32_t r, int32_t b) {
        this->left = l;
        this->top = t;
        this->right = r;
        this->bottom = b;
    }

    void SetRect(Point top_left, Point bottom_right) {
        this->left = top_left.x;
        this->top = top_left.y;
        this->right = bottom_right.x;
        this->bottom = bottom_right.y;
    }

    void SetRectEmpty() {
        this->left = 0;
        this->top = 0;
        this->right = 0;
        this->bottom = 0;
    }

    void CopyRect(const Rect* src) {
        if (src != nullptr) {
            *this = *src;
        }
    }

    void CopyRect(const Rect& src) {
        *this = src;
    }

    bool EqualRect(const Rect* other) const {
        return other != nullptr && *this == *other;
    }

    bool EqualRect(const Rect& other) const {
        return *this == other;
    }

    void InflateRect(int32_t x, int32_t y) {
        this->left -= x;
        this->top -= y;
        this->right += x;
        this->bottom += y;
    }

    void InflateRect(Size sz) {
        this->InflateRect(sz.cx, sz.cy);
    }

    void InflateRect(int32_t l, int32_t t, int32_t r, int32_t b) {
        this->left -= l;
        this->top -= t;
        this->right += r;
        this->bottom += b;
    }

    void InflateRect(const Rect* r) {
        if (r != nullptr) {
            this->InflateRect(r->left, r->top, r->right, r->bottom);
        }
    }

    void InflateRect(const Rect& r) {
        this->InflateRect(r.left, r.top, r.right, r.bottom);
    }

    void DeflateRect(int32_t x, int32_t y) {
        this->InflateRect(-x, -y);
    }

    void DeflateRect(Size sz) {
        this->InflateRect(-sz.cx, -sz.cy);
    }

    void DeflateRect(int32_t l, int32_t t, int32_t r, int32_t b) {
        this->left += l;
        this->top += t;
        this->right -= r;
        this->bottom -= b;
    }

    void DeflateRect(const Rect* r) {
        if (r != nullptr) {
            this->DeflateRect(r->left, r->top, r->right, r->bottom);
        }
    }

    void DeflateRect(const Rect& r) {
        this->DeflateRect(r.left, r.top, r.right, r.bottom);
    }

    void OffsetRect(int32_t x, int32_t y) {
        this->left += x;
        this->top += y;
        this->right += x;
        this->bottom += y;
    }

    void OffsetRect(Point pt) {
        this->OffsetRect(pt.x, pt.y);
    }

    void OffsetRect(Size sz) {
        this->OffsetRect(sz.cx, sz.cy);
    }

    void NormalizeRect() {
        if (this->left > this->right) {
            std::swap(this->left, this->right);
        }
        if (this->top > this->bottom) {
            std::swap(this->top, this->bottom);
        }
    }

    bool IntersectRect(const Rect& r1, const Rect& r2) {
        if (r1.IsRectEmpty() || r2.IsRectEmpty()) {
            this->SetRectEmpty();
            return false;
        }
        const int32_t l = (std::max)(r1.left, r2.left);
        const int32_t t = (std::max)(r1.top, r2.top);
        const int32_t r = (std::min)(r1.right, r2.right);
        const int32_t b = (std::min)(r1.bottom, r2.bottom);
        if (l >= r || t >= b) {
            this->SetRectEmpty();
            return false;
        }
        this->SetRect(l, t, r, b);
        return true;
    }

    bool IntersectRect(const Rect* r1, const Rect* r2) {
        if (r1 == nullptr || r2 == nullptr) {
            this->SetRectEmpty();
            return false;
        }
        return this->IntersectRect(*r1, *r2);
    }

    bool UnionRect(const Rect& r1, const Rect& r2) {
        const bool e1 = r1.IsRectEmpty();
        const bool e2 = r2.IsRectEmpty();
        if (e1 && e2) {
            this->SetRectEmpty();
            return false;
        }
        if (e1) {
            *this = r2;
            return true;
        }
        if (e2) {
            *this = r1;
            return true;
        }
        this->SetRect(
            (std::min)(r1.left, r2.left),
            (std::min)(r1.top, r2.top),
            (std::max)(r1.right, r2.right),
            (std::max)(r1.bottom, r2.bottom)
        );
        return true;
    }

    bool UnionRect(const Rect* r1, const Rect* r2) {
        if (r1 == nullptr || r2 == nullptr) {
            this->SetRectEmpty();
            return false;
        }
        return this->UnionRect(*r1, *r2);
    }

    bool SubtractRect(const Rect& src1, const Rect& src2) {
        Rect r1 = src1;
        const Rect r2 = src2;
        if (r1.IsRectEmpty()) {
            this->SetRectEmpty();
            return false;
        }
        Rect inter;
        if (!inter.IntersectRect(r1, r2)) {
            *this = r1;
            return true;
        }
        const bool cover_h = (r2.left <= r1.left && r2.right >= r1.right);
        const bool cover_v = (r2.top <= r1.top && r2.bottom >= r1.bottom);
        if (cover_h && cover_v) {
            this->SetRectEmpty();
            return false;
        }
        if (cover_h) {
            if (r2.top <= r1.top) {
                r1.top = r2.bottom;
            } else if (r2.bottom >= r1.bottom) {
                r1.bottom = r2.top;
            }
        } else if (cover_v) {
            if (r2.left <= r1.left) {
                r1.left = r2.right;
            } else if (r2.right >= r1.right) {
                r1.right = r2.left;
            }
        }
        *this = r1;
        return !this->IsRectEmpty();
    }

    bool SubtractRect(const Rect* src1, const Rect* src2) {
        if (src1 == nullptr || src2 == nullptr) {
            this->SetRectEmpty();
            return false;
        }
        return this->SubtractRect(*src1, *src2);
    }

    constexpr bool operator==(const Rect& other) const {
        return this->left == other.left && this->top == other.top &&
               this->right == other.right && this->bottom == other.bottom;
    }

    constexpr bool operator!=(const Rect& other) const {
        return !(*this == other);
    }

    void operator+=(Point pt) {
        this->OffsetRect(pt);
    }

    void operator+=(Size sz) {
        this->OffsetRect(sz);
    }

    void operator+=(const Rect* r) {
        this->InflateRect(r);
    }

    void operator-=(Point pt) {
        this->OffsetRect(-pt.x, -pt.y);
    }

    void operator-=(Size sz) {
        this->OffsetRect(-sz.cx, -sz.cy);
    }

    void operator-=(const Rect* r) {
        this->DeflateRect(r);
    }

    void operator&=(const Rect& other) {
        this->IntersectRect(*this, other);
    }

    void operator|=(const Rect& other) {
        this->UnionRect(*this, other);
    }

    Rect operator+(Point pt) const {
        Rect r(*this);
        r.OffsetRect(pt);
        return r;
    }

    Rect operator-(Point pt) const {
        Rect r(*this);
        r.OffsetRect(-pt.x, -pt.y);
        return r;
    }

    Rect operator+(Size sz) const {
        Rect r(*this);
        r.OffsetRect(sz);
        return r;
    }

    Rect operator-(Size sz) const {
        Rect r(*this);
        r.OffsetRect(-sz.cx, -sz.cy);
        return r;
    }

    Rect operator&(const Rect& other) const {
        Rect r;
        r.IntersectRect(*this, other);
        return r;
    }

    Rect operator|(const Rect& other) const {
        Rect r;
        r.UnionRect(*this, other);
        return r;
    }
};

#endif // CORE_GEOM_H

#if defined(_WINDEF_) && !defined(CORE_GEOM_WIN32_H)
#define CORE_GEOM_WIN32_H

inline RECT ToWinRect(const Rect& r) {
    RECT out;
    out.left = r.left;
    out.top = r.top;
    out.right = r.right;
    out.bottom = r.bottom;
    return out;
}

inline Rect FromWinRect(const RECT& r) {
    return Rect(static_cast<int32_t>(r.left), static_cast<int32_t>(r.top),
                static_cast<int32_t>(r.right), static_cast<int32_t>(r.bottom));
}

inline POINT ToWinPoint(Point p) {
    POINT out;
    out.x = p.x;
    out.y = p.y;
    return out;
}

inline Point FromWinPoint(const POINT& p) {
    return Point(static_cast<int32_t>(p.x), static_cast<int32_t>(p.y));
}

inline SIZE ToWinSize(Size s) {
    SIZE out;
    out.cx = s.cx;
    out.cy = s.cy;
    return out;
}

inline Size FromWinSize(const SIZE& s) {
    return Size(static_cast<int32_t>(s.cx), static_cast<int32_t>(s.cy));
}

#endif
