#include "PidLoader.h"
#include "PalLoader.h"
#include <cctype>
#include <string>

#include "../../Graphics2D/Image.h"
#include "../../GameApp/BaseGameApp.h"
#include "../../GameApp/BaseGameLogic.h"
#include "ResourceCorrection.h"

//=================================================================================================
// class PidResourceExtraData
//
//     This class implements the IResourceExtraData
//

PidResourceExtraData::~PidResourceExtraData()
{
    if (_pid != NULL)
    {
        WAP_PidDestroy(_pid);
    }
}

void PidResourceExtraData::LoadPid(char* rawBuffer, uint32 size, WapPal* palette, const char* resourceString)
{
    if (_pid == NULL)
    {
        _pid = WAP_PidLoadFromData(rawBuffer, size, palette);
        OnPidLoaded(resourceString, _pid);
    }
}

void PidResourceExtraData::LoadImage(char* rawBuffer, uint32 size, WapPal* palette, const char* resourceString)
{
#if defined(RECLAW_DREAMCAST)
    if (_pid == NULL && _image == NULL)
    {
        _image = shared_ptr<Image>(Image::CreateImageFromPidData(rawBuffer, size, palette, g_pApp->GetRenderer(), resourceString));
    }
    if (_image) return;
#endif
    if (_pid == NULL)
    {
        LoadPid(rawBuffer, size, palette, resourceString);
    }
    if (_image == NULL)
    {
        SDL_Renderer* renderer = g_pApp->GetRenderer();
        // Pictures of the level (not the menus') can be made bigger by a
        // pixel filter (Options > Graphics)
        bool filterable = false;
        if (resourceString)
        {
            std::string path(resourceString);
            for (char& ch : path) ch = (char)toupper((unsigned char)ch);
            filterable = path.find("MENU") == std::string::npos;
        }
        _image = shared_ptr<Image>(Image::CreateImage(_pid, renderer, filterable, resourceString, palette));
        WAP_PidDestroy(_pid); _pid = NULL;
        //SAFE_DELETE_ARRAY(rawBuffer);
    }
}

//=================================================================================================
// class PidResourceLoader
//
//     This class implements the IResourceLoader interface with PID file loading
//

WapPid* PidResourceLoader::LoadAndReturnPid(const char* resourceString, WapPal* palette)
{
    Resource resource(resourceString);

    shared_ptr<ResourceHandle> handle = g_pApp->GetResourceCache()->GetHandle(&resource);
    shared_ptr<PidResourceExtraData> extraData = std::static_pointer_cast<PidResourceExtraData>(handle->GetExtraData());

    if (!extraData)
    {
        extraData = shared_ptr<PidResourceExtraData>(new PidResourceExtraData());
        extraData->LoadPid(handle->GetDataBuffer(), handle->GetSize(), palette, resourceString);

        if (extraData->GetPid() == NULL)
        {
            LOG_ERROR(extraData->VToString() + ": GetPid() returned NULL. Check if PidResourceLoader is registered.");
            return NULL;
        }

        handle->SetExtraData(extraData);
    }

    return extraData->GetPid();
}

#if defined(__3DS__)
static std::map<std::string, shared_ptr<Image>> s_KeptImages;
#endif

void PidResourceLoader::ClearKept()
{
#if defined(__3DS__)
    s_KeptImages.clear();
#endif
}

size_t PidResourceLoader::KeptCount()
{
#if defined(__3DS__)
    return s_KeptImages.size();
#else
    return 0;
#endif
}

// Copies, one a level: the cache may drop the palette while pictures still use it
static const int NUM_LEVEL_PALETTES = 15;
static std::unique_ptr<WapPal> s_LevelPalettes[NUM_LEVEL_PALETTES];

static bool IsLevelPalette(const WapPal* palette)
{
    for (const std::unique_ptr<WapPal>& p : s_LevelPalettes)
    {
        if (p && p.get() == palette) return true;
    }
    return false;
}

WapPal* PidResourceLoader::GetPaletteFor(const std::string& imageDir, WapPal* palette)
{
    int level = 0;
    {
        std::string dir = imageDir;
        for (char& c : dir) c = (c == '\\') ? '/' : (char)tolower((unsigned char)c);
        if (dir.compare(0, 6, "/level") != 0) return palette;
        size_t pos = 6;
        while (pos < dir.size() && isdigit((unsigned char)dir[pos]) && pos < 9)
        {
            level = level * 10 + (dir[pos++] - '0');
        }
        if (level < 1 || level >= NUM_LEVEL_PALETTES || pos >= dir.size() || dir[pos] != '/') return palette;
    }
    shared_ptr<LevelData> pLevel = g_pApp->GetGameLogic() ? g_pApp->GetGameLogic()->GetCurrentLevelData() : nullptr;
    if (!pLevel || (int)pLevel->GetLevelNumber() == level) return palette;

    if (!s_LevelPalettes[level])
    {
        const std::string palDir = "/level" + ToStr(level) + "/palettes";
        if (g_pApp->GetResourceCache()->GetAllFilesInDirectory(palDir.c_str()).empty()) return palette;
        WapPal* own = PalResourceLoader::LoadAndReturnPal((palDir + "/main.pal").c_str());
        if (!own) return palette;
        s_LevelPalettes[level].reset(new WapPal(*own));
    }
    return s_LevelPalettes[level].get();
}

static shared_ptr<Image> LoadImageUncached(const char* resourceString, WapPal* palette);

shared_ptr<Image> PidResourceLoader::LoadAndReturnImage(const char* resourceString, WapPal* palette)
{
    // (keeping every picture of the level ran the 3DS's GPU memory out:
    // off; pictures were not what made the game stutter, sounds were)
#if 0
    Resource key(resourceString);   // (lower case)
    auto it = s_KeptImages.find(key.GetName());
    if (it != s_KeptImages.end()) return it->second;
    shared_ptr<Image> image = LoadImageUncached(resourceString, palette);
    if (image) s_KeptImages[key.GetName()] = image;
    return image;
#else
    return LoadImageUncached(resourceString, palette);
#endif
}

static shared_ptr<Image> LoadImageUncached(const char* resourceString, WapPal* palette)
{
    Resource resource(resourceString);

    shared_ptr<ResourceHandle> handle = g_pApp->GetResourceCache()->GetHandle(&resource);
    shared_ptr<PidResourceExtraData> extraData = std::static_pointer_cast<PidResourceExtraData>(handle->GetExtraData());

    if (!extraData)
    {
        extraData = shared_ptr<PidResourceExtraData>(new PidResourceExtraData());
        extraData->LoadImage(handle->GetDataBuffer(), handle->GetSize(), palette, resourceString);

        if (!extraData->GetImage())
        {
            LOG_ERROR(extraData->VToString() + ": GetImage() returned nullptr. Check if PidResourceLoader is registered.");
            return NULL;
        }

        handle->SetExtraData(extraData);
    }
    // Extra data could be created within LoadAndReturnPid but not the image
    else if (!extraData->GetImage())
    {
        extraData->LoadImage(handle->GetDataBuffer(), handle->GetSize(), palette, resourceString);

        if (!extraData->GetImage())
        {
            LOG_ERROR(extraData->VToString() + ": GetImage() returned nullptr. Check if PidResourceLoader is registered.");
            return NULL;
        }
    }
#if defined(RECLAW_LOWMEM) || defined(__3DS__)
    // Memory: the file's bytes are not needed once the picture exists
    // (only the loaders read a PID's bytes)
    handle->FreeData();
#endif

    return extraData->GetImage();
}

shared_ptr<PidResourceLoader> PidResourceLoader::Create()
{
    return shared_ptr<PidResourceLoader>(new PidResourceLoader());
};
void PidResourceLoader::Refilter(void (*progress)(int done, int total))
{
    std::vector<Image::Source> images = Image::FilterableImages();
    SDL_Renderer* renderer = g_pApp->GetRenderer();
    std::vector<char> raw;
    int done = 0;
    const int total = (int)images.size();
    Uint32 lastDraw = 0;
    for (const Image::Source& src : images)
    {
        ++done;
        // (pictures of an earlier level, with its palette gone: left alone)
        if (src.palette != g_pApp->GetCurrentPalette() && !IsLevelPalette(src.palette)) continue;
        if (g_pApp->GetResourceCache()->ReadRaw(src.path, raw) && !raw.empty())
        {
            if (WapPid* pid = WAP_PidLoadFromData(raw.data(), (uint32_t)raw.size(), src.palette))
            {
                OnPidLoaded(src.path.c_str(), pid);
                src.image->Rebuild(pid, renderer);
                WAP_PidDestroy(pid);
            }
        }
        if (progress && (SDL_GetTicks() - lastDraw >= 33 || done == total))
        {
            lastDraw = SDL_GetTicks();
            progress(done, total);
        }
    }
    LOG_WARNING("Pixel filter: " + ToStr(total) + " pictures made again");
}
