// A small settings file in bms\cfg that turns one feature on: the feature is on while the file is there. The file can
// hold one number, on a line like "size 1.5". It is read again within a second of being saved.
#pragma once

#include <windows.h>
#include <cstdint>

namespace hl2aim {

class SettingsFile {
public:
    SettingsFile(const char* name, const char* key, double smallest, double largest)
        : m_name(name), m_key(key), m_smallest(smallest), m_largest(largest) {}

    enum class Event { None, Read, Removed };
    Event Check();        // look at the file now
    Event CheckIfDue();   // the same, at most once a second

    bool there() const { return m_there; }
    double value() const { return m_value; }  // 1.0 if the file doesn't say

private:
    const char *m_name, *m_key;
    double m_smallest, m_largest;
    bool m_there = false;
    double m_value = 1.0;
    FILETIME m_written{};
    uint64_t m_nextCheck = 0;
};

} // namespace hl2aim
