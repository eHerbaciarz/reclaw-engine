#ifndef WAVLOADER_H_
#define WAVLOADER_H_

#include <Tinyxml/tinyxml.h>
#include "../ResourceCache.h"
#include <SDL2/SDL_mixer.h>
#include <memory>
#include <tinyxml.h>

class WavResourceExtraData : public IResourceExtraData
{
public:
    virtual ~WavResourceExtraData();

    virtual std::string VToString() { return "WavResourceExtraData"; }
#if defined(RECLAW_PSP)
    void LoadWavSound(std::unique_ptr<char[]> source, uint32 size, bool customAmbient);
#else
    void LoadWavSound(char* rawBuffer, uint32 size);
#endif
    shared_ptr<Mix_Chunk> GetSound() { return _sound; }

private:
    shared_ptr<Mix_Chunk> _sound;
};

class WavResourceLoader : public IResourceLoader
{
public:
    virtual std::string VGetPattern() { return "*.wav"; }
    virtual bool VUseRawFile() { return false; }
#if defined(RECLAW_PSP)
    // VLoadResource takes ownership, including on failure.
    virtual bool VDiscardRawBufferAfterLoad() { return false; }
#else
    virtual bool VDiscardRawBufferAfterLoad() { return true; }
#endif
    virtual uint32 VGetLoadedResourceSize(char* rawBuffer, uint32 rawSize);
    virtual bool VLoadResource(char* rawBuffer, uint32 rawSize, std::shared_ptr<ResourceHandle> handle);

    static shared_ptr<Mix_Chunk> LoadAndReturnSound(const char* resourceString);
    // 3DS: sounds stay loaded for the whole level (like PidResourceLoader's
    // pictures). Cleared when a level is loaded (no sound plays then).
    static void ClearKept();
#if defined(RECLAW_PSP)
    // Own the long-clip slot and its cached ambience only for this level.
    static bool ReserveCustomAmbience(bool enable);
#endif
    static std::shared_ptr<WavResourceLoader> Create();
};

#endif
