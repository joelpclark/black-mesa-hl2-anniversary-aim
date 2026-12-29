// Offline tests for src/hl2_rules.h.
//  1. SlowdownFactor against values worked out by hand from HL2's disassembled formula.
//  2. WithinGate against HL2's own target flag, recorded live (research/measurements/aimgate_hl2_barrel_*.csv):
//     with HL2's radius for props (24) the rule must reproduce the recorded flag.
//  3. PullStep against HL2's recorded strafe pull (strafe_hl2_barrel_60fps.csv).
//  4. The zoom rule and the log's play summary.
// Build and run: tests\run_tests.cmd
#include "../src/hl2_rules.h"
#include "../src/play_stats.h"
#include "../src/reticle_rules.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace hl2aim::hl2;

static int g_failures = 0;

static void Expect(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++g_failures;
}

static bool Near(float a, float b, float tol = 1e-4f) { return std::fabs(a - b) <= tol; }

struct Sample {
    double t;
    float pitch, yaw;
    int hasTarget;
    float dist2d, yawOffset;
};

static std::vector<Sample> Load(const std::string& path) {
    std::vector<Sample> out;
    std::ifstream f(path);
    std::string line;
    std::getline(f, line);  // header: t,pitch,yaw,onTarget,autoAimTarget,hasTarget,targetDist2D,yawOffsetDeg,offsetAimPt
    while (std::getline(f, line)) {
        std::stringstream ss(line);
        std::string c[9];
        for (auto& s : c) std::getline(ss, s, ',');
        Sample s;
        s.t = std::atof(c[0].c_str());
        s.pitch = static_cast<float>(std::atof(c[1].c_str()));
        s.yaw = static_cast<float>(std::atof(c[2].c_str()));
        s.hasTarget = std::atoi(c[5].c_str());
        s.dist2d = static_cast<float>(std::atof(c[6].c_str()));
        s.yawOffset = static_cast<float>(std::atof(c[7].c_str()));
        out.push_back(s);
    }
    return out;
}

// Fraction of samples where WithinGate (evaluated `delay` seconds earlier, as the flag lags) matches HL2's flag.
static double Agreement(const std::vector<Sample>& s, float radius, float centerHeight, double delay) {
    // Barrel direction and distance are fixed; take them from samples that had the target.
    double sumYaw = 0, sumDist = 0;
    int n = 0;
    for (const auto& x : s) {
        if (x.hasTarget) {
            sumYaw += x.yaw - x.yawOffset;
            sumDist += x.dist2d;
            ++n;
        }
    }
    if (n == 0) return 0;
    float barrelYaw = static_cast<float>(sumYaw / n), dist = static_cast<float>(sumDist / n);
    const float eyeHeight = 64.0f;  // eye above the player's origin; barrel origin on the same floor
    int ok = 0, total = 0;
    size_t j = 0;
    for (const auto& x : s) {
        double tt = x.t - delay;
        if (tt < s.front().t) continue;
        while (j + 1 < s.size() && s[j + 1].t <= tt) ++j;
        // Frame: eye at the origin, barrel centre straight along +x (yaw measured from the barrel direction).
        Vec3 center{dist, 0.0f, centerHeight - eyeHeight};
        bool predicted = WithinGate({0, 0, 0}, Forward(s[j].pitch, s[j].yaw - barrelYaw), s[j].pitch, center, radius);
        ok += (predicted == (x.hasTarget != 0));
        ++total;
    }
    return static_cast<double>(ok) / total;
}

// Replays HL2's strafe recording: the turn HL2 made divided by the turn PullStep predicts, summed over the frames
// where the view was at least 1.5 degrees from the aim point. Closer than that HL2 arrives and stops short of a full pull.
static double PullRatio(const std::string& path, int* frames) {
    std::ifstream f(path);
    std::string line;
    std::getline(f, line);
    std::vector<std::vector<double>> r;
    while (std::getline(f, line)) {
        std::stringstream ss(line);
        std::string c;
        std::vector<double> v;
        while (std::getline(ss, c, ',')) v.push_back(std::atof(c.c_str()));
        if (v.size() == 23) r.push_back(v);
    }
    enum { FRAME = 1, TIME, PITCH, YAW, RX, RY, X, Y, Z, VX, VY, VZ, EYE, HAS = 16, AX, AY, AZ };
    double got = 0, want = 0;
    *frames = 0;
    for (size_t i = 1; i + 1 < r.size(); ++i) {
        const auto &a = r[i - 1], &b = r[i];
        if (b[FRAME] != a[FRAME] + 1 || !a[HAS] || !b[HAS] || !r[i + 1][HAS]) continue;
        if (std::fabs(b[RX]) > 0.25 || std::fabs(b[RY]) > 0.25) continue;
        Vec3 vel{float(b[VX]), float(b[VY]), float(b[VZ])};
        Vec3 toAim{float(b[AX] - b[X]), float(b[AY] - b[Y]), float(b[AZ] - b[Z] - b[EYE])};
        float step = PullStep(Forward(float(a[PITCH]), float(a[YAW])), vel, toAim, float(b[TIME] - a[TIME]));
        float pitch, yaw;
        AnglesOf(toAim, &pitch, &yaw);
        float left = WrapDegrees(yaw - float(a[YAW]));
        if (step < 0.02f || std::fabs(left) < 1.5f) continue;
        want += step;
        got += WrapDegrees(float(b[YAW] - a[YAW])) * (left > 0 ? 1 : -1);
        ++*frames;
    }
    return want > 0 ? got / want : 0;
}

// How much of a turn HL2 keeps, worked out from every camera run it made (pieces_hl2_enemy_*.csv, about 0.01 ms apart),
// against SlowdownForFrame, which only sees the whole frame. Turn sizes scale with turn speed, so one recording at full
// stick covers every speed. Returns the typical difference in percentage points; `full` gets both values at full stick.
static double SlowdownDifference(const std::string& path, int* frames, double full[2]) {
    struct Frame { double ms; std::vector<float> pieces; float turn; bool clean; int number; };
    std::ifstream f(path);
    std::string line;
    std::getline(f, line);
    std::vector<Frame> all;
    double yaw = 0;
    while (std::getline(f, line)) {
        double ms, pitch, y, stick;
        int frame, tick, flag;
        if (sscanf_s(line.c_str(), "%lf,%d,%d,%lf,%lf,%lf,%d", &ms, &frame, &tick, &pitch, &y, &stick, &flag) != 7) continue;
        bool first = all.empty();
        if (first || all.back().number != frame) all.push_back({ms, {}, 0, true, frame});
        Frame& now = all.back();
        float moved = first ? 0.0f : std::fabs(WrapDegrees(float(y - yaw)));
        yaw = y;
        if (moved > 1e-4f) now.pieces.push_back(moved);
        now.turn += moved;
        if (flag || std::fabs(stick) < 0.98) now.clean = false;
    }
    const float speeds[] = {0.3f, 0.5f, 0.7f, 0.8f, 0.9f, 1.0f, 1.1f, 1.2f, 1.4f};
    double sum = 0;
    for (float speed : speeds) {
        double hl2 = 0, mod = 0, turned = 0, wanted = 0;
        *frames = 0;
        // the mod's camera moves evenly, so give it the average turn speed
        double degrees = 0, time = 0;
        for (size_t i = 1; i + 1 < all.size(); ++i) {
            if (!all[i - 1].clean || !all[i].clean || !all[i + 1].clean || all[i + 1].number != all[i].number + 1) continue;
            degrees += all[i].turn;
            time += all[i + 1].ms - all[i].ms;
        }
        for (size_t i = 1; i + 1 < all.size(); ++i) {
            if (!all[i - 1].clean || !all[i].clean || !all[i + 1].clean || all[i + 1].number != all[i].number + 1) continue;
            double ms = all[i + 1].ms - all[i].ms;
            float even = float(degrees / time * ms) * speed;
            for (float p : all[i].pieces) {
                hl2 += p * speed * SlowdownFactor(p * speed * kInputPerDegree, 0.0f);
                turned += p * speed;
            }
            mod += even * SlowdownForFrame(even, float(ms / 1000), 0.0f);
            wanted += even;
            ++*frames;
        }
        if (!*frames) return 1000;
        double a = 100 * hl2 / turned, b = 100 * mod / wanted;
        if (speed == 1.0f) { full[0] = a; full[1] = b; }
        sum += (a - b) * (a - b);
    }
    return std::sqrt(sum / (sizeof speeds / sizeof *speeds));
}

int main(int argc, char** argv) {
    std::string dir = argc > 1 ? argv[1] : "research/measurements";

    // --- SlowdownFactor: min(1, 0.5 ^ (1 + 0.35*in/35 + 0.25*clamp(d^2/3000^2))) while in < 35.
    Expect(Near(SlowdownFactor(0.0f, -1.0f), 0.5f), "no movement, no target distance: factor 0.5");
    Expect(Near(SlowdownFactor(17.5f, 0.0f), std::pow(0.5f, 1.175f)), "half range, target at 0: 0.5^1.175");
    Expect(Near(SlowdownFactor(10.0f, 1500.0f * 1500.0f), std::pow(0.5f, 1.0f + 0.1f + 0.0625f)),
           "in 10, target 1500 away: 0.5^1.1625");
    Expect(Near(SlowdownFactor(0.0f, 5000.0f * 5000.0f), std::pow(0.5f, 1.25f)), "distance term clamps at 0.25");
    Expect(SlowdownFactor(35.0f, 0.0f) == 1.0f, "in = 35 (3.5 deg/frame): no slowdown");
    Expect(SlowdownFactor(34.99f, 0.0f) < 0.4f, "just under the range: slowdown applies");

    // --- SlowdownForFrame: 248 deg/s is full stick.
    {
        auto full = [](float fps) { return SlowdownForFrame(248.0f / fps, 1.0f / fps, 0.0f); };
        Expect(full(120) < 0.46f && full(90) < 0.46f && full(75) < 0.46f, "full stick at 75 fps and up: slowed to under half");
        Expect(full(50) > 0.95f && full(55) > 0.95f, "full stick at 55 fps and down: hardly slowed");
        Expect(full(65) > 0.55f && full(65) < 0.75f, "full stick at 65 fps: in between");
        Expect(Near(SlowdownForFrame(-2.0f, 0.01f, 0.0f), SlowdownForFrame(2.0f, 0.01f, 0.0f)), "the same in both directions");
        Expect(SlowdownForFrame(2.0f, 0.0f, 0.0f) == SlowdownFactor(20.0f, 0.0f), "no frame length: the plain rule");
        Expect(Near(SlowdownForFrame(0.0f, 0.01f, -1.0f), 0.5f) && SlowdownForFrame(0.1f, 0.0005f, 0.0f) <= 0.5f, "tiny turns and frames: 0.5");
    }
    for (const char* name : {"pieces_hl2_enemy_120fps.csv", "pieces_hl2_enemy_70fps.csv", "pieces_hl2_enemy_60fps.csv"}) {
        int n = 0;
        double full[2] = {};
        double off = SlowdownDifference(dir + "/" + name, &n, full);
        char msg[200];
        std::snprintf(msg, sizeof msg, "%s: typically %.1f points from HL2 over %d frames; at full stick HL2 keeps %.0f%%, the mod %.0f%%",
                      name, off, n, full[0], full[1]);
        Expect(n > 1000 && off < 7, msg);
    }

    // --- EnhancedSize: the same answer from either of Black Mesa's modes. {size, default size, fixed, asks mode}
    Expect(EnhancedSize({48, 48, false, true}) == 48 && EnhancedSize({24, 24, false, true}) == 48, "default enemy: 48");
    Expect(EnhancedSize({24, 48, false, true}) == 24 && EnhancedSize({12, 24, false, true}) == 24, "headcrab: 24");
    Expect(EnhancedSize({48, 48, false, false}) == 48 && EnhancedSize({24, 24, false, false}) == 48, "standing zombie: 48");
    Expect(EnhancedSize({12, 48, false, false}) == 12 && EnhancedSize({12, 24, false, false}) == 12, "half zombie: 12");
    Expect(EnhancedSize({24, 48, true, false}) == 24 && EnhancedSize({24, 24, true, false}) == 24, "prop: 24");
    Expect(EnhancedSize({128, 48, true, false}) == 128 && EnhancedSize({128, 24, true, false}) == 128, "Apache: 128");
    Expect(EnhancedSize({2000, 48, true, false}) == 48 && EnhancedSize({2000, 24, true, false}) == 48, "Gonarch: 48");
    Expect(EnhancedSize({0, 48, false, false}) < 0 && EnhancedSize({-1, 48, false, false}) < 0, "no usable size: refused");

    // --- WithinGate geometry.
    Vec3 eye{0, 0, 0};
    Expect(WithinGate(eye, Forward(0, 0), 0, {500, 47, 0}, 48), "47 units off the ray at 500: inside 48");
    Expect(!WithinGate(eye, Forward(0, 0), 0, {500, 49, 0}, 48), "49 units off the ray at 500: outside");
    Expect(!WithinGate(eye, Forward(0, 0), 0, {200, 40, 0}, 48), "inside radius but 11.3 deg off: refused (0.99)");
    Expect(WithinGate(eye, Forward(45, 0), 45, {0, 0, -100}, 48) == false, "looking down 45, target below: off ray");
    Expect(WithinGate(eye, Forward(45, 0), 45, {40, 30, -40}, 48), "looking down 45: wide angle allowed");
    Expect(!WithinGate(eye, Forward(0, 0), 0, {2200, 0, 0}, 48), "beyond 2160 units: refused");
    Expect(!WithinGate(eye, Forward(0, 0), 0, {-100, 0, 0}, 48), "behind: refused");
    Expect(WithinGate(eye, Forward(0, 0), 0, {200, 40, 0}, 48, true), "flying, 11.3 deg off: allowed");
    Expect(!WithinGate(eye, Forward(0, 0), 0, {200, 50, 0}, 48, true), "flying, but outside its radius: refused");
    Expect(!WithinGate(eye, Forward(0, 0), 0, {-10, 0, 0}, 48, true), "flying, behind: refused");

    // --- Against HL2's recorded flag (explosive barrels, radius 24, centre ~24 above the barrel's origin).
    for (const char* name : {"aimgate_hl2_barrel_near.csv", "aimgate_hl2_barrel_far.csv"}) {
        auto s = Load(dir + "/" + name);
        if (s.empty()) {
            std::printf("FAIL  could not read %s/%s\n", dir.c_str(), name);
            ++g_failures;
            continue;
        }
        double a24 = Agreement(s, kPropRadius, 24.0f, 0.05);
        double a12 = Agreement(s, 12.0f, 24.0f, 0.05);
        double a48 = Agreement(s, 48.0f, 24.0f, 0.05);
        char msg[200];
        std::snprintf(msg, sizeof msg, "%s: radius 24 matches HL2's flag in %.1f%% of %zu samples (12: %.1f%%, 48: %.1f%%)",
                      name, 100 * a24, s.size(), 100 * a12, 100 * a48);
        Expect(a24 >= 0.95 && a24 > a12 && a24 > a48, msg);
    }

    // --- PullStep: 9 deg/s per run, once per frame and once per 15 ms tick.
    Vec3 ahead{1, 0, 0};
    Expect(Near(PullRate(1 / 120.0f), 14.0f) && Near(PullRate(1 / 90.0f), 15.6667f) && Near(PullRate(0.015f), 18.0f) &&
               Near(PullRate(1 / 60.0f), 18.9f) && Near(PullRate(1 / 30.0f), 22.95f), "pull at 120, 90, 66.7, 60 and 30 fps");
    Expect(Near(PullStep(ahead, {0, 190, 0}, {200, 0, 0}, 0.015f), 0.27f), "full-speed strafe, target ahead: the full pull");
    Expect(Near(PullStep(ahead, {0, 60, 0}, {200, 0, 0}, 0.015f), 0.135f), "60 units/s: half the pull");
    Expect(PullStep(ahead, {0, 15, 0}, {200, 0, 0}, 0.1f) == 0.0f, "under 20 units/s: no pull");
    Expect(PullStep(ahead, {190, 0, 0}, {200, 0, 0}, 0.1f) == 0.0f, "walking straight at it: no pull");
    Expect(PullStep(ahead, {0, 190, 0}, {100, 100, 0}, 0.1f) == 0.0f, "target 45 deg off: no pull");
    Expect(PullStep(ahead, {0, 0, 0}, {200, 0, 0}, 0.1f) == 0.0f, "standing still: no pull");
    Expect(Near(ApproachYaw(179.0f, -179.0f, 0.5f), 179.5f), "turns the short way across 180");
    Expect(Near(ApproachYaw(10.0f, 10.2f, 0.5f), 10.2f), "stops at the aim point, no overshoot");
    {
        float p, y;
        AnglesOf(Forward(-12.5f, 133.0f), &p, &y);
        Expect(Near(p, -12.5f, 1e-3f) && Near(y, 133.0f, 1e-3f), "AnglesOf undoes Forward");
        for (const char* name : {"strafe_hl2_barrel_60fps.csv", "strafe_hl2_enemy_70fps.csv", "strafe_hl2_enemy_90fps.csv",
                                 "strafe_hl2_enemy_120fps.csv"}) {
            int n = 0;
            double k = PullRatio(dir + "/" + name, &n);
            char msg[160];
            std::snprintf(msg, sizeof msg, "%s: HL2's pull is %.3f x PullStep over %d frames", name, k, n);
            Expect(n > 300 && k > 0.97 && k < 1.03, msg);
        }
    }

    // --- The reticle: positions measured from HL2 at 1080p and 4K, then how the curves behave.
    {
        using namespace hl2aim::reticle;
        Layout l = Place(1920, 1080, false, 1.0);
        Expect(l.curveWide == 22 && l.curveTall == 63 && l.leftX == 916 && l.rightX == 982 && l.curveY == 509,
               "reticle at 1080p: curves where HL2 puts them");
        const int at[5][2] = {{959, 540}, {949, 540}, {969, 540}, {959, 532}, {959, 548}};  // from a capture of HL2
        bool same = true;
        for (int i = 0; i < 5; ++i) same = same && l.dots[i].x == at[i][0] && l.dots[i].y == at[i][1] && l.dots[i].wide == 1;
        Expect(same, "reticle at 1080p: five one-pixel dots where HL2 puts them");
        Layout big = Place(1920, 1080, false, 2.0), uhd = Place(3840, 2160, false, 1.0);
        Expect(big.curveTall == 126 && big.dots[0].wide == 2 && uhd.curveTall == 126 && uhd.dots[0].wide == 2,
               "reticle: size 2 at 1080p is as many pixels as HL2 at 4K");

        Layout couch = Place(1920, 1080, true, 1.0);
        Expect(couch.curveTall == 81 && couch.curveWide == 28 && couch.dots[1].x == 949 && couch.dots[1].wide == 1 &&
                   Place(2560, 1440, true, 1.0).dots[0].wide == 2 && Place(2560, 1440, false, 1.0).dots[0].wide == 1,
               "reticle: from Big Picture the curves are 36/28 the size, as in HL2");

        bool fits = true;
        for (int h : {200, 1080, 1440, 2160, 4320, 16384})
            for (double size : {0.5, 1.0, 1.5, 2.0, 4.0})
                for (bool couchMode : {false, true}) {
                    Layout l2 = Place(h * 16 / 9, h, couchMode, size);
                    for (const auto& d : l2.dots) fits = fits && d.wide >= 1 && d.wide <= kMaxDot && d.tall <= kMaxDot && d.tall <= l2.curveTall;
                }
        Expect(fits, "reticle: every dot size fits in its part of the texture");

        Curves c;
        c.Update(10.0f, 100, 17, 17);
        Expect(c.health.empty == 0 && c.ammo.empty == 0 && c.health.color.a == 0x8A && c.ammo.color.g == 208,
               "reticle: full health and ammo, HL2's yellow");
        c.Update(10.1f, 60, 17, 17);
        Expect(Near(static_cast<float>(c.health.empty), 0.4f) && !c.health.flash, "reticle: 60 health is 40% empty");
        c.Update(10.2f, 60, 0, -1);
        Expect(c.ammo.empty == 0 && c.ammo.color.g == 208, "reticle: a gun without a magazine shows a full curve");
        c.Update(11.1f, 60, 0, -1);
        Expect(c.health.color.a == 0x8A, "reticle: still bright within a second of a change");
        for (float t = 11.3f; t < 14.0f; t += 0.1f) c.Update(t, 60, 0, -1);
        Expect(c.health.color.a == 0x8A * 64 / 255, "reticle: a quarter as bright after three quiet seconds");
        c.Update(14.0f, 25, 0, -1);
        Expect(c.health.flash && c.health.color.g == 48, "reticle: 25 health flashes red");
        float end = 0;
        for (float t = 14.01f; t < 18.0f && end == 0; t += 0.01f) {
            c.Update(t, 25, 0, -1);
            if (c.health.hidden) end = t;
        }
        Expect(end > 15.2f && end < 15.8f, "reticle: the flash lasts about 1.3 s and ends on a dark moment");
        c.Update(18.0f, 25, 0, -1);
        Expect(!c.health.flash && c.health.color.g == 48 && c.health.empty == 0.75, "reticle: then it stays red and pulses");
        c.Update(18.1f, 26, 0, -1);
        Expect(c.health.color.g == 208, "reticle: back to yellow above 25 health");
        c.Update(18.2f, 26, 4, 17);
        Expect(c.ammo.flash, "reticle: 4 of 17 rounds warns");
        for (float t = 18.3f; t < 24.0f; t += 0.01f) c.Update(t, 26, 4, 17);
        Expect(!c.ammo.flash && c.ammo.color.g == 48, "reticle: the ammo flash ends too, and the curve stays red");
        c.NewLevel();
        c.Update(24.1f, 26, 4, 17);
        Expect(c.ammo.flash && !c.health.flash, "reticle: a warning that still applies flashes again on a new level");
        c.NewLevel();
        c.Update(24.2f, 100, 0, 17);
        Expect(!c.ammo.flash && c.ammo.color.g == 208, "reticle: starting a level with an empty gun doesn't warn, as in HL2");
        Curves one;
        one.Update(1.0f, 100, 0, 1);
        Expect(!one.ammo.flash && one.ammo.empty == 1 && one.ammo.color.g == 208, "reticle: a one-shot gun empties without a warning");
        one.Update(0.5f, 100, 1, 1);
        Expect(one.ammo.empty == 0 && one.ammo.color.a == 0x8A, "reticle: survives the clock starting over on a new level");
    }

    // --- ScaleLook: Black Mesa's default setting turns like HL2 (0.025 deg per Steam unit).
    {
        const float bm = 0.85f / 64.0f;  // what the game turned per unit at its default
        float before[2] = {10.0f, 179.0f}, a[2] = {10.0f + 40 * bm, 179.0f - 200 * bm};
        ScaleLook(before, a);
        Expect(Near(a[0], 11.0f, 1e-3f) && Near(a[1], 174.0f, 1e-3f), "default sensitivity: 0.025 deg per Steam unit, both axes");
        float yaw[2] = {0.0f, 170.0f + 1000 * bm}, from[2] = {0.0f, 170.0f};
        ScaleLook(from, yaw);
        Expect(Near(yaw[1], 195.0f, 1e-2f), "a big turn past 180 isn't folded back");
        float down[2] = {89.0f, 0.0f}, d0[2] = {86.0f, 0.0f};  // the game stopped at its limit
        ScaleLook(d0, down);
        float up[2] = {-85.0f, 0.0f}, u0[2] = {-80.0f, 0.0f};
        ScaleLook(u0, up);
        Expect(down[0] == 89.0f && up[0] == -89.0f, "looking up and down still stops at 89 deg");
        float still[2] = {5.0f, 6.0f}, s0[2] = {5.0f, 6.0f};
        ScaleLook(s0, still);
        Expect(still[0] == 5.0f && still[1] == 6.0f, "stick at rest: no movement");
    }

    // --- Zoom: turn speed follows the field of view.
    {
        Expect(ZoomFactor(90.0f, 90) == 1.0f && ZoomFactor(75.0f, 75) == 1.0f, "not zoomed: full turn speed at any chosen FOV");
        Expect(Near(ZoomFactor(20.0f, 75), 20.0f / 75.0f), "zoomed to 20 of 75: 27% turn speed, HL2's formula");
        Expect(Near(ZoomFactor(20.9f, 75), 20.0f / 75.0f), "whole degrees, like HL2");
        Expect(ZoomFactor(20.0f, 0) == 1.0f && ZoomFactor(0.0f, 75) == 1.0f, "missing values: no change");
        Expect(CurrentFov(0, 90, 5.0f, 0.3f, 90) == 90.0f, "no zoom asked for: the normal FOV");
        Expect(CurrentFov(20, 90, 0.0f, 0.3f, 90) == 90.0f, "zoom starts from the old FOV");
        Expect(Near(CurrentFov(20, 90, 0.15f, 0.3f, 90), 55.0f, 1e-3f), "halfway in time, halfway zoomed");
        Expect(CurrentFov(20, 90, 0.3f, 0.3f, 90) == 20.0f && CurrentFov(20, 90, 0.0f, 0.0f, 90) == 20.0f, "then fully zoomed, at once without easing");
        Expect(Near(CurrentFov(0, 20, 0.15f, 0.3f, 90), 55.0f, 1e-3f), "zooming out eases back");
    }

    // --- The play summary in hl2aim.log.
    {
        hl2aim::PlayStats s;
        s.Frame(30.0f, 90.0f, true, 0.2f);  // a loading screen
        Expect(s.frames == 0 && s.minZoom == 1.0f, "gaps over a second aren't counted as play");
        for (int i = 0; i < 1200; ++i) s.Frame(1.0f / 120.0f, i < 600 ? 247.0f / 120.0f : 0.0f, i >= 900, i == 1000 ? 0.25f : 1.0f);
        Expect(Near(s.topTurn, 247.0f, 0.5f), "a steady 247 deg/s turn is reported as 247");
        s.Frame(0.08f, 0.0f, false, 1.0f);
        for (int i = 0; i < 9; ++i) s.Shot(i < 4, i < 7, i == 0 || i == 5 || i == 6 || i == 8);
        char line[320];
        s.Format(line, sizeof line);
        std::printf("      %s\n", line);
        Expect(std::string(line) == "Play 10 s: 119 fps, longest frame 80 ms, 1 over 50 ms | top turn 247 deg/s, zoomed to 25% | "
                                    "slowed by enemies 25% of the time | 9 shots: 4 bent, 3 already on target (barrels: 1 and 2)", "the summary line");
    }

    std::printf(g_failures ? "\n%d FAILED\n" : "\nALL TESTS PASS\n", g_failures);
    return g_failures ? 1 : 0;
}
