#ifndef RESOURCECACHE_H_
#define RESOURCECACHE_H_

#include <list>
#include <map>
#include <vector>

#include <stdlib.h>
#include <libwap.h>
#include "../SharedDefines.h"
#include "ZipFile.h"

class Resource
{
public:
    Resource(const std::string &name);

    inline std::string GetName() { return _name; }
    const std::string& GetNameRef() const { return _name; }

protected:
    std::string _name;
};

//-------------------------------------------------------------------------------------------------
// Interfaces
//-------------------------------------------------------------------------------------------------

class IResourceExtraData
{
public:
    virtual std::string VToString() = 0;
};

// This would work well in a perfect universe witihout any code repetition but not all
// resources have this simple LoadAndReturn routine
/*template <typename T>
class IResourceExtraData
{
public:
    virtual std::string VToString() = 0;
    T* GetExtraData() { return _extraData; }
    static T* LoadAndReturnExtraData(const char* resourceString)
    {
        Resource resource(resourceString);

        std::shared_ptr<ResourceHandle> handle = g_pApp->GetResourceCache()->GetHandle(&resource));
        std::shared_ptr<T> extraData = std::static_pointer_cast<T>(handle->GetExtraData());

        if (!extraData)
        {
            LOG_ERROR("Could not cast type to: " + VToString() + ". Check if proper resource loader is registered.");
            return NULL;
        }

        return extraData->GetExtraData();
    }

protected:
    T* _extraData;
};*/

class IResourceFile
{
public:
    virtual bool VOpen() = 0;
    virtual std::string VGetName() const = 0;
    virtual int32 VGetRawResourceSize(Resource* r) = 0;
    virtual int32 VGetRawResource(Resource* r, char* outBuffer) = 0;
    virtual int32 VGetNumResources() const = 0;
    virtual std::string VGetResourceName(int32 num) const = 0;
    virtual bool VIsUsingDevelopmentDIrectories() const = 0;
    virtual std::vector<std::string> GetAllFilesInDirectory(const char* directoryPath) = 0;
    // The names of all the files under a folder ("/claw/anis"), its folders'
    // included, in VGetResourceName's order. False: not supported here.
    virtual bool VGetFilesUnder(const std::string& directory, std::vector<std::string>& out) { return false; }
    virtual ~IResourceFile() { }
};

class ResourceHandle;
class IResourceLoader
{
public:
    virtual std::string VGetPattern() = 0;
    virtual bool VUseRawFile() = 0;
    virtual bool VDiscardRawBufferAfterLoad() = 0;
    virtual bool VAddNullZero() { return false; }
    virtual uint32 VGetLoadedResourceSize(char* rawBuffer, uint32 rawSize) = 0;
    virtual bool VLoadResource(char* buffer, uint32 rawSize, std::shared_ptr<ResourceHandle> handle) = 0;
};

//-------------------------------------------------------------------------------------------------

class ResourceRezArchive : public IResourceFile
{
public:
    ResourceRezArchive(const std::string rezArchiveFileName);
    virtual ~ResourceRezArchive();

    // Interface
    virtual bool VOpen();
    virtual std::string VGetName() const { return _rezArchiveFileName; }
    virtual int32 VGetRawResourceSize(Resource* r);
    virtual int32 VGetRawResource(Resource* r, char* outBuffer);
    virtual int32 VGetNumResources() const;
    virtual std::string VGetResourceName(int32 num) const;
    virtual bool VIsUsingDevelopmentDIrectories() const { return false; }
    virtual std::vector<std::string> GetAllFilesInDirectory(const char* directoryPath);
    virtual bool VGetFilesUnder(const std::string& directory, std::vector<std::string>& out) override;

private:
    RezArchive* _rezArchive;
    std::string _rezArchiveFileName;
};

class ResourceZipArchive : public IResourceFile
{
public:
    ResourceZipArchive(const std::string resFileName) { m_pZipFile = NULL; m_FileName = resFileName; }
    virtual ~ResourceZipArchive();

    virtual bool VOpen();
    virtual std::string VGetName() const { return m_FileName; }
    virtual int32 VGetRawResourceSize(Resource* r);
    virtual int32 VGetRawResource(Resource* r, char *buffer);
    virtual int32 VGetNumResources() const;
    virtual std::string VGetResourceName(int32 num) const;
    virtual bool VIsUsingDevelopmentDIrectories() const { return false; }
    virtual std::vector<std::string> GetAllFilesInDirectory(const char* directoryPath);

private:
    ZipFile *m_pZipFile;
    std::string m_FileName;
};

//------------------------------------------------------------------------------------------------

class ResourceCache;
class ResourceHandle
{
public:
    ResourceHandle(Resource& resource, char* buffer, uint32 size, ResourceCache* resCache);
    virtual ~ResourceHandle();

    const std::string GetName() { return _resource.GetName(); }
    const std::string& GetNameRef() const { return _resource.GetNameRef(); }
    uint32 GetSize() const { return _size; }
#if defined(RECLAW_LOWMEM) || defined(__3DS__)
    // The file's bytes given back once what was made from them (a picture)
    // exists; the handle stays (no longer counted in the cache's size)
    void FreeData();
#endif
    char* GetDataBuffer() const { return _buffer; }
    char* GetWritableBuffer() { return _buffer; }

    std::shared_ptr<IResourceExtraData> GetExtraData() { return _extraData; }
    void SetExtraData(std::shared_ptr<IResourceExtraData> extraData) { _extraData = extraData; }

protected:
    Resource _resource;
    char* _buffer;
    uint32 _size;
    std::shared_ptr<IResourceExtraData> _extraData;
    ResourceCache* _resourceCache;

private:
};

typedef std::list<std::shared_ptr<ResourceHandle>> ResourceHandleList;
typedef std::list<std::shared_ptr<IResourceLoader>> ResourceLoaderList;
typedef std::map<std::string, std::shared_ptr<ResourceHandle>> ResourceHandleMap;

class ResourceCache
{
public:
    ResourceCache(const uint32 sizeInMb, IResourceFile* resourceFile, std::string name = "");
    virtual ~ResourceCache();

    bool Init();

    std::string GetName() { return m_Name; }

    void RegisterLoader(std::shared_ptr<IResourceLoader> loader);

    std::shared_ptr<ResourceHandle> GetHandle(Resource* r);

    int32 Preload(const std::string pattern, void(*progressCallback)(int32, bool &));
    std::vector<std::string> Match(const std::string pattern);
    // The files' bytes read now and kept in memory (until ClearKeptFiles);
    // loading them later reads no card. Stops at `budget` bytes. Returns the
    // bytes kept.
    size_t KeepFiles(const std::vector<std::string>& names, size_t budget);
    void ClearKeptFiles();
    // A file's bytes read from the archive (kept bytes used if there)
    bool ReadRaw(const std::string& name, std::vector<char>& out);
    std::vector<std::string> GetAllFilesInDirectory(const char* directoryPath);

    void Flush();
    // Files under known names are other ones now: nothing loaded so far stays
    void FilesChanged();
#if defined(RECLAW_LOWMEM) || defined(__3DS__)
    // One resource out of the cache now (with what was made from it); read
    // again when next asked for
    void Drop(const std::string& name);
#endif
#if defined(RECLAW_LOWMEM)
    // Memory ran out: a sound nobody has asked for the longest leaves the
    // caches (read again from the disc when next played). false: none left, or
    // not now (a cache is being changed, another thread).
    static bool GiveBackMemory();
    // Sounds make room until so much is free (Dreamcast; elsewhere nothing).
    // What cannot ask for memory twice - a file, a picture - finds it then.
    static void KeepFree(size_t bytes);
#endif

    bool IsUsingDevelopmentDirectories() { assert(_resourceFile != NULL); return _resourceFile->VIsUsingDevelopmentDIrectories(); }

    void MemoryHasBeenFreed(uint32 size);
    uint64 GetAllocated() const { return _allocated; }

protected:
    bool MakeRoom(uint32 size);
    char* Allocate(uint32 size);
    void Free(std::shared_ptr<ResourceHandle> gonner);

    std::shared_ptr<ResourceHandle> Load(Resource* r);
    std::shared_ptr<ResourceHandle> Find(Resource* r);
    void Update(std::shared_ptr<ResourceHandle> handle);

    void FreeOneResource();

private:
#if defined(RECLAW_LOWMEM)
    static std::vector<ResourceCache*>& All() { static std::vector<ResourceCache*> s_All; return s_All; }
    static int s_Changing;                   // lists being changed (GiveBackMemory must wait)
    static unsigned long s_Thread;           // the game's thread
    struct Changing { Changing() { ++s_Changing; } ~Changing() { --s_Changing; } };
#define RECLAW_CACHE_CHANGING Changing changing
#else
#define RECLAW_CACHE_CHANGING do {} while (0)
#endif
    std::string m_Name;
    IResourceFile* _resourceFile;
#if defined(RECLAW_LOWMEM)
    // Match() results by pattern: every animated actor asked for its folder
    // and each answer went through all of CLAW.REZ (~0.2 s on the PS2)
    std::map<std::string, std::vector<std::string>> _matchCache;
#endif

    uint64 _cacheSize;
    uint64 _allocated;

    ResourceHandleList _lruList;
    ResourceLoaderList _resourceLoaderList;
    ResourceHandleMap _resourceMap;
};

#endif