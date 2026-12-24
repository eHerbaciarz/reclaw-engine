#ifndef PIDLOADER_H_
#define PIDLOADER_H_

#include <libwap.h>
#include <tinyxml.h>
#include "../ResourceCache.h"

class Image;
class PidResourceExtraData : public IResourceExtraData
{
public:
    PidResourceExtraData() { _pid = NULL; _image = nullptr; }
    virtual ~PidResourceExtraData();

    virtual std::string VToString() { return "PidResourceExtraData"; }
    void LoadPid(char* rawBuffer, uint32 size, WapPal* palette, const char* resourceString);
    void LoadImage(char* rawBuffer, uint32 size, WapPal* palette, const char* resourceString);
    WapPid* GetPid() { return _pid; }
    shared_ptr<Image> GetImage() { return _image; }

private:
    WapPid* _pid;
    // Use shared_ptr here so that objects that are using it can dictate its lifetime
    shared_ptr<Image> _image;
};

class PidResourceLoader : public IResourceLoader
{
public:
    virtual std::string VGetPattern() { return "*.pid"; }
    virtual bool VUseRawFile() { return true; }
    virtual bool VDiscardRawBufferAfterLoad() { return true; }
    virtual uint32 VGetLoadedResourceSize(char* rawBuffer, uint32 rawSize) { return rawSize; }
    virtual bool VLoadResource(char* rawBuffer, uint32 rawSize, std::shared_ptr<ResourceHandle> handle) { return true; }

    static WapPid* LoadAndReturnPid(const char* resourceString, WapPal* palette);
    static shared_ptr<Image> LoadAndReturnImage(const char* resourceString, WapPal* palette);
    // The palette the pictures of a directory were drawn for: another level's own
    // (/LEVEL12/IMAGES/... in a custom level made from level 5), else the one given.
    static WapPal* GetPaletteFor(const std::string& imageDir, WapPal* palette);
    // Options > Graphics > filter changed: the level's pictures made again
    // (progress(done, total) now and then, for a loading bar).
    static void Refilter(void (*progress)(int done, int total));
    // 3DS: pictures stay loaded for the whole level (the small resource cache
    // let them go, and actors made later read them from the SD card again:
    // stutter). Cleared when a level is loaded.
    static void ClearKept();
    static size_t KeptCount();
    static std::shared_ptr<PidResourceLoader> Create();
};

#endif