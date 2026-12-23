#include "scan.h"

#include <windows.h>
#include <cstring>

namespace hl2aim {

Module FindModule(const char* name) {
    Module m;
    HMODULE h = GetModuleHandleA(name);
    if (!h) return m;
    auto* base = reinterpret_cast<uint8_t*>(h);
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    auto* sec = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
        char sname[9] = {};
        std::memcpy(sname, sec->Name, 8);
        Section s{base + sec->VirtualAddress, base + sec->VirtualAddress + sec->Misc.VirtualSize};
        if (std::strcmp(sname, ".text") == 0) m.text = s;
        else if (std::strcmp(sname, ".rdata") == 0) m.rdata = s;
    }
    m.base = base;
    return m;
}

uint8_t* FindString(const Module& m, const char* s) {
    size_t n = std::strlen(s) + 1;  // include terminator so we match the whole string
    for (uint8_t* p = m.rdata.begin; p + n <= m.rdata.end; ++p) {
        if (*p == static_cast<uint8_t>(s[0]) && std::memcmp(p, s, n) == 0) return p;
    }
    return nullptr;
}

std::vector<uint8_t*> FindPushes(const Module& m, const void* imm) {
    std::vector<uint8_t*> out;
    uint32_t v = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(imm));
    for (uint8_t* p = m.text.begin; p + 5 <= m.text.end; ++p) {
        if (p[0] == 0x68 && std::memcmp(p + 1, &v, 4) == 0) out.push_back(p);
    }
    return out;
}

uint8_t* FindFunctionStart(const Module& m, uint8_t* inside, size_t maxBack) {
    for (uint8_t* p = inside; p > m.text.begin + 3 && p > inside - maxBack; --p) {
        if (p[0] == 0x55 && p[1] == 0x8B && p[2] == 0xEC) {
            uint8_t prev = p[-1];
            bool afterRetN = p >= m.text.begin + 3 && p[-3] == 0xC2;  // ret imm16
            if (prev == 0xCC || prev == 0xC3 || afterRetN) return p;
        }
    }
    return nullptr;
}

std::vector<uint8_t*> FindCallsTo(const Module& m, const uint8_t* fn) {
    std::vector<uint8_t*> out;
    for (uint8_t* p = m.text.begin; p + 5 <= m.text.end; ++p) {
        if (p[0] != 0xE8) continue;
        int32_t rel;
        std::memcpy(&rel, p + 1, 4);
        if (p + 5 + rel == fn) out.push_back(p);
    }
    return out;
}

uint8_t* FindPattern(uint8_t* from, size_t len, const std::vector<int>& pattern) {
    if (pattern.empty() || len < pattern.size()) return nullptr;
    for (size_t i = 0; i + pattern.size() <= len; ++i) {
        bool match = true;
        for (size_t j = 0; j < pattern.size(); ++j) {
            if (pattern[j] != 0x100 && from[i + j] != static_cast<uint8_t>(pattern[j])) {
                match = false;
                break;
            }
        }
        if (match) return from + i;
    }
    return nullptr;
}

std::vector<uint8_t*> FindPatternAll(const Module& m, const std::vector<int>& pattern) {
    std::vector<uint8_t*> out;
    uint8_t* p = m.text.begin;
    while (p < m.text.end) {
        uint8_t* hit = FindPattern(p, static_cast<size_t>(m.text.end - p), pattern);
        if (!hit) break;
        out.push_back(hit);
        p = hit + 1;
    }
    return out;
}

bool WriteCode(uint8_t* at, const void* bytes, size_t len) {
    DWORD old;
    if (!VirtualProtect(at, len, PAGE_EXECUTE_READWRITE, &old)) return false;
    std::memcpy(at, bytes, len);
    VirtualProtect(at, len, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, len);
    return true;
}

bool WriteCode32(uint8_t* at, uint32_t value) { return WriteCode(at, &value, 4); }

bool WriteRel32(uint8_t* callSite, int32_t rel) { return WriteCode32(callSite + 1, static_cast<uint32_t>(rel)); }

} // namespace hl2aim
