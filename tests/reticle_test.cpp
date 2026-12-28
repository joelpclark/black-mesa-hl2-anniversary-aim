// Compares the reticle this mod draws with HL2's own, pixel by pixel, on several screen sizes.
// HL2 draws its reticle with two fonts; they are read from your HL2 folder and are not part of this project.
// Also writes a picture with HL2's on the left and the mod's on the right.
// Build and run: tests\run_reticle_test.cmd "<Half-Life 2 folder>"
#include "../src/reticle_rules.h"

#include <windows.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace hl2aim::reticle;

static int g_failures = 0;

static void Expect(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++g_failures;
}

struct Glyph { int wide, tall, fontTall; std::vector<uint8_t> px; };  // fontTall: the height Windows really gave the font

// A character the way HL2 makes it on Windows (GDI, cell height = the scheme's "tall").
static Glyph FontGlyph(const wchar_t* face, int tall, wchar_t ch, bool smooth) {
    HDC dc = CreateCompatibleDC(nullptr);
    HFONT font = CreateFontW(tall, 0, 0, 0, 0, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                             smooth ? ANTIALIASED_QUALITY : NONANTIALIASED_QUALITY, DEFAULT_PITCH, face);
    SelectObject(dc, font);
    ABC abc{};
    GetCharABCWidthsW(dc, ch, ch, &abc);
    TEXTMETRICW metrics{};
    GetTextMetricsW(dc, &metrics);
    Glyph g{static_cast<int>(abc.abcA + abc.abcB + abc.abcC), tall, metrics.tmHeight, {}};
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), g.wide, -tall, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    SelectObject(dc, bmp);
    SetTextColor(dc, RGB(255, 255, 255));
    SetBkMode(dc, TRANSPARENT);
    TextOutW(dc, 0, 0, &ch, 1);
    GdiFlush();
    g.px.resize(static_cast<size_t>(g.wide) * tall);
    for (size_t i = 0; i < g.px.size(); ++i) g.px[i] = static_cast<uint8_t*>(bits)[i * 4 + 1];
    DeleteDC(dc);
    DeleteObject(bmp);
    DeleteObject(font);
    return g;
}

// ---------------------------------------------------------------- a small screen to draw on

struct Picture {
    int wide, tall;
    std::vector<uint8_t> rgb;
    Picture(int w, int h) : wide(w), tall(h), rgb(static_cast<size_t>(w) * h * 3) {}
    uint8_t* At(int x, int y) { return &rgb[(static_cast<size_t>(y) * wide + x) * 3]; }
    // HL2's font blending: the picture plus color x brightness x (alpha x brightness).
    void Add(int x, int y, Color c, int v) {
        if (x < 0 || y < 0 || x >= wide || y >= tall) return;
        double k = v / 255.0 * v / 255.0 * c.a / 255.0;
        const int add[3] = {c.r, c.g, c.b};
        for (int i = 0; i < 3; ++i) At(x, y)[i] = static_cast<uint8_t>(std::min(255.0, At(x, y)[i] + add[i] * k));
    }
};

static void AddRows(Picture* p, int x, int y, const uint8_t* px, int wide, int from, int to, Color c) {
    for (int r = from; r < to; ++r)
        for (int i = 0; i < wide; ++i) p->Add(x + i, y + r, c, px[r * wide + i]);
}

struct Look { double healthEmpty, ammoEmpty; Color health, ammo; };

static void DrawOurs(Picture* p, int w, int h, int ox, int oy, const Look& look, bool gamepad) {
    const Layout l = Place(w, h, gamepad, 1.0);
    for (int side = 0; side < 2; ++side) {
        const Curve& c = side ? kRight : kLeft;
        const int split = static_cast<int>(l.curveTall * (side ? look.ammoEmpty : look.healthEmpty));
        const Color color = side ? look.ammo : look.health;
        const int x = (side ? l.rightX : l.leftX) - ox;
        auto full = DrawCurve(c, true, l.curveTall), empty = DrawCurve(c, false, l.curveTall);
        AddRows(p, x, l.curveY - oy, empty.data(), l.curveWide, 0, split, color);
        AddRows(p, x, l.curveY - oy, full.data(), l.curveWide, split, l.curveTall, color);
    }
    for (const Dot& d : l.dots)
        for (int y = 0; y < d.tall; ++y)
            for (int x = 0; x < d.wide; ++x) p->Add(d.x - ox + x, d.y - oy + y, kNormal, d.At(x, y));
}

static void DrawHl2(Picture* p, int w, int h, int ox, int oy, const Look& look, bool gamepad) {
    const int tall = static_cast<int>((gamepad ? 36 : 28) * h / 480.0), cx = w / 2, cy = h / 2;
    for (int side = 0; side < 2; ++side) {
        Glyph full = FontGlyph(L"HL2cross", tall, side ? L']' : L'[', true);
        Glyph empty = FontGlyph(L"HL2cross", tall, side ? L'}' : L'{', true);
        const int split = static_cast<int>(tall * (side ? look.ammoEmpty : look.healthEmpty));
        const Color color = side ? look.ammo : look.health;
        const int x = (side ? cx + full.wide : cx - 2 * full.wide) - ox, y = cy - full.fontTall / 2 - oy;
        AddRows(p, x, y, empty.px.data(), full.wide, 0, split, color);
        AddRows(p, x, y, full.px.data(), full.wide, split, tall, color);
    }
    const int dots = h < (gamepad ? 1440 : 1600) ? 40 : (h < 3200 ? 80 : 120);
    Glyph q = FontGlyph(L"HalfLife2", dots, L'Q', dots > 40);
    // HL2 centers by the real height: 39 when it asks for 40, so the one pixel dots sit a pixel lower than 40 would put them.
    AddRows(p, static_cast<int>(cx + 0.5) - q.wide / 2 - ox, cy - q.fontTall / 2 - oy, q.px.data(), q.wide, 0, dots, kNormal);
}

static void Background(Picture* p) {
    for (int y = 0; y < p->tall; ++y)
        for (int x = 0; x < p->wide; ++x) {
            uint8_t* c = p->At(x, y);
            c[0] = static_cast<uint8_t>(38 + 30 * y / p->tall);
            c[1] = static_cast<uint8_t>(42 + 30 * y / p->tall);
            c[2] = static_cast<uint8_t>(46 + 26 * y / p->tall);
        }
}

static bool SaveBmp(const Picture& p, const std::string& path) {
    const int row = (p.wide * 3 + 3) & ~3;
    std::vector<uint8_t> data(static_cast<size_t>(row) * p.tall);
    for (int y = 0; y < p.tall; ++y)
        for (int x = 0; x < p.wide; ++x)
            for (int i = 0; i < 3; ++i) data[static_cast<size_t>(p.tall - 1 - y) * row + x * 3 + i] = p.rgb[(static_cast<size_t>(y) * p.wide + x) * 3 + 2 - i];
    BITMAPFILEHEADER fh{0x4D42, static_cast<DWORD>(sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER) + data.size()), 0, 0,
                        sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER)};
    BITMAPINFOHEADER ih{sizeof(BITMAPINFOHEADER), p.wide, p.tall, 1, 24, BI_RGB, static_cast<DWORD>(data.size()), 0, 0, 0, 0};
    FILE* f = nullptr;
    if (fopen_s(&f, path.c_str(), "wb") != 0 || !f) return false;
    std::fwrite(&fh, sizeof fh, 1, f);
    std::fwrite(&ih, sizeof ih, 1, f);
    std::fwrite(data.data(), 1, data.size(), f);
    std::fclose(f);
    return true;
}

int main(int argc, char** argv) {
    if (argc < 3) {
        std::printf("usage: reticle_test \"<Half-Life 2 folder>\" <picture.bmp>\n");
        return 2;
    }
    for (const char* name : {"hl2crosshairs.ttf", "halflife2.ttf"}) {
        std::string path = std::string(argv[1]) + "\\hl2\\resource\\" + name;
        if (!AddFontResourceExA(path.c_str(), FR_PRIVATE, nullptr)) {
            std::printf("FAIL  could not read HL2's %s\n", name);
            return 1;
        }
    }

    int wrong = 0;
    for (int tall = 16; tall <= 420; ++tall) wrong += FontGlyph(L"HL2cross", tall, L'[', true).wide != CurveWidth(tall);
    Expect(wrong == 0, "every curve height from 16 to 420: same width as HL2's");

    const Look full{0, 0, {255, 208, 64, 0x8A}, {255, 208, 64, 0x8A}};
    const Look used{0.40, 0.65, {255, 208, 64, 0x8A}, {255, 208, 64, 0x8A}};
    const Look low{0.80, 0.80, {255, 48, 0, 0xC0}, {255, 48, 0, 0xC0}};
    const int screens[][2] = {{1280, 800}, {1920, 1080}, {2560, 1440}, {3840, 2160}, {7680, 4320}};
    for (int n = 0; n < 10; ++n) {
        const int* s = screens[n % 5];
        const bool gamepad = n >= 5;
        const char* mode = gamepad ? "Big Picture" : "desktop";
        const int tall = static_cast<int>((gamepad ? 36 : 28) * s[1] / 480.0);
        const Layout l = Place(s[0], s[1], gamepad, 1.0);
        Glyph g = FontGlyph(L"HL2cross", tall, L'[', true);
        char msg[240];
        std::snprintf(msg, sizeof msg, "%dx%d %s: curves are %dx%d in both", s[0], s[1], mode, g.wide, tall);
        Expect(l.curveWide == g.wide && l.curveTall == tall, msg);

        // The dots have no curved edges, so they have no allowance: every pixel must be the same.
        const Look dotsOnly{0, 0, {0, 0, 0, 0}, {0, 0, 0, 0}};
        const int m = 40;
        Picture theirs(2 * m, 2 * m), ours(2 * m, 2 * m);
        DrawHl2(&theirs, s[0], s[1], s[0] / 2 - m, s[1] / 2 - m, dotsOnly, gamepad);
        DrawOurs(&ours, s[0], s[1], s[0] / 2 - m, s[1] / 2 - m, dotsOnly, gamepad);
        int litDots = 0;
        for (size_t i = 0; i < theirs.rgb.size(); i += 3) litDots += theirs.rgb[i] != 0;
        std::snprintf(msg, sizeof msg, "%dx%d %s: dots are the same as HL2's in every pixel (%d lit)", s[0], s[1], mode, litDots);
        Expect(theirs.rgb == ours.rgb && litDots >= 5, msg);

        const int r = tall;  // compare the middle of the screen
        for (const Look* look : {&full, &used, &low}) {
            Picture a(2 * r, 2 * r), b(2 * r, 2 * r), none(2 * r, 2 * r);
            DrawHl2(&a, s[0], s[1], s[0] / 2 - r, s[1] / 2 - r, *look, gamepad);
            DrawOurs(&b, s[0], s[1], s[0] / 2 - r, s[1] / 2 - r, *look, gamepad);
            double diff = 0, lightA = 0, lightB = 0;
            int lit = 0, off = 0;
            for (size_t i = 0; i < a.rgb.size(); i += 3) {  // red, the strongest channel
                if (a.rgb[i] || b.rgb[i]) ++lit;
                diff += std::abs(a.rgb[i] - b.rgb[i]);
                if (std::abs(a.rgb[i] - b.rgb[i]) > 48) ++off;
                lightA += a.rgb[i];
                lightB += b.rgb[i];
            }
            std::snprintf(msg, sizeof msg,
                          "%dx%d %s, %s: average difference %.1f of 255 over %d lit pixels, %.1f%% differ clearly, total light %.1f%%",
                          s[0], s[1], mode, look == &full ? "full" : (look == &used ? "part used" : "low"), diff / lit, lit,
                          100.0 * off / lit, 100 * lightB / lightA);
            // An edge a tenth of a pixel off changes a pixel by a tenth of the color added there. That's the allowance:
            // HL2's outlines aren't perfect circles, and ours are.
            const double tenth = 0.1 * std::max(look->health.a, look->ammo.a);
            // The outlines are off by a fixed share of the curve's height, so past 4K (162 tall) more pixels can differ.
            const double clearly = 0.05 * std::max(1.0, tall / 162.0);
            Expect(diff / lit < tenth && off < lit * clearly && std::fabs(lightB / lightA - 1) < 0.03, msg);
        }
    }

    // The picture: 1080p from Big Picture, each screen pixel as 5x5. Rows: full, part used, low. Left HL2, right this mod.
    const int zoom = 5, w = 120, h = 96;
    Picture out(2 * w * zoom + 20, 3 * h * zoom + 40);
    int row = 0;
    for (const Look* look : {&full, &used, &low}) {
        for (int col = 0; col < 2; ++col) {
            Picture p(w, h);
            Background(&p);
            if (col == 0) DrawHl2(&p, 1920, 1080, 960 - w / 2, 540 - h / 2, *look, true);
            else DrawOurs(&p, 1920, 1080, 960 - w / 2, 540 - h / 2, *look, true);
            for (int y = 0; y < h * zoom; ++y)
                for (int x = 0; x < w * zoom; ++x)
                    std::memcpy(out.At(col * (w * zoom + 20) + x, row * (h * zoom + 20) + y), p.At(x / zoom, y / zoom), 3);
        }
        ++row;
    }
    Expect(SaveBmp(out, argv[2]), "side-by-side picture saved (HL2 left, this mod right)");
    std::printf(g_failures ? "\n%d FAILED\n" : "\nALL TESTS PASS\n", g_failures);
    return g_failures ? 1 : 0;
}
