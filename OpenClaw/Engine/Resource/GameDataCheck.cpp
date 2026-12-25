#include "GameDataCheck.h"

#include <SDL2/SDL.h>

#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace
{
    std::vector<GameDataCheck::Bad> g_Rejected;

    uint32_t Le32(const unsigned char* p)
    {
        return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
    }

    // Empty: a good file; else what is wrong with it. (libwap's layout: 127
    // bytes of text, the version, then the main folder's offset and size.)
    std::string Problem(FILE* f, long long size)
    {
        unsigned char head[139];
        if (size < (long long)sizeof(head) || fread(head, 1, sizeof(head), f) != sizeof(head))
            return "not a REZ archive";
        const uint32_t offset = Le32(head + 131), length = Le32(head + 135);
        if (memcmp(head, "\r\nRezMgr", 8) != 0 && (offset < sizeof(head) || offset > size))
            return "not a REZ archive";
        if (length == 0) return "an empty archive";
        if ((long long)offset + length > size) return "incomplete (copy it again)";

        // The main folder: CLAW, GAME, LEVEL1..14, STATES
        if (length > 64 * 1024) return "";   // (unusual, but not for this check to judge)
        std::vector<unsigned char> dir(length);
        if (fseek(f, (long)offset, SEEK_SET) != 0 || fread(dir.data(), 1, length, f) != length) return "unreadable";
        size_t at = 0;
        while (at + 17 <= length)
        {
            const bool folder = Le32(&dir[at]) != 0;
            const size_t nameAt = at + (folder ? 16 : 28);
            size_t end = nameAt;
            std::string name;
            while (end < length && dir[end]) name += (char)std::tolower(dir[end++]);
            if (end >= length) break;
            if (folder && (name == "claw" || name == "level1")) return "";
            at = end + (folder ? 1 : 2);
        }
        return "without the game's folders";
    }
}

namespace GameDataCheck
{
    bool GoodRez(const std::string& path)
    {
        FILE* f = fopen(path.c_str(), "rb");
        if (!f) return false;
        fseek(f, 0, SEEK_END);
        const long long size = ftell(f);
        fseek(f, 0, SEEK_SET);
        const std::string problem = Problem(f, size);
        fclose(f);
        if (problem.empty()) return true;
        for (const Bad& b : g_Rejected) if (b.path == path) return false;
        SDL_Log("WARNING: %s (%lld bytes) is not the game's data: %s", path.c_str(), size, problem.c_str());
        g_Rejected.push_back(Bad{ path, size, problem });
        return false;
    }

    const std::vector<Bad>& Rejected() { return g_Rejected; }
}
