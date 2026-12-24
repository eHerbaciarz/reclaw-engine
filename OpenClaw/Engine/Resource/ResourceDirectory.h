#pragma once

// Game data stored as a folder instead of CLAW.REZ.
//
// Some releases (e.g. the Polish "Kapitan Pazur") ship the contents of
// CLAW.REZ unpacked: an "Assets" folder with CLAW/, GAME/, LEVEL1..14/,
// STATES/ and so on. This class exposes such a folder through the same
// IResourceFile interface as the REZ archive. Resource names use the archive
// convention ("/level1/tiles/action/000.pid", lower case); the folder may use
// any letter case.

#include <map>
#include <string>
#include <vector>

#include "ResourceCache.h"

class ResourceDirectory : public IResourceFile
{
public:
    explicit ResourceDirectory(const std::string& rootPath);
    virtual ~ResourceDirectory() { }

    // True if `path` looks like an unpacked CLAW.REZ (a folder with CLAW/ or LEVEL1/).
    static bool LooksLikeAssetsFolder(const std::string& path);

    virtual bool VOpen();
    virtual std::string VGetName() const { return m_RootPath; }
    virtual int32 VGetRawResourceSize(Resource* r);
    virtual int32 VGetRawResource(Resource* r, char* outBuffer);
    virtual int32 VGetNumResources() const { return (int32)m_Files.size(); }
    virtual std::string VGetResourceName(int32 num) const;
    virtual bool VIsUsingDevelopmentDIrectories() const { return false; }
    virtual std::vector<std::string> GetAllFilesInDirectory(const char* directoryPath);

private:
    struct Entry
    {
        std::string name;      // "/level1/tiles/action/000.pid"
        std::string filePath;  // real path on disk
        int32 size;
    };

    void Scan(const std::string& dir, const std::string& relative, int depth);
    const Entry* Find(const std::string& resourceName) const;

    std::string m_RootPath;
    std::vector<Entry> m_Files;
    std::map<std::string, size_t> m_ByName;                     // name -> index
    std::map<std::string, std::vector<std::string>> m_ByDir;    // "/level1/tiles/action" -> names
};

// The game's files with the folder of a custom level laid over them.
//
// Levels made for CrazyHook bring their own files in a folder named like the
// level ("Custom/Arcana v1.3/" next to "Custom/Arcana v1.3.wwd"). As there:
//   TILES/   the level's tile sets, over those of the original level
//   LEVEL/   its pictures, sounds and animations (LEVEL_...)
//   IMAGES/, SOUNDS/, ANIS/   new ones, named CUSTOM_... : "/custom/images/..."
//   PALETTES/MAIN.PAL
// Its Lua scripts (LOGICS/), music and loading screen are not used.
class ResourceWithLevelFolder : public IResourceFile
{
public:
    // Takes `pBase` over.
    explicit ResourceWithLevelFolder(IResourceFile* pBase);
    virtual ~ResourceWithLevelFolder();

    // The folder of `wwdPath` from now on (none for ""). True when the files
    // under known names changed, so what was loaded before must go.
    static bool Use(const std::string& wwdPath, int levelNumber);

    virtual bool VOpen() { return m_pBase->VOpen(); }
    virtual std::string VGetName() const { return m_pBase->VGetName(); }
    virtual int32 VGetRawResourceSize(Resource* r);
    virtual int32 VGetRawResource(Resource* r, char* outBuffer);
    virtual int32 VGetNumResources() const;
    virtual std::string VGetResourceName(int32 num) const;
    virtual bool VIsUsingDevelopmentDIrectories() const { return m_pBase->VIsUsingDevelopmentDIrectories(); }
    virtual std::vector<std::string> GetAllFilesInDirectory(const char* directoryPath);
    virtual bool VGetFilesUnder(const std::string& directory, std::vector<std::string>& out) override;

private:
    IResourceFile* m_pBase;
};
