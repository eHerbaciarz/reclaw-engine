#pragma once

// Is this CLAW.REZ really the game's data? Some releases of Claw have a tiny
// CLAW.REZ (168 bytes: a header with an empty directory) and the game's files
// unpacked in an "Assets" folder. Such a file opens without an error, and the
// game then stopped without a word when it found nothing inside.

#include <string>
#include <vector>

namespace GameDataCheck
{
    // Only the header and the list of the main folders are read. A file that is
    // not the game's data is remembered with the reason (see Rejected).
    bool GoodRez(const std::string& path);

    struct Bad
    {
        std::string path;
        long long size;       // bytes
        std::string reason;   // English, for the error screen and the log
    };
    // The wrong CLAW.REZ files met so far
    const std::vector<Bad>& Rejected();
}
