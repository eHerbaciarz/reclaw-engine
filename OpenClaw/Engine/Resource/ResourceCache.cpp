#if defined(RECLAW_DREAMCAST)
#include <kos.h>
#include <malloc.h>
#include <unistd.h>
#endif
#include <new>
#include <algorithm>
#include "../Util/Watchdog.h"
#include <cctype>
#include <cstring>
#include "../Util/StartupTrace.h"

#include <libwap.h>

#include "ResourceCache.h"

#if defined(__3DS__)
#include <3ds.h>
// 3DS: the startup allocator selects the heap split based on available RAM.
// Cached files prefer the linear heap, leaving the normal heap to the game.
extern "C" { extern u32 __ctru_linear_heap, __ctru_linear_heap_size; }
static char* CacheAlloc(uint32 size)
{
    if (char* p = (char*)linearAlloc(size ? size : 1)) return p;
    return new (std::nothrow) char[size];
}
static void CacheFree(char* p)
{
    if (!p) return;
    u32 a = (u32)p;
    if (a >= __ctru_linear_heap && a < __ctru_linear_heap + __ctru_linear_heap_size) linearFree(p);
    else delete[] p;
}
#else
// (nothrow: a file that does not fit is skipped - PS2: the map screen's
// 650 KB music after level 1 threw bad_alloc and the game restarted)
static char* CacheAlloc(uint32 size) { return new (std::nothrow) char[size]; }
static void CacheFree(char* p) { delete[] p; }
#endif
#include "../Util/StringUtil.h"

static std::string RezFilePath(RezFile* file)
{
#if defined(RECLAW_LOWMEM)
    char path[512];
    WAP_GetRezFileFullPath(file, path, sizeof(path));
    return path;
#else
    return file->fullPathAndName;
#endif
}

//
// Resource::Resource
//
Resource::Resource(const std::string& name)
{
    _name = name;
    // Transform resource name into lower case characters
    std::transform(_name.begin(), _name.end(), _name.begin(), (int(*)(int)) std::tolower);
}

//=================================================================================================
// class ResourceRezArchive
//
//     This class implements the IResourceFile interface with RezArchive
//

ResourceRezArchive::ResourceRezArchive(const std::string rezArchiveFileName)
{
    _rezArchiveFileName = rezArchiveFileName;
    _rezArchive = NULL;
}

ResourceRezArchive::~ResourceRezArchive()
{
    // This pointer is owned by libwap library
    if (_rezArchive)
    {
        WAP_DestroyRezArchive(_rezArchive);
    }
}

bool ResourceRezArchive::VOpen()
{
    _rezArchive = WAP_LoadRezArchive(_rezArchiveFileName.c_str());
    if (_rezArchive == NULL)
    {
        LOG_ERROR("Could not load Rez archive: " + _rezArchiveFileName);
        return false;
    }
    
    return true;
}

int32 ResourceRezArchive::VGetRawResourceSize(Resource* r)
{
    RezFile* rezFile = WAP_GetRezFileFromRezArchive(_rezArchive, r->GetName().c_str());
    if (rezFile == NULL)
    {
        LOG_ERROR("Could not locate: " + r->GetName() + " in rezArchive: " + _rezArchiveFileName);
        return -1;
    }

    return rezFile->size;
}

// Remark: outBuffer is valid heap pointer
int32 ResourceRezArchive::VGetRawResource(Resource* r, char* outBuffer)
{
    assert(outBuffer != NULL);

    RezFile* rezFile = WAP_GetRezFileFromRezArchive(_rezArchive, r->GetName().c_str());
    if (rezFile == NULL)
    {
        LOG_ERROR("Could not locate: " + r->GetName() + " in rezArchive: " + _rezArchiveFileName);
        return -1;
    }

    // Straight into outBuffer (no second copy of the file in memory)
    if (WAP_ReadRezFileData(rezFile, outBuffer))
    {
        return rezFile->size;
    }

    // This this buffer is owner by libwap => we need to create our own
    char* data = WAP_GetRezFileData(rezFile);
    //LOG_WARNING("rezFile->fullName = " + std::string(rezFile->fullPathAndName));
    if (data == NULL)
    {
        LOG_ERROR("Could not load buffer for rez file: " + r->GetName() + " in rezArchive: " + _rezArchiveFileName);
        return -1;
    }

    // 
    memcpy(outBuffer, data, rezFile->size);

    // We dont need libwaps data anymore
    WAP_FreeFileData(rezFile);

    return rezFile->size;
}

int32 ResourceRezArchive::VGetNumResources() const
{
    return WAP_GetRezFilesCount(_rezArchive);
}

std::string ResourceRezArchive::VGetResourceName(int32 num) const
{
    RezFile* rezFile = WAP_GetRezFileFromFileIdx(_rezArchive, num);
    if (rezFile == NULL)
    {
        return "NOT_FOUND";
    }

    return RezFilePath(rezFile);
}

std::vector<std::string> ResourceRezArchive::GetAllFilesInDirectory(const char* directoryPath)
{
    std::vector<std::string> filesInDirectory;

    RezDirectory* rezDirectory = WAP_GetRezDirectoryFromRezArchive(_rezArchive, directoryPath);
    if (rezDirectory == NULL || rezDirectory->directoryContents == NULL)
    {
        return filesInDirectory;
    }
    
    RezDirectoryContents* pDirectoryContents = rezDirectory->directoryContents;
    uint32 filesCount = pDirectoryContents->rezFilesCount;
    for (uint32 fileIdx = 0; fileIdx < filesCount; ++fileIdx)
    {
        filesInDirectory.push_back(RezFilePath(pDirectoryContents->rezFiles[fileIdx]));
    }

    return filesInDirectory;
}

static void FilesUnder(RezDirectory* dir, const std::string& path, std::vector<std::string>& out)
{
    if (dir == NULL || dir->directoryContents == NULL) return;
    const RezDirectoryContents* c = dir->directoryContents;
    for (uint32 i = 0; i < c->rezFilesCount; ++i)
    {
        const RezFile* f = c->rezFiles[i];
        out.push_back(path + "/" + f->name + "." + f->extension);
    }
    for (uint32 i = 0; i < c->rezDirectoriesCount; ++i)
    {
        FilesUnder(c->rezDirectories[i], path + "/" + c->rezDirectories[i]->name, out);
    }
}

bool ResourceRezArchive::VGetFilesUnder(const std::string& directory, std::vector<std::string>& out)
{
    FilesUnder(WAP_GetRezDirectoryFromRezArchive(_rezArchive, directory.c_str()), directory, out);
    return true;
}

//=================================================================================================
// class ResourceZipArchive
//
//     This class implements the IResourceFile interface with ZipFile
//

ResourceZipArchive::~ResourceZipArchive()
{
    SAFE_DELETE(m_pZipFile);
}

bool ResourceZipArchive::VOpen()
{
    m_pZipFile = new ZipFile;
    if (m_pZipFile)
    {
        return m_pZipFile->Init(m_FileName.c_str());
    }
    return false;
}

int32 ResourceZipArchive::VGetRawResourceSize(Resource* r)
{
    std::string path = r->GetName().c_str();
    int resourceNum = m_pZipFile->Find(path);
    if (resourceNum == -1)
    {
        LOG("ZIP lookup MISS: " + path);
        return -1;
    }

    LOG("ZIP lookup HIT: " + path + " (size: " + ToStr(m_pZipFile->GetFileLen(resourceNum)) + ")");
    return m_pZipFile->GetFileLen(resourceNum);
}

int32 ResourceZipArchive::VGetRawResource(Resource* r, char *buffer)
{
    int size = 0;
    std::string path = r->GetName();
    int resourceNum = m_pZipFile->Find(path);
    size = m_pZipFile->GetFileLen(resourceNum);
    if (size >= 0)
    {
        m_pZipFile->ReadFile(resourceNum, buffer);
    }

    return size;
}

int32 ResourceZipArchive::VGetNumResources() const
{
    return (m_pZipFile == NULL) ? 0 : m_pZipFile->GetNumFiles();
}

std::string ResourceZipArchive::VGetResourceName(int32 num) const
{
    std::string resName = "";
    if (m_pZipFile != NULL && num >= 0 && num < m_pZipFile->GetNumFiles())
    {
        resName = m_pZipFile->GetFilename(num);
    }
    return resName;
}

std::vector<std::string> ResourceZipArchive::GetAllFilesInDirectory(const char* directoryPath)
{
    std::vector<std::string> filesInDirectory;

    std::string dirPath = directoryPath;
    // Our directories beging and end with "/"
    if (dirPath.size() > 0 && dirPath[0] != '/')
    {
        dirPath.insert(0, "/");
    }
    if (dirPath.back() != '/')
    {
        dirPath += "/";
    }
    auto findIt = m_pZipFile->m_DirToFileListMap.find(dirPath);
    if (findIt != m_pZipFile->m_DirToFileListMap.end())
    {
        filesInDirectory.insert(filesInDirectory.end(), findIt->second.begin(), findIt->second.end());
    }

    return filesInDirectory;
}

//=================================================================================================
// class ResourceHandle
//

ResourceHandle::ResourceHandle(Resource& resource, char* buffer, uint32 size, ResourceCache* resCache)
    : _resource(resource)
{
    _buffer = buffer;
    _size = size;
    _extraData = NULL;
    _resourceCache = resCache;
}

#if defined(RECLAW_LOWMEM) || defined(__3DS__)
void ResourceHandle::FreeData()
{
    if (!_buffer) return;
    CacheFree(_buffer);
    _buffer = NULL;
    // (no longer counted: the cache's size is what it really holds)
    _resourceCache->MemoryHasBeenFreed(_size);
    _size = 0;
}
#endif

ResourceHandle::~ResourceHandle()
{
    CacheFree(_buffer);
    _buffer = NULL;

    _resourceCache->MemoryHasBeenFreed(_size);
}

//=================================================================================================
// class ResourceCache
//

ResourceCache::ResourceCache(const uint32 sizeInMB, IResourceFile* resourceFile, std::string name)
{
    m_Name = name;
    _cacheSize = sizeInMB * 1024 * 1024;
    _allocated = 0;
    _resourceFile = resourceFile;
#if defined(RECLAW_LOWMEM)
    s_Thread = SDL_ThreadID();
    All().push_back(this);
#endif
}

ResourceCache::~ResourceCache()
{
#if defined(RECLAW_LOWMEM)
    All().erase(std::remove(All().begin(), All().end(), this), All().end());
#endif
    while (!_lruList.empty())
    {
        FreeOneResource();
    }

    SAFE_DELETE(_resourceFile);
}

bool ResourceCache::Init()
{
    if (_resourceFile->VOpen())
    {
        return true;
    }

    return false;
}

void ResourceCache::RegisterLoader(std::shared_ptr<IResourceLoader> loader)
{
    _resourceLoaderList.push_front(loader);
}

// File loading time for the perf lines in reclaw.log
Uint64 g_PerfLoadTicks = 0, g_PerfFrameLoadTicks = 0;
int g_PerfLoads = 0;

std::shared_ptr<ResourceHandle> ResourceCache::GetHandle(Resource* r)
{
    std::shared_ptr<ResourceHandle> handle(Find(r));
    if (handle == nullptr)
    {
#if defined(OPENCLAW_STARTUP_TRACE)
        // Files that take long to read show up in reclaw.log (stutter hunting)
        const Uint64 t0 = SDL_GetPerformanceCounter();
        handle = Load(r);
        const Uint64 ticks = SDL_GetPerformanceCounter() - t0;
        g_PerfLoadTicks += ticks;
        g_PerfFrameLoadTicks += ticks;
        ++g_PerfLoads;
        const Uint32 ms = (Uint32)(ticks * 1000 / SDL_GetPerformanceFrequency());
#if defined(RECLAW_DREAMCAST)
        const Uint32 slowMs = 500;   // (the disc; the log itself is slow there)
#else
        const Uint32 slowMs = 15;
#endif
        if (ms >= slowMs) LOG_WARNING("slow load: " + r->GetName() + " " + std::to_string(ms) + " ms");
#else
        handle = Load(r);
#endif
    }
    else
    {
        Update(handle);
    }

    return handle;
}

static std::map<std::string, std::vector<char>> s_KeptFiles;

size_t ResourceCache::KeepFiles(const std::vector<std::string>& names, size_t budget)
{
    size_t total = 0;
    for (const auto& kv : s_KeptFiles) total += kv.second.size();
    for (const std::string& name : names)
    {
        Resource r(name);
        if (s_KeptFiles.count(r.GetName())) continue;
        int32 size = _resourceFile->VGetRawResourceSize(&r);
        if (size <= 0) continue;
        if (total + (size_t)size > budget) break;
        std::vector<char> data((size_t)size);
        if (_resourceFile->VGetRawResource(&r, data.data()) < 0) continue;
        total += (size_t)size;
        s_KeptFiles[r.GetName()].swap(data);
    }
    return total;
}

bool ResourceCache::ReadRaw(const std::string& name, std::vector<char>& out)
{
    Resource r(name);
    auto kept = s_KeptFiles.find(r.GetName());
    if (kept != s_KeptFiles.end()) { out = kept->second; return true; }
    const int32 size = _resourceFile->VGetRawResourceSize(&r);
    if (size <= 0) return false;
    out.resize((size_t)size);
    return _resourceFile->VGetRawResource(&r, out.data()) >= 0;
}

void ResourceCache::ClearKeptFiles()
{
    s_KeptFiles.clear();
}

std::shared_ptr<ResourceHandle> ResourceCache::Load(Resource* r)
{
    WATCH_FILE(r->GetName());
    std::shared_ptr<IResourceLoader> loader;
    std::shared_ptr<ResourceHandle> handle;

    for (auto resourceLoader : _resourceLoaderList)
    {
        std::shared_ptr<IResourceLoader> testLoader = resourceLoader;

        if (WildcardMatch(testLoader->VGetPattern().c_str(), r->GetName().c_str()))
        {
            loader = testLoader;
            break;
        }
    }

    if (!loader)
    {
        LOG_ERROR("Default resource loader for resource: " + r->GetName() + " not found");
        return nullptr;
    }

    auto kept = s_KeptFiles.find(r->GetName());
    int32 rawSize = kept != s_KeptFiles.end() ? (int32)kept->second.size() : _resourceFile->VGetRawResourceSize(r);
    if (rawSize < 0)
    {

        return nullptr;
    }

    int32 allocSize = rawSize + ((loader->VAddNullZero()) ? (1) : (0));
    const bool useRaw = loader->VUseRawFile();
    char* rawBuffer = useRaw ? Allocate(allocSize) : new (std::nothrow) char[allocSize];
#if defined(RECLAW_LOWMEM)
    // The compressed or downsampled source must fit before the decoder
    // can run its own memory retry. Evict one cached WAV per attempt.
    while (!rawBuffer && !useRaw && GiveBackMemory())
    {
        rawBuffer = new (std::nothrow) char[allocSize];
    }
#endif
    if (rawBuffer == NULL)
    {
        LOG_ERROR("Could not allocate enough memory for resource: " + r->GetName() + 
            " in resource file: " + _resourceFile->VGetName());
        return nullptr;
    }
    memset(rawBuffer, 0, allocSize);
    LOWMEM_TRACE("load: read " + r->GetName() + " (" + std::to_string(rawSize) + " bytes)");

    if (kept != s_KeptFiles.end())
    {
        memcpy(rawBuffer, kept->second.data(), kept->second.size());
    }
    else if (_resourceFile->VGetRawResource(r, rawBuffer) < 0)
    {
        LOG_ERROR("Could not retrieve data buffer from resource: " + r->GetName() + 
            " in resource file: " + _resourceFile->VGetName());
        return nullptr;
    }

    char* buffer = NULL;
    uint32 size = 0;

    // Just store binary data + size in handle
    if (loader->VUseRawFile())
    {
        buffer = rawBuffer;
        handle = std::shared_ptr<ResourceHandle>(new ResourceHandle(*r, buffer, rawSize, this));
    }
    else // Or store meaningful arbitrary file format
    {
        size = loader->VGetLoadedResourceSize(rawBuffer, rawSize);
#if defined(RECLAW_LOWMEM) || defined(__3DS__)
        // Memory: no loader writes into this buffer (sounds, XML, levels,
        // animations keep what they make in their extra data) - it doubled
        // every sound. Counted for the cache's size, not allocated.
        if (!MakeRoom(size))
        {
            delete[] rawBuffer;
            LOG_ERROR("Could not make room for resource: " + r->GetName() +
                " in resource file: " + _resourceFile->VGetName());
            return shared_ptr<ResourceHandle>();
        }
        _allocated += size;
        buffer = NULL;
#else
        buffer = Allocate(size);
        if (buffer == NULL)
        {
            LOG_ERROR("Could not allocate enough memory for resource: " + r->GetName() +
                " in resource file: " + _resourceFile->VGetName());
            return shared_ptr<ResourceHandle>();
        }
#endif
         
        handle = std::shared_ptr<ResourceHandle>(new ResourceHandle(*r, buffer, size, this));
        bool success = loader->VLoadResource(rawBuffer, rawSize, handle);

        if (loader->VDiscardRawBufferAfterLoad())
        {
            SAFE_DELETE_ARRAY(rawBuffer);
        }

        if (!success)
        {
            LOG_ERROR("Could not load resource: " + r->GetName() + " from raw data");
            return nullptr;
        }
    }

    if (!handle)
    {
        LOG_ERROR("Could not load any handle from resource: " + r->GetName() +
            " in resource file: " + _resourceFile->VGetName());
        return nullptr;
    }

    LOWMEM_TRACE("load: done");
    RECLAW_CACHE_CHANGING;
    _lruList.push_front(handle);
    _resourceMap[r->GetName()] = handle;

    return handle;
}

std::shared_ptr<ResourceHandle> ResourceCache::Find(Resource* r)
{
    auto it = _resourceMap.find(r->GetName());
    return it != _resourceMap.end() ? it->second : std::shared_ptr<ResourceHandle>();
}

void ResourceCache::Update(std::shared_ptr<ResourceHandle> handle)
{
    RECLAW_CACHE_CHANGING;
    _lruList.remove(handle);
    _lruList.push_front(handle);
}

char* ResourceCache::Allocate(uint32 size)
{
    if (!MakeRoom(size))
    {
        LOG_WARNING("Out of memory in resource cache");
        return NULL;
    }

    char* mem = CacheAlloc(size);
    if (mem)
    {
        _allocated += size;
    }

    return mem;
}

void ResourceCache::FreeOneResource()
{
    //LOG("FreeOneResource");
    RECLAW_CACHE_CHANGING;
    ResourceHandleList::iterator gonner = _lruList.end();
    gonner--;

    shared_ptr<ResourceHandle> handle = *gonner;

    _lruList.pop_back();
    _resourceMap.erase(handle->GetName());
}

void ResourceCache::FilesChanged()
{
    ClearKeptFiles();
    Flush();
#if defined(RECLAW_LOWMEM)
    _matchCache.clear();
#endif
}

void ResourceCache::Flush()
{
    while (!_lruList.empty())
    {
        std::shared_ptr<ResourceHandle> handle = *(_lruList.begin());
        Free(handle);
    }
}

bool ResourceCache::MakeRoom(uint32 size)
{
    if (size > _cacheSize)
    {
        return false;
    }

    int64 x = _cacheSize - _allocated;
    //LOG("Room left: " + ToStr(x));

    // Return NULL if there is no possibility to allocate memory
    while (size > (_cacheSize - _allocated))
    {
        if (_lruList.empty())
        {
            return false;
        }

        FreeOneResource();
    }

    return true;
}

void ResourceCache::Free(std::shared_ptr<ResourceHandle> gonner)
{
    RECLAW_CACHE_CHANGING;
    _lruList.remove(gonner);
    _resourceMap.erase(gonner->GetName());
}

#if defined(RECLAW_LOWMEM)
int ResourceCache::s_Changing = 0;
unsigned long ResourceCache::s_Thread = 0;

void ResourceCache::KeepFree(size_t bytes)
{
#if defined(RECLAW_DREAMCAST)
    for (;;)
    {
        // (what malloc has free and what it has not asked the system for yet:
        // KallistiOS leaves the top 64 KB to the stack)
        const struct mallinfo info = mallinfo();
        const uintptr_t end = (uintptr_t)_arch_mem_top - 65536, now = (uintptr_t)sbrk(0);
        const size_t unused = (size_t)info.fordblks + (end > now ? end - now : 0);
        if (unused >= bytes || !GiveBackMemory()) return;
    }
#else
    (void)bytes;
#endif
}

bool ResourceCache::GiveBackMemory()
{
    if (s_Changing != 0 || SDL_ThreadID() != s_Thread) return false;
    // (sounds only: they are held by shared pointers wherever they are used,
    // while a level or a palette is also used by its bare address)
    for (ResourceCache* cache : All())
    {
        for (auto it = cache->_lruList.rbegin(); it != cache->_lruList.rend(); ++it)
        {
            const std::string& name = (*it)->GetNameRef();
            if (name.size() < 4 || name.compare(name.size() - 4, 4, ".wav") != 0) continue;
            RECLAW_CACHE_CHANGING;
            cache->_resourceMap.erase(name);
            cache->_lruList.erase(std::next(it).base());
            return true;
        }
    }
    return false;
}

#endif

#if defined(RECLAW_LOWMEM) || defined(__3DS__)
void ResourceCache::Drop(const std::string& name)
{
    Resource r(name);
    auto it = _resourceMap.find(r.GetName());
    if (it == _resourceMap.end())
    {
        return;
    }
    if (it->second)
    {
        Free(it->second);
    }
    else
    {
        _resourceMap.erase(it);
    }
}
#endif

void ResourceCache::MemoryHasBeenFreed(uint32 size)
{
    _allocated -= size;
}

std::vector<std::string> ResourceCache::Match(const std::string pattern)
{
    std::vector<std::string> matchingNames;

    if (_resourceFile == NULL)
    {
        return matchingNames;
    }

    // Everything is converted into lower case so maintain consistency
    std::string patternCopy = pattern;
    std::transform(patternCopy.begin(), patternCopy.end(), patternCopy.begin(), (int(*)(int)) std::tolower);
#if defined(RECLAW_LOWMEM)
    {
        auto cached = _matchCache.find(patternCopy);
        if (cached != _matchCache.end())
        {
            return cached->second;
        }
    }
#endif

    uint32 numFiles = _resourceFile->VGetNumResources();
#if defined(RECLAW_LOWMEM)
    // Only the folder the pattern names, not all 13000 files of CLAW.REZ (0.3 s
    // on the Dreamcast, for every new animation, sound or picture folder)
    if (!patternCopy.empty() && patternCopy[0] == '/')
    {
        const size_t slash = patternCopy.rfind('/', patternCopy.find_first_of("*?"));
        std::vector<std::string> names;
        if (slash != std::string::npos && slash > 0 && _resourceFile->VGetFilesUnder(patternCopy.substr(0, slash), names))
        {
            for (std::string& name : names)
            {
                if (WildcardMatch(patternCopy.c_str(), name.c_str())) matchingNames.push_back(name);
            }
            numFiles = 0;
        }
    }
#endif
    for (uint32 fileIdx = 0; fileIdx < numFiles; ++fileIdx)
    {
        std::string fileNamePath = _resourceFile->VGetResourceName(fileIdx);
        // Everything is converted into lower case so maintain consistency
        std::transform(fileNamePath.begin(), fileNamePath.end(), fileNamePath.begin(), (int(*)(int)) std::tolower);

        //std::cout << "Filename: " << fileNamePath << ", Pattern: " << pattern << std::endl;

        if (WildcardMatch(patternCopy.c_str(), fileNamePath.c_str()))
        {
            matchingNames.push_back(fileNamePath);
        }
    }

#if defined(RECLAW_LOWMEM)
    // (only a folder's worth: a whole level's list would cost memory)
    if (matchingNames.size() <= 128)
    {
        _matchCache[patternCopy] = matchingNames;
    }
#endif
    return matchingNames;
}
using namespace std;
// Lazy loading support: Preload resources matching a pattern
// Progress callback allows UI updates during loading
// TODO: Add async/yield support for WASM using emscripten_sleep() to prevent blocking
int32 ResourceCache::Preload(const std::string pattern, void(*progressCallback)(int32, bool &))
{
    if (_resourceFile == NULL)
    {
        return 0;
    }

    int32 numFiles = _resourceFile->VGetNumResources();
    int32 loaded = 0;
    bool cancel = false;

    // Everything is converted into lower case so maintain consistency
    std::string patternCopy = pattern;
    std::transform(patternCopy.begin(), patternCopy.end(), patternCopy.begin(), (int(*)(int)) std::tolower);

    for (int32 fileIdx = 0; fileIdx < numFiles; ++fileIdx)
    {
        Resource resource(_resourceFile->VGetResourceName(fileIdx));
        //cout << "Checking pattern for resource: " << resource.GetName() << endl;

        if (WildcardMatch(patternCopy.c_str(), resource.GetName().c_str()))
        {
            // This loads unloaded resource and skips loaded ones
            GetHandle(&resource);
            ++loaded;
        }

        if (progressCallback != NULL)
        {
            progressCallback((fileIdx / numFiles) * 100, cancel);
        }
    }

    return loaded;
}

std::vector<std::string> ResourceCache::GetAllFilesInDirectory(const char* directoryPath)
{
    return _resourceFile->GetAllFilesInDirectory(directoryPath);
}