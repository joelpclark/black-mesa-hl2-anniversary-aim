// HL2's reticle as plain rules: the shapes, where they go, and how the curves fill, dim and flash.
// No game or Windows code, so tests can run it. Measured from HL2 Anniversary, see research/findings.md.
#pragma once

#include "warning_rules.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace hl2aim {
namespace reticle {

// ---------------------------------------------------------------- shapes

struct Circle { double x, y, r; };

// Part of a ring between two circles, with rounded ends. Units: the curve's height; y runs down.
struct Arc {
    Circle outer, inner;
    double topAngle, topLength;        // where the rounded end starts (radians from horizontal) and how long it is
    double bottomAngle, bottomLength;
};

// A curve is an outline (outer edge minus inner edge) with a solid bar inside it.
struct Curve { Arc outer, inner, bar; };

constexpr Curve kLeft = {
    {{0.69301, 0.50096, 0.69297}, {0.68681, 0.50115, 0.56280}, -0.7707, 0.0641, 0.7658, 0.0672},
    {{0.67966, 0.50019, 0.66736}, {0.68567, 0.50060, 0.57437}, -0.7763, 0.0530, 0.7744, 0.0529},
    {{0.68731, 0.50096, 0.65365}, {0.68579, 0.50097, 0.59625}, -0.7695, 0.0341, 0.7633, 0.0365}};
constexpr Curve kRight = {
    {{-0.38871, 0.50071, 0.69450}, {-0.37034, 0.50067, 0.55360}, -0.7754, 0.0644, 0.7727, 0.0665},
    {{-0.37347, 0.49960, 0.66882}, {-0.37625, 0.50082, 0.57205}, -0.7740, 0.0534, 0.7735, 0.0528},
    {{-0.37878, 0.50071, 0.65142}, {-0.38403, 0.50098, 0.59908}, -0.7690, 0.0343, 0.7621, 0.0372}};

inline bool Inside(const Arc& a, double x, double y) {
    double fromOuter = a.outer.r - std::hypot(x - a.outer.x, y - a.outer.y);
    double fromInner = std::hypot(x - a.inner.x, y - a.inner.y) - a.inner.r;
    if (fromOuter < 0 || fromInner < 0) return false;
    double cx = (a.outer.x + a.inner.x) / 2, cy = (a.outer.y + a.inner.y) / 2;
    double along = cx > 0 ? cx - x : x - cx;  // the left curve's center is on its right, and the other way round
    if (along <= 0) return false;
    double angle = std::atan2(y - cy, along), dist = std::hypot(x - cx, y - cy);
    double past = 0;  // how far into a rounded end, 0..1
    if (angle < a.topAngle) past = (a.topAngle - angle) * dist / a.topLength;
    else if (angle > a.bottomAngle) past = (angle - a.bottomAngle) * dist / a.bottomLength;
    double across = (fromInner - fromOuter) / (fromInner + fromOuter);  // -1..1
    return past * past + across * across <= 1.0;
}

// Windows rounds a font's size down to whole pixels and rests it on the bottom line, so HL2's curves come out
// slightly shorter than their box. 0.573 is the height of HL2's symbols in their font. The font has its own table of
// sizes up to 147 pixels; above that Windows rounds to the nearest.
inline int FontPixels(int tall) {
    return static_cast<int>(std::floor(tall < 148 ? (tall - 0.43) / 0.573 : tall / 0.573 + 0.5));
}
inline int CurveWidth(int tall) { return static_cast<int>(FontPixels(tall) * 0.2 + 0.5); }

// The curve as brightness 0-255, CurveWidth(tall) x tall. Edges are smoothed the way Windows smooths font edges.
inline std::vector<uint8_t> DrawCurve(const Curve& c, bool filled, int tall) {
    const int wide = CurveWidth(tall);
    const double size = FontPixels(tall) * 0.573, top = tall - size;
    uint8_t shade[17] = {};
    for (int n = 2; n <= 16; ++n) shade[n] = static_cast<uint8_t>(255.0 * std::pow(n / 16.0, 1 / 2.3) + 0.5);
    std::vector<uint8_t> out(static_cast<size_t>(wide) * tall);
    for (int py = 0; py < tall; ++py) {
        for (int px = 0; px < wide; ++px) {
            int hits = 0;
            for (int s = 0; s < 16; ++s) {
                double x = (px + (s % 4 + 0.5) / 4) / size, y = (py + (s / 4 + 0.5) / 4 - top) / size;
                if ((Inside(c.outer, x, y) && !Inside(c.inner, x, y)) || (filled && Inside(c.bar, x, y))) ++hits;
            }
            out[static_cast<size_t>(py) * wide + px] = shade[hits];
        }
    }
    return out;
}

// ---------------------------------------------------------------- where everything goes

// One dot. HL2 smooths its dots when they are two or three pixels big, so some of their columns or rows are dimmer.
struct Dot {
    int x, y, wide, tall;
    uint8_t col[3], row[3];  // brightness of each column and row
    uint8_t At(int px, int py) const { return px < 3 && py < 3 ? std::min(col[px], row[py]) : 255; }
};
constexpr int kMaxDot = 12;  // the biggest dot, at size 4 on the tallest screens, fits in this

// HL2's dots at two and three pixels: center, left, right, top, bottom. Positions count from the middle of the screen.
constexpr Dot kDots2[5] = {{-1, -2, 2, 2, {255, 255, 0}, {255, 255, 0}},
                           {-22, -2, 3, 2, {189, 255, 140}, {255, 255, 0}},
                           {20, -2, 2, 2, {225, 225, 0}, {255, 255, 0}},
                           {-1, -18, 2, 2, {255, 255, 0}, {255, 225, 0}},
                           {-1, 14, 2, 2, {255, 255, 0}, {225, 255, 0}}};
constexpr Dot kDots3[5] = {{-1, -2, 3, 3, {255, 255, 255}, {255, 255, 255}},
                           {-32, -2, 3, 3, {255, 255, 189}, {255, 255, 255}},
                           {30, -2, 3, 3, {225, 255, 225}, {255, 255, 255}},
                           {-1, -26, 3, 3, {255, 255, 255}, {255, 255, 225}},
                           {-1, 21, 3, 3, {255, 255, 255}, {225, 255, 255}}};

struct Layout {
    int curveTall, curveWide;
    int leftX, rightX, curveY;
    Dot dots[5];
};

// HL2's positions for this screen. scale 1 is HL2's own size. gamepad is HL2's "$DECK" condition: on a Steam Deck, or
// started from Big Picture or Gaming Mode, HL2 draws larger curves, and doubles the dots from 1440 lines instead of 1600.
inline Layout Place(int screenWide, int screenTall, bool gamepad, double scale) {
    Layout l{};
    const int cx = screenWide / 2, cy = screenTall / 2;
    l.curveTall = std::max(16, static_cast<int>(static_cast<int>((gamepad ? 36 : 28) * screenTall / 480.0) * scale + 0.5));
    l.curveWide = CurveWidth(l.curveTall);
    l.leftX = cx - 2 * l.curveWide;
    l.rightX = cx + l.curveWide;
    l.curveY = cy - l.curveTall / 2;

    // The dots are one pixel on small screens, two from 1600 (or 1440) lines and three from 3200.
    const double k = (screenTall < (gamepad ? 1440 : 1600) ? 1 : (screenTall < 3200 ? 2 : 3)) * scale;
    if (k == 2 || k == 3) {
        for (int i = 0; i < 5; ++i) {
            l.dots[i] = k == 2 ? kDots2[i] : kDots3[i];
            l.dots[i].x += cx;
            l.dots[i].y += cy;
        }
        return l;
    }
    // One pixel, or a size HL2 doesn't have: plain squares.
    const int size = std::max(1, static_cast<int>(std::ceil(k * 0.9 - 0.01)));
    const int dx = static_cast<int>(10.4 * k + 0.5), dy = static_cast<int>(8 * k + 0.5);
    // Windows makes the font for the one pixel dots 39 tall, not the 40 HL2 asks for, so they sit just below the middle.
    const int x = cx - std::max(1, size / 2), y = size == 1 ? cy : cy - (size / 2 + 1);
    const int at[5][2] = {{0, 0}, {-dx, 0}, {dx, 0}, {0, -dy}, {0, dy}};
    for (int i = 0; i < 5; ++i) l.dots[i] = {x + at[i][0], y + at[i][1], size, size, {255, 255, 255}, {255, 255, 255}};
    return l;
}

// ---------------------------------------------------------------- how the curves behave

struct Color { uint8_t r, g, b, a; };
constexpr Color kNormal = {255, 208, 64, 255};
constexpr Color kCaution = {255, 48, 0, 255};
constexpr int kCurveAlpha = 0x8A;

struct Side {
    double empty = 0;     // share of the curve, from the top, drawn as an outline only
    bool flash = false;   // just ran low: the whole curve flashes
    bool hidden = false;  // the dark moment at the end of a flash
    Color color = kNormal;
};

class Curves {
public:
    Side health, ammo;

    // HL2 forgets its warnings at the start of a level, so one that still applies flashes again.
    void NewLevel() {
        m_hp = {kStartHealth};
        m_clip = {kStartClip};
        m_hpFlash = m_clipFlash = 0;
    }

    // clip and maxClip as the gun reports them; a gun without a magazine has maxClip <= 0 and shows a full curve.
    void Update(float now, int hp, int clip, int maxClip) {
        if (!m_started || now < m_last) {  // first frame, or a new level started its clock again
            m_started = true;
            m_last = m_lastEvent = now;
            m_dimmed = false;
            m_from = m_to = 255;
            m_fade = 1;
        }
        const float dt = std::min(now - m_last, 0.1f);
        m_last = now;

        if (hp != m_hp.value || clip != m_clip.value) m_lastEvent = now;
        if (m_hp.Update(hp, LowHealth(hp))) m_hpFlash = 255.0f;
        if (m_clip.Update(clip, LowClip(clip, maxClip))) m_clipFlash = 255.0f;

        // Dim to a quarter a second after the last change, over 2 s; back to full in 0.5 s.
        const bool dim = now - m_lastEvent > 1.0f;
        if (dim != m_dimmed) {
            m_from = Alpha(now);
            m_to = dim ? 64.0f : 255.0f;
            m_fadeStart = now;
            m_fade = dim ? 2.0f : 0.5f;
            m_dimmed = dim;
        }

        const int pulse = static_cast<int>(std::fabs(std::sin(now * 8.0f)) * 128.0f);
        const float alpha = Alpha(now) / 255.0f;
        Fill(&health, 1.0 - hp * 0.01, m_hp.low, &m_hpFlash, pulse, dt, alpha);
        Fill(&ammo, maxClip > 0 ? 1.0 - static_cast<double>(clip) / maxClip : 0.0, m_clip.low, &m_clipFlash, pulse, dt, alpha);
    }

private:
    bool m_started = false, m_dimmed = false;
    LowWarning m_hp{kStartHealth}, m_clip{kStartClip};
    float m_last = 0, m_lastEvent = 0, m_hpFlash = 0, m_clipFlash = 0;
    float m_from = 255, m_to = 255, m_fadeStart = 0, m_fade = 1;

    float Alpha(float now) const {
        float t = std::min(1.0f, std::max(0.0f, (now - m_fadeStart) / m_fade));
        return m_from + (m_to - m_from) * t;
    }

    static void Fill(Side* s, double empty, bool low, float* flash, int pulse, float dt, float alpha) {
        s->empty = std::min(1.0, std::max(0.0, empty));
        s->color = low ? kCaution : kNormal;
        s->flash = *flash > 0;
        s->hidden = false;
        if (s->flash) {
            // HL2 counts down 200 per second and ends in the dark part of a pulse.
            s->color = kCaution;
            if (*flash <= dt * 200.0f) {
                if (pulse < 40) {
                    *flash = 0;
                    s->hidden = true;
                    return;
                }
            } else {
                *flash -= dt * 200.0f;
            }
        }
        const int a = low || s->flash ? std::min(255, 256 - pulse) : kCurveAlpha;
        s->color.a = static_cast<uint8_t>(a * alpha);
    }
};

} // namespace reticle
} // namespace hl2aim
