#include "settings_file.h"

#include "log.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace hl2aim {

SettingsFile::Event SettingsFile::CheckIfDue() { return GetTickCount64() >= m_nextCheck ? Check() : Event::None; }

SettingsFile::Event SettingsFile::Check() {
    m_nextCheck = GetTickCount64() + 1000;
    const std::string dir = PluginFolder();
    const std::string path = dir + "..\\cfg\\" + m_name;
    WIN32_FILE_ATTRIBUTE_DATA info{};
    if (dir.empty() || !GetFileAttributesExA(path.c_str(), GetFileExInfoStandard, &info)) {
        const bool was = m_there;
        m_there = false;
        return was ? Event::Removed : Event::None;
    }
    if (m_there && CompareFileTime(&info.ftLastWriteTime, &m_written) == 0) return Event::None;
    m_there = true;
    m_written = info.ftLastWriteTime;
    m_value = 1.0;
    FILE* f = nullptr;
    if (fopen_s(&f, path.c_str(), "r") == 0 && f) {
        char line[256];
        const size_t keyLength = std::strlen(m_key);
        while (std::fgets(line, sizeof line, f)) {
            const char* p = line + std::strspn(line, " \t");
            if (_strnicmp(p, m_key, keyLength) != 0) continue;  // comments and anything else are ignored
            p += keyLength;
            const double v = std::atof(p + std::strspn(p, " \t\"="));
            if (v > 0) m_value = v < m_smallest ? m_smallest : (v > m_largest ? m_largest : v);
        }
        std::fclose(f);
    }
    return Event::Read;
}

} // namespace hl2aim
