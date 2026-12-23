#include "reticle.h"

#include "camera_fix.h"
#include "log.h"
#include "multiplayer.h"
#include "netvars.h"
#include "reticle_rules.h"
#include "scan.h"

#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace hl2aim {
namespace {

// Every gun's crosshair is drawn through this one function in client.dll:
//   if (!<drawing allowed>()) return;  weapon->DrawIt();   // vtable slot 0x5CC
// The final jump is what we take over, so everything Black Mesa checks before it still applies.
const std::vector<int> kDrawPattern = {
    0x56, 0x8B, 0xF1, 0x8B, 0x0D, 0x100, 0x100, 0x100, 0x100,  // push esi; mov esi,ecx; mov ecx,[...]
    0x8B, 0x01, 0x8B, 0x40, 0x64, 0xFF, 0xD0,                  // call its slot 25
    0x84, 0xC0, 0x74, 0x0B,                                    // if false, return
    0x8B, 0x06, 0x8B, 0xCE, 0x5E,                              // mov eax,[esi]; mov ecx,esi; pop esi
    0xFF, 0xA0, 0xCC, 0x05, 0x00, 0x00, 0x5E, 0xC3};           // jmp [eax+5CCh]
constexpr int kJumpAt = 25;
constexpr int kDrawSlot = 0x5CC / 4;

// Weapon methods, checked before use.
constexpr int kMaxClipSlot = 0x520 / 4;
constexpr int kClipSlot = 0x580 / 4;
const std::vector<int> kMaxClipPattern = {
    0x56, 0x0F, 0xB7, 0xB1, 0x100, 0x100, 0x100, 0x100, 0xE8, 0x100, 0x100, 0x100, 0x100,
    0x56, 0x8B, 0xC8, 0x8B, 0x10, 0xFF, 0x52, 0x14, 0x5E, 0x8B, 0x80, 0xD8, 0x02, 0x00, 0x00, 0xC3};
const std::vector<int> kClipPattern = {0x8B, 0x81, 0x100, 0x100, 0x00, 0x00, 0xC3};

// Drawing methods of Black Mesa's vguimatsurface.dll ("VGUI_Surface030"), checked before use.
constexpr int kSetColorSlot = 14;        // DrawSetColor(int r, int g, int b, int a)
constexpr int kSetTextureDataSlot = 34;  // DrawSetTextureRGBA(int id, const uint8_t* rgba, int w, int h, int, int)
constexpr int kSetTextureSlot = 35;      // DrawSetTexture(int id)
constexpr int kNewTextureSlot = 40;      // CreateNewTextureID(bool procedural, bool shareable)
constexpr int kScreenSizeSlot = 44;      // GetScreenSize(int& w, int& h)
constexpr int kDrawPartSlot = 106;       // DrawTexturedSubRect(int x0, y0, x1, y1, float s0, t0, s1, t1)
constexpr int kGetMaterialSlot = 176;    // DrawGetTextureMaterial(int id)
const std::vector<int> kSetColorPattern = {
    0x55, 0x8B, 0xEC, 0xF3, 0x0F, 0x2A, 0x45, 0x14, 0x8A, 0x45, 0x08, 0x88, 0x41, 0x20};
const std::vector<int> kSetTextureDataPattern = {
    0x55, 0x8B, 0xEC, 0xE8, 0x100, 0x100, 0x100, 0x100, 0x8B, 0x10, 0xC7, 0x45, 0x1C, 0x00, 0x00, 0x00, 0x00,
    0xC7, 0x45, 0x18, 0x00, 0x00, 0x00, 0x00, 0x8B, 0xC8, 0x5D, 0xFF, 0x62, 0x48};
const std::vector<int> kSetTexturePattern = {0x55, 0x8B, 0xEC, 0x56, 0x8B, 0xF1, 0x57, 0x8B, 0x7D, 0x08, 0x3B, 0xBE};
const std::vector<int> kNewTexturePattern = {
    0x55, 0x8B, 0xEC, 0xE8, 0x100, 0x100, 0x100, 0x100, 0x8B, 0x10, 0x8B, 0xC8, 0x5D, 0xFF, 0x22};
const std::vector<int> kScreenSizePattern = {
    0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x08, 0x80, 0xB9, 0x30, 0x03, 0x01, 0x00, 0x00};
const std::vector<int> kDrawPartPattern = {
    0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x50, 0x56, 0x8B, 0xF1, 0x80, 0x7E, 0x23, 0x00, 0x0F, 0x84, 0x01, 0x01, 0x00, 0x00};
const std::vector<int> kGetMaterialPattern = {
    0x55, 0x8B, 0xEC, 0xE8, 0x100, 0x100, 0x100, 0x100, 0x8B, 0x10, 0x8B, 0xC8, 0x5D, 0xFF, 0x62, 0x2C};

// SetMaterialVarFlag(flag, on) in materialsystem.dll, used once to make our texture add light like HL2's fonts.
constexpr int kSetFlagSlot = 31;
constexpr int kAdditive = 1 << 7;  // "$additive"
const std::vector<int> kSetFlagPattern = {
    0x55, 0x8B, 0xEC, 0x56, 0x57, 0x8B, 0xF9, 0x8B, 0x0D, 0x100, 0x100, 0x100, 0x100, 0x8B, 0x01, 0xFF, 0x90,
    0x9C, 0x01, 0x00, 0x00, 0x8B, 0xC8, 0x8B, 0x10, 0xFF, 0x92, 0xE8, 0x02, 0x00, 0x00};

using DrawFn = void(__fastcall*)(void* weapon, void* edx);
using GetIntFn = int(__fastcall*)(void* self, void* edx);
using SetColorFn = void(__fastcall*)(void* self, void* edx, int r, int g, int b, int a);
using SetTextureDataFn = void(__fastcall*)(void* self, void* edx, int id, const uint8_t* rgba, int w, int h, int, int);
using SetTextureFn = void(__fastcall*)(void* self, void* edx, int id);
using NewTextureFn = int(__fastcall*)(void* self, void* edx, int procedural, int shareable);
using ScreenSizeFn = void(__fastcall*)(void* self, void* edx, int* w, int* h);
using DrawPartFn = void(__fastcall*)(void* self, void* edx, int x0, int y0, int x1, int y1, float s0, float t0,
                                     float s1, float t1);
using GetMaterialFn = void*(__fastcall*)(void* self, void* edx, int id);
using SetFlagFn = void(__fastcall*)(void* self, void* edx, int flag, int on);

uint8_t* g_jump = nullptr;
uint8_t g_originalJump[6];
bool g_installed = false;

enum class State { Untried, Ready, Failed };
State g_surfaceState = State::Untried;
State g_weaponState = State::Untried;
void* g_surface = nullptr;

bool g_wanted = false;  // the settings file is there
double g_scale = 1.0;
FILETIME g_fileTime{};
uint64_t g_nextFileCheck = 0;

// Our texture: left full, left outline, right full, right outline side by side, then the five dots.
bool g_hasTexture = false;
int g_texture = 0;
int g_textureWide = 0, g_textureTall = 0;
int g_screenWide = 0, g_screenTall = 0;
double g_drawnScale = 0;
reticle::Layout g_layout;
constexpr int kGap = 2, kDotStep = reticle::kMaxDot + kGap;

reticle::Curves g_curves;
ClientClass* g_playerClass = nullptr;
int g_healthOffset = -1;

void** Vtable(void* object) { return *reinterpret_cast<void***>(object); }

template <typename Fn>
Fn Method(void* object, int slot) {
    return reinterpret_cast<Fn>(Vtable(object)[slot]);
}

bool Matches(void* object, int slot, const std::vector<int>& pattern) {
    __try {
        auto* fn = static_cast<uint8_t*>(Vtable(object)[slot]);
        return FindPattern(fn, pattern.size(), pattern) == fn;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// cfg\hl2aim_reticle.cfg: a line "size 1.5". Anything else is ignored.
double ReadScale(const std::string& path) {
    double scale = 1.0;
    FILE* f = nullptr;
    if (fopen_s(&f, path.c_str(), "r") != 0 || !f) return scale;
    char line[256];
    while (std::fgets(line, sizeof line, f)) {
        char* p = line + std::strspn(line, " \t");
        if (_strnicmp(p, "size", 4) != 0) continue;
        double v = std::atof(p + 4 + std::strspn(p + 4, " \t\"="));
        if (v > 0) scale = v < 0.5 ? 0.5 : (v > 4.0 ? 4.0 : v);
    }
    std::fclose(f);
    return scale;
}

// HL2's own test for its larger, couch-size reticle: Steam sets these for games it starts on a Steam Deck and from
// Big Picture or Gaming Mode.
bool Flag(const char* name) {
    char value[16] = "";
    DWORD n = GetEnvironmentVariableA(name, value, sizeof value);
    return n > 0 && n < sizeof value && std::atoi(value) != 0;
}

bool GamepadMode() {
    static const bool on = Flag("SteamDeck") || Flag("SteamTenFoot");
    return on;
}

void CheckFile() {
    g_nextFileCheck = GetTickCount64() + 1000;
    std::string dir = PluginFolder();
    std::string path = dir + "..\\cfg\\hl2aim_reticle.cfg";
    WIN32_FILE_ATTRIBUTE_DATA info{};
    bool there = !dir.empty() && GetFileAttributesExA(path.c_str(), GetFileExInfoStandard, &info);
    if (there && (!g_wanted || CompareFileTime(&info.ftLastWriteTime, &g_fileTime) != 0)) {
        g_fileTime = info.ftLastWriteTime;
        g_scale = ReadScale(path);
        Log("Reticle: HL2's %s size x %.2f (SteamDeck %d, SteamTenFoot %d).", GamepadMode() ? "Big Picture" : "desktop",
            g_scale, Flag("SteamDeck"), Flag("SteamTenFoot"));
    } else if (!there && g_wanted) {
        Log("Reticle: cfg\\hl2aim_reticle.cfg is gone, back to Black Mesa's crosshairs.");
    }
    g_wanted = there;
}

bool SurfaceReady() {
    if (g_surfaceState != State::Untried) return g_surfaceState == State::Ready;
    g_surfaceState = State::Failed;
    using CreateInterfaceFn = void*(__cdecl*)(const char*, int*);
    HMODULE dll = GetModuleHandleA("vguimatsurface.dll");
    auto create = dll ? reinterpret_cast<CreateInterfaceFn>(GetProcAddress(dll, "CreateInterface")) : nullptr;
    void* s = create ? create("VGUI_Surface030", nullptr) : nullptr;
    if (!s || !Matches(s, kSetColorSlot, kSetColorPattern) || !Matches(s, kSetTextureDataSlot, kSetTextureDataPattern) ||
        !Matches(s, kSetTextureSlot, kSetTexturePattern) || !Matches(s, kNewTextureSlot, kNewTexturePattern) ||
        !Matches(s, kScreenSizeSlot, kScreenSizePattern) || !Matches(s, kDrawPartSlot, kDrawPartPattern) ||
        !Matches(s, kGetMaterialSlot, kGetMaterialPattern)) {
        LogWarn("Reticle: the game's drawing functions weren't recognized. Black Mesa's crosshairs left on.");
        return false;
    }
    g_surface = s;
    g_surfaceState = State::Ready;
    return true;
}

bool WeaponReady(void* weapon) {
    if (g_weaponState == State::Untried) {
        bool ok = Matches(weapon, kMaxClipSlot, kMaxClipPattern) && Matches(weapon, kClipSlot, kClipPattern);
        g_weaponState = ok ? State::Ready : State::Failed;
        if (!ok) LogWarn("Reticle: ammo wasn't recognized. The right curve stays full.");
    }
    return g_weaponState == State::Ready;
}

int PowerOfTwo(int v) {
    int p = 1;
    while (p < v) p *= 2;
    return p;
}

// Draw the shapes for this screen and size into our texture. Only when one of them changed.
bool PrepareTexture() {
    int w = 0, h = 0;
    Method<ScreenSizeFn>(g_surface, kScreenSizeSlot)(g_surface, nullptr, &w, &h);
    if (w < 320 || h < 200 || w > 16384 || h > 16384) return false;
    if (g_hasTexture && w == g_screenWide && h == g_screenTall && g_scale == g_drawnScale) return true;

    const reticle::Layout l = reticle::Place(w, h, GamepadMode(), g_scale);
    const int step = l.curveWide + kGap;
    const int tw = PowerOfTwo(4 * step + 5 * kDotStep), th = PowerOfTwo(l.curveTall);
    std::vector<uint8_t> rgba(static_cast<size_t>(tw) * th * 4);
    auto put = [&](int x, int y, uint8_t v) { std::memset(&rgba[(static_cast<size_t>(y) * tw + x) * 4], v, 4); };
    for (int i = 0; i < 4; ++i) {
        auto shape = reticle::DrawCurve(i < 2 ? reticle::kLeft : reticle::kRight, i % 2 == 0, l.curveTall);
        for (int y = 0; y < l.curveTall; ++y)
            for (int x = 0; x < l.curveWide; ++x)
                put(i * step + x, y, shape[static_cast<size_t>(y) * l.curveWide + x]);
    }
    for (int i = 0; i < 5; ++i)
        for (int y = 0; y < l.dots[i].tall; ++y)
            for (int x = 0; x < l.dots[i].wide; ++x) put(4 * step + i * kDotStep + x, y, l.dots[i].At(x, y));

    const bool sameSize = g_hasTexture && tw == g_textureWide && th == g_textureTall;  // a texture can't be resized
    if (!sameSize) g_texture = Method<NewTextureFn>(g_surface, kNewTextureSlot)(g_surface, nullptr, 1, 0);
    Method<SetTextureDataFn>(g_surface, kSetTextureDataSlot)(g_surface, nullptr, g_texture, rgba.data(), tw, th, 0, 0);
    if (!sameSize) {
        void* material = Method<GetMaterialFn>(g_surface, kGetMaterialSlot)(g_surface, nullptr, g_texture);
        if (!material || !Matches(material, kSetFlagSlot, kSetFlagPattern)) {
            LogWarn("Reticle: the game's texture settings weren't recognized. Black Mesa's crosshairs left on.");
            g_surfaceState = State::Failed;
            return false;
        }
        Method<SetFlagFn>(material, kSetFlagSlot)(material, nullptr, kAdditive, 1);
    }
    g_hasTexture = true;
    g_textureWide = tw;
    g_textureTall = th;
    g_layout = l;
    g_screenWide = w;
    g_screenTall = h;
    g_drawnScale = g_scale;
    LogFileOnly("Reticle: drawn for %dx%d, curves %dx%d.", w, h, l.curveWide, l.curveTall);
    return true;
}

void SetColor(reticle::Color c) {
    Method<SetColorFn>(g_surface, kSetColorSlot)(g_surface, nullptr, c.r, c.g, c.b, c.a);
}

// Draw the w x h pixels at (u, v) of our texture to drawW x drawH at (x, y). The game pulls texture edges in by half
// a pixel; asking for (p - 0.5) / (size - 1) cancels that, so every pixel lands exactly on one screen pixel.
void DrawPart(int x, int y, int drawW, int drawH, int u, int v, int w, int h) {
    auto s = [](int p) { return (p - 0.5f) / (g_textureWide - 1); };
    auto t = [](int p) { return (p - 0.5f) / (g_textureTall - 1); };
    Method<DrawPartFn>(g_surface, kDrawPartSlot)(g_surface, nullptr, x, y, x + drawW, y + drawH, s(u), t(v), s(u + w),
                                                 t(v + h));
}

void DrawSide(const reticle::Side& side, int x, int fullColumn) {
    if (side.hidden || side.color.a == 0) return;
    const reticle::Layout& l = g_layout;
    const int step = l.curveWide + kGap;
    const int emptyRows = side.flash ? 0 : static_cast<int>(l.curveTall * side.empty);
    SetColor(side.color);
    if (emptyRows > 0) {
        DrawPart(x, l.curveY, l.curveWide, emptyRows, (fullColumn + 1) * step, 0, l.curveWide, emptyRows);
    }
    if (emptyRows < l.curveTall) {
        int rows = l.curveTall - emptyRows;
        DrawPart(x, l.curveY + emptyRows, l.curveWide, rows, fullColumn * step, emptyRows, l.curveWide, rows);
    }
}

int ReadHealth() {
    constexpr int kFull = 100;
    if (!EntitiesInit()) return kFull;
    uint8_t* player = EntityByIndex(1);  // single player: the local player is entity 1
    ClientClass* cls = ClassOf(player);
    if (!cls) return kFull;
    if (cls != g_playerClass) {
        g_playerClass = cls;
        g_healthOffset = NetvarOffset(cls, "m_iHealth");
        if (g_healthOffset < 0) LogWarn("Reticle: health not found. The left curve stays full.");
    }
    if (g_healthOffset < 0) return kFull;
    int health;
    std::memcpy(&health, player + g_healthOffset, sizeof health);
    return health;
}

void __fastcall DrawHook(void* weapon, void* edx) {
    if (GetTickCount64() >= g_nextFileCheck) CheckFile();
    if (Multiplayer() || !g_wanted || !SurfaceReady() || !PrepareTexture()) {
        Method<DrawFn>(weapon, kDrawSlot)(weapon, edx);  // Black Mesa's own crosshair
        return;
    }
    int clip = -1, maxClip = -1;
    if (WeaponReady(weapon)) {
        clip = Method<GetIntFn>(weapon, kClipSlot)(weapon, nullptr);
        maxClip = Method<GetIntFn>(weapon, kMaxClipSlot)(weapon, nullptr);
    }
    float now = 0;
    if (!GameTime(&now)) now = static_cast<float>(GetTickCount64() % 86400000) / 1000.0f;
    g_curves.Update(now, ReadHealth(), clip, maxClip);

    Method<SetTextureFn>(g_surface, kSetTextureSlot)(g_surface, nullptr, g_texture);
    DrawSide(g_curves.health, g_layout.leftX, 0);
    DrawSide(g_curves.ammo, g_layout.rightX, 2);
    SetColor(reticle::kNormal);
    for (int i = 0; i < 5; ++i) {
        const reticle::Dot& d = g_layout.dots[i];
        DrawPart(d.x, d.y, d.wide, d.tall, 4 * (g_layout.curveWide + kGap) + i * kDotStep, 0, d.wide, d.tall);
    }
}

} // namespace

bool ReticleInstalled() { return g_installed; }

bool ReticleInstall() {
    if (g_installed) return true;
    CheckFile();
    if (!g_wanted) return false;
    Module client = FindModule("client.dll");
    if (!client.ok()) return false;  // not loaded yet; try again later
    auto hits = FindPatternAll(client, kDrawPattern);
    if (hits.size() != 1) {
        LogWarn("Reticle: expected 1 crosshair function, found %u. Black Mesa's crosshairs left on.",
                static_cast<unsigned>(hits.size()));
        return false;
    }
    g_jump = hits[0] + kJumpAt;
    std::memcpy(g_originalJump, g_jump, sizeof g_originalJump);
    uint8_t jump[6] = {0xE9, 0, 0, 0, 0, 0x90};  // jmp DrawHook; nop. ecx is already the weapon.
    int32_t rel = static_cast<int32_t>(reinterpret_cast<uint8_t*>(&DrawHook) - (g_jump + 5));
    std::memcpy(jump + 1, &rel, 4);
    if (!WriteCode(g_jump, jump, sizeof jump)) {
        LogWarn("Reticle: could not patch the crosshair function. Black Mesa's crosshairs left on.");
        return false;
    }
    g_installed = true;
    Log("Reticle: active (client+0x%X). Delete cfg\\hl2aim_reticle.cfg to get Black Mesa's crosshairs back.",
        static_cast<unsigned>(hits[0] - client.base));
    return true;
}

void ReticleRestore() {
    if (!g_installed) return;
    WriteCode(g_jump, g_originalJump, sizeof g_originalJump);
    g_installed = false;
    Log("Reticle: Black Mesa's crosshairs restored.");
}

} // namespace hl2aim
