#include "aim_mode.h"

#include "log.h"
#include "scan.h"

#include <windows.h>
#include <cstdint>
#include <cstring>
#include <vector>

namespace hl2aim {
namespace {

// The single player rules' GetAutoAimMode, whole: return AutoAimSystem()->GetMode();
const std::vector<int> kModePattern = {0xCC, 0xE8, 0x100, 0x100, 0x100, 0x100, 0x8B, 0xC8,
                                       0x8B, 0x10, 0xFF, 0x62, 0x0C, 0xCC};
// A caller, which shows the function's place in the rules' method table:
// mov ecx, [rules]; mov eax, [ecx]; call [eax+place]; cmp eax, 2; jne; fld
const std::vector<int> kAskPattern = {0x8B, 0x0D, 0x100, 0x100, 0x100, 0x100, 0x8B, 0x01, 0xFF, 0x90, 0x100,
                                      0x100, 0x00, 0x00, 0x83, 0xF8, 0x02, 0x75, 0x07, 0xD9, 0x05};
constexpr size_t kPlaceOperand = 10;
constexpr uint8_t kAlwaysEnhanced[] = {0xB8, 0x02, 0x00, 0x00, 0x00, 0xC3};  // mov eax, 2; ret

uint8_t* g_at = nullptr;
uint8_t g_original[sizeof kAlwaysEnhanced];
bool g_installed = false;
bool g_gaveUp = false;

uint8_t* PointerAt(const uint8_t* p) {
    uint32_t v;
    std::memcpy(&v, p, 4);
    return reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(v));
}

// True if fn is the method at `place` in the class with this type name.
bool IsMethodOf(const Module& m, const uint8_t* fn, uint32_t place, const char* typeName) {
    for (const uint8_t* p = m.rdata.begin + place + 4; p + 4 <= m.rdata.end; p += 4) {
        if (PointerAt(p) != fn) continue;
        const uint8_t* locator = PointerAt(p - place - 4);  // just before the table
        if (locator < m.rdata.begin || locator + 16 > m.rdata.end) continue;
        __try {
            if (std::strcmp(reinterpret_cast<const char*>(PointerAt(locator + 12) + 8), typeName) == 0) return true;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
    return false;
}

} // namespace

bool AimModeInstalled() { return g_installed; }

bool AimModeInstall() {
    if (g_installed) return true;
    if (g_gaveUp) return false;
    Module server = FindModule("server.dll");
    if (!server.ok()) return false;  // not loaded yet; try again later

    auto ask = FindPatternAll(server, kAskPattern);
    uint8_t* found = nullptr;
    int count = 0;
    if (!ask.empty()) {
        uint32_t place;
        std::memcpy(&place, ask[0] + kPlaceOperand, 4);
        for (uint8_t* hit : FindPatternAll(server, kModePattern)) {
            if (!IsMethodOf(server, hit + 1, place, ".?AVCBM_SP_GameRules@@")) continue;
            found = hit + 1;
            ++count;
        }
    }
    if (count == 1) std::memcpy(g_original, found, sizeof g_original);
    if (count != 1 || !WriteCode(found, kAlwaysEnhanced, sizeof kAlwaysEnhanced)) {
        LogWarn("Aim mode: could not change Black Mesa's mode (%d functions found). Barrels are only targets if "
                "sk_autoaim_mode is 2.", count);
        g_gaveUp = true;
        return false;
    }
    g_at = found;
    g_installed = true;
    Log("Aim mode: single player always uses mode 2, like HL2's Enhanced (server+0x%X).",
        static_cast<unsigned>(found - server.base));
    return true;
}

void AimModeRestore() {
    if (!g_installed) return;
    WriteCode(g_at, g_original, sizeof g_original);
    g_installed = false;
    Log("Aim mode restored.");
}

} // namespace hl2aim
