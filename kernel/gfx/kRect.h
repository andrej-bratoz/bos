#pragma once

namespace kernel::gfx {
    struct Point {
        int x = 0, y = 0;
    };

    // Half-open rectangle: covers x .. x+w-1, y .. y+h-1.
    struct Rect {
        int x = 0, y = 0, w = 0, h = 0;

        constexpr int  right() const  { return x + w; }   // first column outside
        constexpr int  bottom() const { return y + h; }   // first row outside
        constexpr bool empty() const  { return w <= 0 || h <= 0; }

        constexpr bool contains(int px, int py) const {
            return px >= x && py >= y && px < right() && py < bottom();
        }

        constexpr Rect intersect(const Rect& o) const {
            int l = x > o.x ? x : o.x;
            int t = y > o.y ? y : o.y;
            int r = right() < o.right() ? right() : o.right();
            int b = bottom() < o.bottom() ? bottom() : o.bottom();
            if (r <= l || b <= t)
                return {};
            return { l, t, r - l, b - t };
        }

        constexpr Rect offset(int dx, int dy) const { return { x + dx, y + dy, w, h }; }
        constexpr Rect inset(int d) const { return { x + d, y + d, w - 2 * d, h - 2 * d }; }
    };
}
