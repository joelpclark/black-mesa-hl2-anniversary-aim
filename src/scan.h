// Read-only helpers for finding code inside a loaded module (PE image).
#pragma once

#include <cstdint>
#include <vector>

namespace hl2aim {

struct Section {
    uint8_t* begin = nullptr;
    uint8_t* end = nullptr;
};

struct Module {
    uint8_t* base = nullptr;
    Section text;   // executable code
    Section rdata;  // read-only data (strings)
    bool ok() const { return base && text.begin && rdata.begin; }
};

// Locate a loaded module and its .text/.rdata sections. Returns !ok() if not loaded.
Module FindModule(const char* name);

// Find a NUL-terminated string in .rdata. Returns nullptr if absent.
uint8_t* FindString(const Module& m, const char* s);

// Find "push imm32" (68 xx xx xx xx) of the given address in .text.
std::vector<uint8_t*> FindPushes(const Module& m, const void* imm);

// Walk back from an address inside a function to its "push ebp; mov ebp, esp" prologue,
// requiring padding (CC) or a return (C3/C2 xx xx) right before it. nullptr if not found.
uint8_t* FindFunctionStart(const Module& m, uint8_t* inside, size_t maxBack = 0x400);

// All "call rel32" (E8) instructions in .text whose target is fn.
std::vector<uint8_t*> FindCallsTo(const Module& m, const uint8_t* fn);

// Search [from, from+len) for a byte pattern; 0x100 in the pattern matches any byte.
uint8_t* FindPattern(uint8_t* from, size_t len, const std::vector<int>& pattern);

// Every match of such a pattern in .text.
std::vector<uint8_t*> FindPatternAll(const Module& m, const std::vector<int>& pattern);

// Overwrite code bytes.
bool WriteCode(uint8_t* at, const void* bytes, size_t len);

// Overwrite 4 bytes inside an instruction.
bool WriteCode32(uint8_t* at, uint32_t value);

// Replace the target offset of a "call rel32" instruction.
bool WriteRel32(uint8_t* callSite, int32_t rel);

} // namespace hl2aim
