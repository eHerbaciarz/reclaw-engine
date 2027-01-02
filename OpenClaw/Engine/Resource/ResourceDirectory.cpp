#include "ResourceDirectory.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#if defined(RECLAW_PSP)
#include <pspiofilemgr.h>
#endif
#include <cstring>
#include <dirent.h>
#include <sys/stat.h>

namespace
{
    std::string ToLower(std::string s)
    {
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)std::tolower(c); });
        return s;
    }

    // "LEVEL1\\Tiles/x.PID" -> "/level1/tiles/x.pid"; also drops a trailing '/'.
    std::string NormalizeName(const std::string& name)
    {
        std::string out = ToLower(name);
        std::replace(out.begin(), out.end(), '\\', '/');
        if (out.empty() || out[0] != '/') out.insert(out.begin(), '/');
        while (out.size() > 1 && out.back() == '/') out.pop_back();
        return out;
    }

    bool StatPath(const std::string& path, struct stat& st)
    {
        return stat(path.c_str(), &st) == 0;
    }

    bool HasChildDir(const std::string& dir, const char* lowerName)
    {
        DIR* pDir = opendir(dir.c_str());
        if (!pDir) return false;
        bool found = false;
        while (struct dirent* pEntry = readdir(pDir))
        {
            if (ToLower(pEntry->d_name) == lowerName)
            {
                struct stat st;
                found = StatPath(dir + "/" + pEntry->d_name, st) && S_ISDIR(st.st_mode);
                if (found) break;
            }
        }
        closedir(pDir);
        return found;
    }
}

ResourceDirectory::ResourceDirectory(const std::string& rootPath)
    : m_RootPath(rootPath)
{
    while (m_RootPath.size() > 1 && m_RootPath.back() == '/') m_RootPath.pop_back();
}

bool ResourceDirectory::LooksLikeAssetsFolder(const std::string& path)
{
    struct stat st;
    if (path.empty() || !StatPath(path, st) || !S_ISDIR(st.st_mode)) return false;
    return HasChildDir(path, "claw") || HasChildDir(path, "level1");
}

void ResourceDirectory::Scan(const std::string& dir, const std::string& relative, int depth)
{
    if (depth > 10) return;
    DIR* pDir = opendir(dir.c_str());
    if (!pDir) return;
    while (struct dirent* pEntry = readdir(pDir))
    {
        std::string fileName = pEntry->d_name;
        if (fileName == "." || fileName == "..") continue;
        std::string full = dir + "/" + fileName;
        std::string rel = relative + "/" + ToLower(fileName);
        struct stat st;
        if (!StatPath(full, st)) continue;
        if (S_ISDIR(st.st_mode))
        {
            Scan(full, rel, depth + 1);
        }
        else if (m_ByName.find(rel) == m_ByName.end())
        {
            m_ByName[rel] = m_Files.size();
            m_Files.push_back({ rel, full, (int32)st.st_size });
            m_ByDir[rel.substr(0, rel.find_last_of('/'))].push_back(rel);
        }
    }
    closedir(pDir);
}

bool ResourceDirectory::VOpen()
{
    m_Files.clear();
    m_ByName.clear();
    m_ByDir.clear();
    Scan(m_RootPath, "", 0);
    if (m_Files.empty())
    {
        LOG_ERROR("No game files found in assets folder: " + m_RootPath);
        return false;
    }
    LOG("Using unpacked game data: " + std::to_string(m_Files.size()) + " files in " + m_RootPath);
    return true;
}

const ResourceDirectory::Entry* ResourceDirectory::Find(const std::string& resourceName) const
{
    auto it = m_ByName.find(NormalizeName(resourceName));
    return it == m_ByName.end() ? NULL : &m_Files[it->second];
}

int32 ResourceDirectory::VGetRawResourceSize(Resource* r)
{
    const Entry* pEntry = Find(r->GetName());
    if (!pEntry)
    {
        LOG_ERROR("Could not locate: " + r->GetName() + " in assets folder: " + m_RootPath);
        return -1;
    }
    return pEntry->size;
}

int32 ResourceDirectory::VGetRawResource(Resource* r, char* outBuffer)
{
    const Entry* pEntry = Find(r->GetName());
    if (!pEntry || !outBuffer)
    {
        LOG_ERROR("Could not locate: " + r->GetName() + " in assets folder: " + m_RootPath);
        return -1;
    }
    FILE* f = fopen(pEntry->filePath.c_str(), "rb");
    if (!f)
    {
        LOG_ERROR("Could not open: " + pEntry->filePath);
        return -1;
    }
    size_t read = fread(outBuffer, 1, (size_t)pEntry->size, f);
    fclose(f);
    if (read != (size_t)pEntry->size)
    {
        LOG_ERROR("Short read: " + pEntry->filePath);
        return -1;
    }
    return pEntry->size;
}

std::string ResourceDirectory::VGetResourceName(int32 num) const
{
    if (num < 0 || num >= (int32)m_Files.size()) return "NOT_FOUND";
    return m_Files[num].name;
}

std::vector<std::string> ResourceDirectory::GetAllFilesInDirectory(const char* directoryPath)
{
    auto it = m_ByDir.find(NormalizeName(directoryPath ? directoryPath : ""));
    return it == m_ByDir.end() ? std::vector<std::string>() : it->second;
}

//=================================================================================================
// class ResourceWithLevelFolder
//

namespace
{
    struct LevelFile
    {
        std::string name;
        std::string filePath;
        int32 size;
    };

    std::string s_LevelFolder;
    std::vector<LevelFile> s_LevelFiles;
    std::map<std::string, size_t> s_LevelByName;
    std::map<std::string, std::vector<std::string>> s_LevelByDir;

    bool EndsWith(const std::string& s, const char* end)
    {
        const size_t n = strlen(end);
        return s.size() >= n && s.compare(s.size() - n, n, end) == 0;
    }

    // Name in the game of the file `rel` ("/tiles/action/001.pid") of the folder
    std::string LevelFileName(const std::string& rel, const std::string& level)
    {
        const size_t slash = rel.find('/', 1);
        if (slash == std::string::npos) return "";
        const std::string top = rel.substr(1, slash - 1);
        const std::string rest = rel.substr(slash);     // "/action/001.pid"
        const bool pid = EndsWith(rel, ".pid"), wav = EndsWith(rel, ".wav"), ani = EndsWith(rel, ".ani");
        if (top == "tiles") return pid ? level + "/tiles" + rest : "";
        if (top == "level") return pid ? level + "/images" + rest : wav ? level + "/sounds" + rest : ani ? level + "/anis" + rest : "";
        if (top == "palettes") return rest == "/main.pal" ? level + "/palettes/main.pal" : "";
        if ((top == "images" && pid) || (top == "anis" && ani))
        {
            // CUSTOM_A_B is the folder A/B as well as A_B
            const size_t last = rest.find_last_of('/');
            std::string dir = rest.substr(1, last > 0 ? last - 1 : 0);
            std::replace(dir.begin(), dir.end(), '/', '_');
            return "/custom/" + top + (dir.empty() ? "" : "/" + dir) + rest.substr(last);
        }
        if (top == "sounds" && wav)
        {
            std::string path = rest;
            std::replace(path.begin(), path.end(), '_', '/');
            return "/custom/sounds" + path;
        }
        return "";
    }

    void ScanLevelFolder(const std::string& dir, const std::string& relative, const std::string& level, int depth)
    {
        if (depth > 8) return;
        DIR* pDir = opendir(dir.c_str());
        if (!pDir) return;
        while (struct dirent* pEntry = readdir(pDir))
        {
            const std::string fileName = pEntry->d_name;
            if (fileName == "." || fileName == "..") continue;
            const std::string full = dir + "/" + fileName;
            const std::string rel = relative + "/" + ToLower(fileName);
            struct stat st;
            if (!StatPath(full, st)) continue;
            if (S_ISDIR(st.st_mode))
            {
                ScanLevelFolder(full, rel, level, depth + 1);
                continue;
            }
            const std::string name = LevelFileName(rel, level);
            if (name.empty() || s_LevelByName.count(name)) continue;
            s_LevelByName[name] = s_LevelFiles.size();
            s_LevelFiles.push_back({ name, full, (int32)st.st_size });
            s_LevelByDir[name.substr(0, name.find_last_of('/'))].push_back(name);
        }
        closedir(pDir);
    }

    const LevelFile* FindLevelFile(const std::string& resourceName)
    {
        if (s_LevelFiles.empty()) return NULL;
        auto it = s_LevelByName.find(NormalizeName(resourceName));
        return it == s_LevelByName.end() ? NULL : &s_LevelFiles[it->second];
    }
}

ResourceWithLevelFolder::ResourceWithLevelFolder(IResourceFile* pBase) : m_pBase(pBase) { }

ResourceWithLevelFolder::~ResourceWithLevelFolder()
{
    delete m_pBase;
}

bool ResourceWithLevelFolder::Use(const std::string& wwdPath, int levelNumber)
{
    std::string folder;
    const size_t dot = wwdPath.find_last_of('.');
    struct stat st;
    if (dot != std::string::npos && StatPath(wwdPath.substr(0, dot), st) && S_ISDIR(st.st_mode))
    {
        folder = wwdPath.substr(0, dot);
    }
    if (folder == s_LevelFolder) return false;

    const bool had = !s_LevelFiles.empty();
    s_LevelFolder = folder;
    s_LevelFiles.clear();
    s_LevelByName.clear();
    s_LevelByDir.clear();
    if (!folder.empty())
    {
        ScanLevelFolder(folder, "", "/level" + std::to_string(levelNumber), 0);
        LOG_WARNING("Level folder: " + std::to_string(s_LevelFiles.size()) + " files used from " + folder);
    }
    return had || !s_LevelFiles.empty();
}

int32 ResourceWithLevelFolder::VGetRawResourceSize(Resource* r)
{
    const LevelFile* pFile = FindLevelFile(r->GetName());
    return pFile ? pFile->size : m_pBase->VGetRawResourceSize(r);
}

int32 ResourceWithLevelFolder::VGetRawResource(Resource* r, char* outBuffer)
{
    const LevelFile* pFile = FindLevelFile(r->GetName());
    if (!pFile) return m_pBase->VGetRawResource(r, outBuffer);
    if (!outBuffer || pFile->size < 0) return -1;
#if defined(RECLAW_PSP)
    // A fragmented heap can leave stdio without a read buffer. Read straight
    // into the resource allocation for native paths, including large WAVs.
    if (pFile->filePath.find(":/") != std::string::npos)
    {
        const SceUID fd = sceIoOpen(pFile->filePath.c_str(), PSP_O_RDONLY, 0);
        if (fd >= 0)
        {
            int32 total = 0;
            while (total < pFile->size)
            {
                const int got = sceIoRead(fd, outBuffer + total, pFile->size - total);
                if (got <= 0) break;
                total += got;
            }
            sceIoClose(fd);
            return total == pFile->size ? total : -1;
        }
    }
#endif
    FILE* f = fopen(pFile->filePath.c_str(), "rb");
    if (!f)
    {
        LOG_ERROR("Could not open: " + pFile->filePath);
        return -1;
    }
    const size_t read = fread(outBuffer, 1, (size_t)pFile->size, f);
    fclose(f);
    return read == (size_t)pFile->size ? pFile->size : -1;
}

int32 ResourceWithLevelFolder::VGetNumResources() const
{
    return m_pBase->VGetNumResources() + (int32)s_LevelFiles.size();
}

std::string ResourceWithLevelFolder::VGetResourceName(int32 num) const
{
    const int32 base = m_pBase->VGetNumResources();
    if (num < base) return m_pBase->VGetResourceName(num);
    return num - base < (int32)s_LevelFiles.size() ? s_LevelFiles[num - base].name : std::string("NOT_FOUND");
}

bool ResourceWithLevelFolder::VGetFilesUnder(const std::string& directory, std::vector<std::string>& out)
{
    if (!s_LevelFiles.empty()) return false;   // (a custom level's own files: the long way)
    return m_pBase->VGetFilesUnder(directory, out);
}

std::vector<std::string> ResourceWithLevelFolder::GetAllFilesInDirectory(const char* directoryPath)
{
    std::vector<std::string> files = m_pBase->GetAllFilesInDirectory(directoryPath);
    if (s_LevelFiles.empty()) return files;
    auto it = s_LevelByDir.find(NormalizeName(directoryPath ? directoryPath : ""));
    if (it == s_LevelByDir.end()) return files;
    std::vector<std::string> known;
    for (const std::string& file : files) known.push_back(NormalizeName(file));
    for (const std::string& name : it->second)
    {
        if (std::find(known.begin(), known.end(), name) == known.end()) files.push_back(name);
    }
    return files;
}
