#include "ViewportRestore.h"
#include "../PortFeatures.h"
#include <algorithm>
#include <assert.h>
#include <SDL2/SDL_image.h>
#include "Image.h"
#include "../Resource/Loaders/ResourceCorrection.h"
#include "../SharedDefines.h"
#include <set>
#include <map>
#include <vector>
#include <memory>
#include <new>
#include <cstring>
#include "PixelFilters.h"
#if defined(RECLAW_PS2) || defined(RECLAW_DREAMCAST)
#define RECLAW_PALETTED 1   // 8-bit textures with palettes
#endif
#include "../../../platform/common/reclaw_bleed.h"
#if defined(RECLAW_PALETTED)
#include "../GameApp/BaseGameApp.h"
#include "../Logger/Logger.h"
#endif
int g_ReclawDeDithered = 0;

// ReClaw Asset Converter stores the original grid in the two spare PID
// words. Palette indices and offsets are still in the normal PID format.
static void RestorePidSize(Image* image, uint32_t tag, uint32_t dimensions,
                           uint32_t width, uint32_t height)
{
    if (tag != 0x31534352u) return; // RCS1, little endian
    const uint32_t w = dimensions & 65535u, h = dimensions >> 16;
    if (width && height && w >= width && h >= height && w <= 4096 && h <= 4096)
        image->SetLogicalSize((int)w, (int)h);
}

namespace
{
    // The pictures made from the game's images (their sampling follows
    // Image::SetSmooth).
    // (never freed: pictures kept in statics are destroyed at exit after
    // this set would be, and still take their texture out of it)
    std::set<SDL_Texture*>& SmoothTextures() { static auto* s = new std::set<SDL_Texture*>; return *s; }
    bool g_Smooth = false;
    // The filterable pictures' file and palette (Image::FilterableImages)
    struct FilterSource { std::string path; WapPal* palette; };
    std::map<Image*, FilterSource>& FilterSources() { static auto* s = new std::map<Image*, FilterSource>; return *s; }
    void AddSmoothTexture(SDL_Texture* t)
    {
#if !defined(RECLAW_GPU)
        if (!t) return;
        SmoothTextures().insert(t);
        SDL_SetTextureScaleMode(t, g_Smooth ? SDL_ScaleModeLinear : SDL_ScaleModeNearest);
#else
        (void)t;
#endif
    }
    void RemoveSmoothTexture(SDL_Texture* t)
    {
#if !defined(RECLAW_GPU)
        if (t) SmoothTextures().erase(t);
#else
        (void)t;
#endif
    }
}

static bool g_RendererGone = false;
void Image::OnRendererDestroyed()
{
    g_RendererGone = true;
}

void Image::SetSmooth(bool on)
{
    g_Smooth = on;
#if !defined(RECLAW_GPU)
    for (SDL_Texture* t : SmoothTextures())
        SDL_SetTextureScaleMode(t, on ? SDL_ScaleModeLinear : SDL_ScaleModeNearest);
#endif
}

// Memory report (Util/MemStats.h): the bytes of the pictures' textures
// (width x height x bytes per pixel, mirrored copies included).
#include "../Util/MemStats.h"
#include "../Util/StartupTrace.h"
static void TrackTexture(SDL_Texture* t, int sign)
{
    if (!t) return;
    int w = 0, h = 0;
    Uint32 format = 0;
    SDL_QueryTexture(t, &format, NULL, &w, &h);
    const int bpp = format ? std::max(1, (int)SDL_BYTESPERPIXEL(format)) : 4;
    MemStats::g_TextureBytes += sign * (int64_t)w * h * bpp;
    MemStats::g_TextureCount += sign;
}

Image::Image()
    :
    m_Width(0),
    m_Height(0),
    m_OffsetX(0),
    m_OffsetY(0),
    m_pTexture(NULL)
{
    
}

Image::Image(SDL_Texture* pSDLTexture)
    :
    m_pTexture(pSDLTexture),
    m_OffsetX(0),
    m_OffsetY(0)
{
    assert(pSDLTexture != NULL);
    SDL_QueryTexture(pSDLTexture, NULL, NULL, &m_Width, &m_Height);
    TrackTexture(pSDLTexture, +1);
}

Image::~Image()
{
#if !defined(RECLAW_GPU)
    if (g_RendererGone) return;   // (quitting: SDL freed the textures with the renderer)
#endif
    FilterSources().erase(this);
    RemoveSmoothTexture(m_pMirrored);
    RemoveSmoothTexture(m_pTexture);
    if (m_pMirrored) {
        TrackTexture(m_pMirrored, -1);
        SDL_DestroyTexture(m_pMirrored);
        m_pMirrored = NULL;
    }
    if (m_pTexture) {
        TrackTexture(m_pTexture, -1);
        SDL_DestroyTexture(m_pTexture);
        m_pTexture = NULL;
    }
}

SDL_Texture* Image::GetMirroredTexture(SDL_Renderer* pRenderer)
{
    if (m_pMirrored || !m_pTexture || !pRenderer) return m_pMirrored;
    Uint32 format = 0;
    int w = 0, h = 0;
    if (SDL_QueryTexture(m_pTexture, &format, NULL, &w, &h) != 0 || w <= 0 || h <= 0) return NULL;
    SDL_Texture* mirrored = SDL_CreateTexture(pRenderer, format, SDL_TEXTUREACCESS_TARGET, w, h);
    if (!mirrored) return NULL;

    SDL_BlendMode blend = SDL_BLENDMODE_BLEND;
    Uint8 alpha = 255, r = 255, g = 255, b = 255;
    SDL_GetTextureBlendMode(m_pTexture, &blend);
    SDL_GetTextureAlphaMod(m_pTexture, &alpha);
    SDL_GetTextureColorMod(m_pTexture, &r, &g, &b);
    SDL_Texture* previous = SDL_GetRenderTarget(pRenderer);
    SDL_Rect viewport, clip;
    SDL_RenderGetViewport(pRenderer, &viewport);
    const SDL_bool clipped = SDL_RenderIsClipEnabled(pRenderer);
    SDL_RenderGetClipRect(pRenderer, &clip);
    float scaleX = 1.0f, scaleY = 1.0f;
    SDL_RenderGetScale(pRenderer, &scaleX, &scaleY);

    // the pixels as they are (alpha included), mirrored, into the new texture
    SDL_SetRenderTarget(pRenderer, mirrored);
    SDL_SetTextureBlendMode(m_pTexture, SDL_BLENDMODE_NONE);
    SDL_SetTextureAlphaMod(m_pTexture, 255);
    SDL_SetTextureColorMod(m_pTexture, 255, 255, 255);
    SDL_RenderSetScale(pRenderer, 1.0f, 1.0f);
    SDL_RenderCopyEx(pRenderer, m_pTexture, NULL, NULL, 0, NULL, SDL_FLIP_HORIZONTAL);
    SDL_SetRenderTarget(pRenderer, previous);
    SDL_RenderSetScale(pRenderer, scaleX, scaleY);
    // The viewport back only if one was set: the whole target given back as a
    // set viewport stayed when the scale changed (the menus draw at scale 1),
    // cutting the pause menu to a corner of the screen.
    ReclawRestoreViewport(pRenderer, viewport, scaleX, scaleY);
    SDL_RenderSetClipRect(pRenderer, clipped ? &clip : NULL);

    SDL_SetTextureBlendMode(m_pTexture, blend);
    SDL_SetTextureAlphaMod(m_pTexture, alpha);
    SDL_SetTextureColorMod(m_pTexture, r, g, b);
    SDL_SetTextureBlendMode(mirrored, blend);
    m_pMirrored = mirrored;
    TrackTexture(m_pMirrored, +1);
    if (SmoothTextures().count(m_pTexture)) AddSmoothTexture(m_pMirrored);
    return m_pMirrored;
}

SDL_Rect Image::GetPositonRect(int32_t x, int32_t y)
{
    int positionX = x - m_Width / 2 + m_OffsetX;
    int positionY = y - m_Height / 2 + m_OffsetY;

    SDL_Rect rect = { positionX, positionY, m_Width, m_Height };

    return rect;
}

static void PutPixel(SDL_Surface *surface, int x, int y, Uint32 pixel)
{
    int bpp = surface->format->BytesPerPixel;
    /* Here p is the address to the pixel we want to set */
    Uint8 *p = (Uint8 *)surface->pixels + y * surface->pitch + x * bpp;

    switch (bpp) {
    case 1:
        *p = pixel;
        break;

    case 2:
        *(Uint16 *)p = pixel;
        break;

    case 3:
        if (SDL_BYTEORDER == SDL_BIG_ENDIAN) {
            p[0] = (pixel >> 16) & 0xff;
            p[1] = (pixel >> 8) & 0xff;
            p[2] = pixel & 0xff;
        }
        else {
            p[0] = pixel & 0xff;
            p[1] = (pixel >> 8) & 0xff;
            p[2] = (pixel >> 16) & 0xff;
        }
        break;

    case 4:
        *(Uint32 *)p = pixel;
        break;
    }
}

static SDL_Renderer* g_ScaledRenderer = NULL;
static float g_TextureScale = 1.0f;

void Image::SetScaledRenderer(SDL_Renderer* renderer, float scale)
{
    g_ScaledRenderer = renderer;
    g_TextureScale = scale;
}

#if defined(__3DS__) || defined(__PSL1GHT__)
// The picture at `scale` (below 1): each new pixel the alpha-weighted average
// of the source area it covers (transparent pixels do not darken the edges).
// The size is the one SDL draws it at: (int)(w * scale).
static SDL_Surface* ScaleDown(SDL_Surface* src, float scale)
{
    const int dw = (int)(src->w * scale), dh = (int)(src->h * scale);
    if (dw < 1 || dh < 1) return NULL;
    SDL_Surface* dst = SDL_CreateRGBSurfaceWithFormat(0, dw, dh, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!dst) return NULL;
    const float inv = 1.0f / scale;
    for (int y = 0; y < dh; ++y)
    {
        const float sy0 = y * inv, sy1 = std::min((float)src->h, (y + 1) * inv);
        Uint32* out = (Uint32*)((Uint8*)dst->pixels + y * dst->pitch);
        for (int x = 0; x < dw; ++x)
        {
            const float sx0 = x * inv, sx1 = std::min((float)src->w, (x + 1) * inv);
            float a = 0, r = 0, g = 0, b = 0, area = 0;
            for (int yy = (int)sy0; yy < sy1; ++yy)
            {
                const float wy = std::min(sy1, (float)(yy + 1)) - std::max(sy0, (float)yy);
                const Uint32* row = (const Uint32*)((const Uint8*)src->pixels + yy * src->pitch);
                for (int xx = (int)sx0; xx < sx1; ++xx)
                {
                    const float w = wy * (std::min(sx1, (float)(xx + 1)) - std::max(sx0, (float)xx));
                    const Uint32 p = row[xx];
                    const float pa = (float)(p >> 24) * w;
                    a += pa;
                    r += ((p >> 16) & 0xFF) * pa;
                    g += ((p >> 8) & 0xFF) * pa;
                    b += (p & 0xFF) * pa;
                    area += w;
                }
            }
            if (a <= 0.0f || area <= 0.0f) { out[x] = 0; continue; }
            const Uint32 A = (Uint32)std::min(255.0f, a / area + 0.5f);
            out[x] = (A << 24) | ((Uint32)(r / a + 0.5f) << 16) | ((Uint32)(g / a + 0.5f) << 8) | (Uint32)(b / a + 0.5f);
        }
    }
    return dst;
}
#endif

#if defined(RECLAW_PALETTED)
// PS2, Dreamcast: the game's pictures as 8-bit textures with a palette (CLUT) - half the
// memory of 16-bit ones and the original's exact colours. libwap gives the
// pixels as colours: they are matched back to the level's palette (all the
// level's pictures then share one CLUT); a picture with colours of its own
// (embedded palette) gets a palette made from them. NULL: not possible here
// (16-bit then).
#if defined(RECLAW_DREAMCAST)
// (platform/deps/patches/SDLdc-textures.patch; the PVR holds four palettes)
extern "C" int SDL_DC_SetTexturePalette(SDL_Texture* texture, const SDL_Color* colors, int ncolors);
extern "C" void SDL_DC_SetSeeThroughIndex(int index);   // of the next 8-bit texture made
static bool g_NoVideoMemory = false;   // the last picture did not fit (16-bit would not either)
#define SDL_PS2_SetTexturePalette SDL_DC_SetTexturePalette
#else
extern "C" int SDL_PS2_SetTexturePalette(SDL_Texture* texture, const SDL_Color* colors, int ncolors);
#endif

namespace
{
    // Level palette colour -> index (opaque entries; open addressing)
    struct PaletteLookup
    {
        WAP_ColorRGBA source[256];
        bool valid = false;
        int transparent = -1;              // first see-through entry
        uint32_t keys[1024];
        int16_t slots[1024];
        SDL_Color colors[256];

        static uint32_t Key(const WAP_ColorRGBA& c) { return ((uint32_t)c.r << 16) | ((uint32_t)c.g << 8) | c.b; }
        static uint32_t Hash(uint32_t k) { return (k * 2654435761u) >> 22; }   // 10 bits

        void Build(const WapPal* pal)
        {
            memcpy(source, pal->colors, sizeof(source));
            transparent = -1;
            for (int i = 0; i < 1024; ++i) slots[i] = -1;
            for (int i = 0; i < 256; ++i)
            {
                const WAP_ColorRGBA& c = pal->colors[i];
                const bool opaque = c.a >= 128;
                colors[i] = SDL_Color{ c.r, c.g, c.b, (Uint8)(opaque ? 255 : 0) };
                if (!opaque)
                {
                    if (transparent < 0) transparent = i;
                    continue;
                }
                const uint32_t k = Key(c);
                for (uint32_t h = Hash(k);; h = (h + 1) & 1023)
                {
                    if (slots[h] < 0) { slots[h] = (int16_t)i; keys[h] = k; break; }
                    if (keys[h] == k) break;                      // the first entry of a colour wins
                }
            }
            valid = true;
        }

        int Find(const WAP_ColorRGBA& c) const
        {
            if (c.a < 128) return transparent;
            const uint32_t k = Key(c);
            for (uint32_t h = Hash(k);; h = (h + 1) & 1023)
            {
                if (slots[h] < 0) return -1;
                if (keys[h] == k) return slots[h];
            }
        }
    };

    PaletteLookup g_LevelPalette;
    int g_Paletted = 0, g_OwnPalette = 0, g_NotPaletted = 0;

    bool PalettedTexturesSupported(SDL_Renderer* renderer)
    {
        static int s_Supported = -1;
        if (s_Supported < 0)
        {
            s_Supported = 0;
            SDL_RendererInfo info;
            // config.xml <PalettedTextures>false</PalettedTextures>: 16-bit everywhere
            if (g_pApp && !g_pApp->GetGameConfig()->palettedTextures)
            {
                LOG_WARNING("Pictures: 8-bit off in config.xml, 16-bit");
                return false;
            }
            if (SDL_GetRendererInfo(renderer, &info) == 0)
                for (Uint32 i = 0; i < info.num_texture_formats; ++i)
                    if (info.texture_formats[i] == SDL_PIXELFORMAT_INDEX8) s_Supported = 1;
            LOG_WARNING(s_Supported ? "Pictures: 8-bit with palettes" : "Pictures: no 8-bit textures, 16-bit");
        }
        return s_Supported == 1;
    }

    // An 8-bit surface (PCX: menus, screens) as an 8-bit texture with its
    // palette; the colour key's entry see-through. NULL: 16-bit as before.
    SDL_Texture* PalettedTextureFromSurface(SDL_Surface* surface, SDL_Renderer* renderer)
    {
        if (!surface || !surface->format || surface->format->BytesPerPixel != 1 || !surface->format->palette ||
            surface->w <= 0 || surface->h <= 0 || !PalettedTexturesSupported(renderer))
            return NULL;
        const SDL_Palette* pal = surface->format->palette;
        SDL_Color colors[256];
        for (int i = 0; i < 256; ++i)
        {
            colors[i] = i < pal->ncolors ? pal->colors[i] : SDL_Color{ 0, 0, 0, 255 };
            colors[i].a = 255;
        }
        Uint32 key = 0;
        const bool keyed = SDL_GetColorKey(surface, &key) == 0 && key < 256;
        if (keyed) colors[key].a = 0;
        SDL_Texture* texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_INDEX8, SDL_TEXTUREACCESS_STATIC, surface->w, surface->h);
        if (!texture) return NULL;
        bool ok = SDL_LockSurface(surface) == 0;
        if (ok)
        {
            ok = SDL_UpdateTexture(texture, NULL, surface->pixels, surface->pitch) == 0;
            SDL_UnlockSurface(surface);
        }
        if (!ok || SDL_PS2_SetTexturePalette(texture, colors, 256) != 0)
        {
            SDL_DestroyTexture(texture);
            return NULL;
        }
        SDL_SetTextureBlendMode(texture, keyed ? SDL_BLENDMODE_BLEND : SDL_BLENDMODE_NONE);
        return texture;
    }

    SDL_Texture* PalettedTextureFromPid(WapPid* pid, SDL_Renderer* renderer)
    {
        const uint32_t width = pid->width, height = pid->height, count = pid->colorsCount;
        if (!PalettedTexturesSupported(renderer) || width == 0 || height == 0 || count != width * height) return NULL;

        std::vector<Uint8> indices(count);
        bool opaque = true;
        const SDL_Color* colors = NULL;
        SDL_Color own[256];

        // 1. the level's palette
        const WapPal* pal = g_pApp ? g_pApp->GetCurrentPalette() : NULL;
        bool matched = false;
        if (pal)
        {
            if (!g_LevelPalette.valid || memcmp(g_LevelPalette.source, pal->colors, sizeof(g_LevelPalette.source)) != 0)
                g_LevelPalette.Build(pal);
            matched = true;
            uint32_t lastKey = 0xFFFFFFFFu;
            int last = -1;
            for (uint32_t i = 0; i < count; ++i)
            {
                const WAP_ColorRGBA& c = pid->colors[i];
                const uint32_t k = c.a < 128 ? 0xFF000000u : PaletteLookup::Key(c);
                int idx = (k == lastKey) ? last : g_LevelPalette.Find(c);
                if (idx < 0) { matched = false; break; }
                lastKey = k; last = idx;
                if (c.a < 128) opaque = false;
                indices[i] = (Uint8)idx;
            }
            if (matched) colors = g_LevelPalette.colors;
        }
        // 2. a palette from the picture's own colours (see-through = 0)
        if (!matched)
        {
            opaque = true;
            int n = 1;
            own[0] = SDL_Color{ 0, 0, 0, 0 };
            std::map<uint32_t, int> seen;
            for (uint32_t i = 0; i < count; ++i)
            {
                const WAP_ColorRGBA& c = pid->colors[i];
                if (c.a < 128) { indices[i] = 0; opaque = false; continue; }
                const uint32_t k = PaletteLookup::Key(c);
                auto it = seen.find(k);
                if (it == seen.end())
                {
                    if (n >= 256) { ++g_NotPaletted; return NULL; }
                    own[n] = SDL_Color{ c.r, c.g, c.b, 255 };
                    it = seen.emplace(k, n++).first;
                }
                indices[i] = (Uint8)it->second;
            }
            colors = own;
        }

#if defined(RECLAW_DREAMCAST)
        if (!opaque) SDL_DC_SetSeeThroughIndex(matched ? g_LevelPalette.transparent : 0);
        SDL_ClearError();
#endif
        SDL_Texture* texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_INDEX8, SDL_TEXTUREACCESS_STATIC, (int)width, (int)height);
#if defined(RECLAW_DREAMCAST)
        g_NoVideoMemory = !texture || SDL_UpdateTexture(texture, NULL, indices.data(), (int)width) != 0;
        if (g_NoVideoMemory && texture) { SDL_DestroyTexture(texture); texture = NULL; }
#endif
        if (!texture) { ++g_NotPaletted; return NULL; }
        if (
#if !defined(RECLAW_DREAMCAST)
            SDL_UpdateTexture(texture, NULL, indices.data(), (int)width) != 0 ||
#endif
            SDL_PS2_SetTexturePalette(texture, colors, 256) != 0)
        {
            SDL_DestroyTexture(texture);
            ++g_NotPaletted;
            return NULL;
        }
        SDL_SetTextureBlendMode(texture, opaque ? SDL_BLENDMODE_NONE : SDL_BLENDMODE_BLEND);
        if (matched) ++g_Paletted; else ++g_OwnPalette;
        if (((g_Paletted + g_OwnPalette) & 255) == 1)
            LOG_WARNING("8-bit pictures: " + std::to_string(g_Paletted) + " with the level's palette, " +
                        std::to_string(g_OwnPalette) + " with their own, " + std::to_string(g_NotPaletted) + " 16-bit");
        return texture;
    }
}
#endif

SDL_Texture* Image::GetTextureFromPid(WapPid* pid, SDL_Renderer* renderer)
{
    assert(pid != NULL);
    assert(renderer != NULL);

    uint32_t width = pid->width;
    uint32_t height = pid->height;

#if defined(RECLAW_PALETTED)
    if (SDL_Texture* paletted = PalettedTextureFromPid(pid, renderer))
    {
        return paletted;
    }
#if defined(RECLAW_DREAMCAST)
    if (g_NoVideoMemory)
    {
        g_NoVideoMemory = false;
        return NULL;
    }
#endif
#endif

#if defined(__3DS__) || defined(__PSL1GHT__)
    // 3DS, PS3 (software rendering): ARGB8888 like the frame the game draws into,
    // so SDL blits with its fast paths; images without transparent pixels
    // (most tiles) are copied without blending.
    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormat(0, width, height, 32, SDL_PIXELFORMAT_ARGB8888);
    assert(surface != NULL);
    bool opaque = true;
    {
        uint32_t colorsCount = std::min<uint32_t>(pid->colorsCount, width * height);
        for (uint32_t i = 0; i < colorsCount; i++)
        {
            WAP_ColorRGBA c = pid->colors[i];
            if (c.a != 255) opaque = false;
            Uint32* row = (Uint32*)((Uint8*)surface->pixels + (i / width) * surface->pitch);
            row[i % width] = ((Uint32)c.a << 24) | ((Uint32)c.r << 16) | ((Uint32)c.g << 8) | c.b;
        }
    }
    if (renderer == g_ScaledRenderer && g_TextureScale < 0.99f)
    {
        if (SDL_Surface* scaled = ScaleDown(surface, g_TextureScale))
        {
            SDL_FreeSurface(surface);
            surface = scaled;
        }
    }
    SDL_Texture* texture = SDL_CreateTextureFromSurface(renderer, surface);
    assert(texture != NULL);
    if (texture && opaque) SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_NONE);
#elif defined(RECLAW_TEXTURE_16BIT)
    // PS2, Dreamcast: 16-bit pictures (half the memory of 32-bit ones). The
    // game's pictures are paletted with see-through or opaque pixels, so one
    // bit of alpha loses nothing; the 5-bit colours are what the consoles show.
    static Uint32 s_Format = 0;
    if (!s_Format)
    {
        s_Format = SDL_PIXELFORMAT_ARGB1555;
        SDL_RendererInfo info;
        if (SDL_GetRendererInfo(renderer, &info) == 0)
        {
            const Uint32 wanted[] = { SDL_PIXELFORMAT_ARGB1555, SDL_PIXELFORMAT_ABGR1555, SDL_PIXELFORMAT_RGBA5551,
                                      SDL_PIXELFORMAT_BGRA5551, SDL_PIXELFORMAT_ARGB4444, SDL_PIXELFORMAT_ABGR4444 };
            bool found = false;
            for (Uint32 f : wanted)
            {
                for (Uint32 i = 0; i < info.num_texture_formats && !found; ++i)
                {
                    if (info.texture_formats[i] == f) { s_Format = f; found = true; }
                }
                if (found) break;
            }
        }
        LOG(std::string("16-bit pictures: ") + SDL_GetPixelFormatName(s_Format));
    }
    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormat(0, width, height, 16, s_Format);
    assert(surface != NULL);
    bool opaque = true;
    {
        uint32_t colorsCount = std::min<uint32_t>(pid->colorsCount, width * height);
#if defined(RECLAW_SMOOTH_WHEN_ZOOMED)
        // Smooth sampling (view zoomed out) mixes a sprite's edge with the
        // see-through pixels next to it: they take an opaque neighbour's
        // colour (no dark outlines) and stay see-through.
        std::vector<uint32_t> argb, bled;
        const uint32_t* prepared = nullptr;
        if (pid->colorsCount == width * height)
        {
            argb.resize(colorsCount);
            for (uint32_t i = 0; i < colorsCount; ++i)
            {
                const WAP_ColorRGBA& p = pid->colors[i];
                argb[i] = ((uint32_t)(p.a >= 128 ? 255 : 0) << 24) | ((uint32_t)p.r << 16) | ((uint32_t)p.g << 8) | p.b;
            }
            prepared = ReclawBleedAlpha(argb.data(), (int)width, (int)width, (int)height, bled);
        }
#endif
        for (uint32_t i = 0; i < colorsCount; i++)
        {
            WAP_ColorRGBA c = pid->colors[i];
            Uint8 a = c.a >= 128 ? 255 : 0;
#if defined(RECLAW_SMOOTH_WHEN_ZOOMED)
            if (prepared) { c.r = (uint8_t)(prepared[i] >> 16); c.g = (uint8_t)(prepared[i] >> 8); c.b = (uint8_t)prepared[i]; }
#endif
            if (!a) opaque = false;
            Uint16* row = (Uint16*)((Uint8*)surface->pixels + (i / width) * surface->pitch);
            row[i % width] = (Uint16)SDL_MapRGBA(surface->format, c.r, c.g, c.b, a);
        }
    }
    SDL_Texture* texture = SDL_CreateTexture(renderer, s_Format, SDL_TEXTUREACCESS_STATIC, width, height);
    if (texture)
    {
        SDL_UpdateTexture(texture, NULL, surface->pixels, surface->pitch);
        SDL_SetTextureBlendMode(texture, opaque ? SDL_BLENDMODE_NONE : SDL_BLENDMODE_BLEND);
    }
    else
    {
        texture = SDL_CreateTextureFromSurface(renderer, surface);
    }
#else
    SDL_Surface* surface = Util::CreateRGBSurface(0, width, height, 32);
    assert(surface != NULL);

    uint32_t colorIdx;
    uint32_t colorsCount = pid->colorsCount;
#if defined(RECLAW_SDL_SMOOTH)
    // Smooth sampling mixes a sprite's edge with the see-through pixels next
    // to it: those take the colour of an opaque neighbour (no dark outlines);
    // dithered see-through areas become half-transparent (reclaw_bleed.h).
    std::vector<WAP_ColorRGBA> bled(pid->colors, pid->colors + colorsCount);
    if (colorsCount == width * height)
    {
        std::vector<uint32_t> argb(colorsCount), out;
        for (uint32_t i = 0; i < colorsCount; ++i)
        {
            const WAP_ColorRGBA& c = pid->colors[i];
            argb[i] = ((uint32_t)c.a << 24) | ((uint32_t)c.r << 16) | ((uint32_t)c.g << 8) | c.b;
        }
        if (const uint32_t* p = ReclawPreparePicture(argb.data(), (int)width, (int)width, (int)height, out))
        {
            for (uint32_t i = 0; i < colorsCount; ++i)
            {
                WAP_ColorRGBA& c = bled[i];
                c.a = (uint8_t)(p[i] >> 24); c.r = (uint8_t)(p[i] >> 16); c.g = (uint8_t)(p[i] >> 8); c.b = (uint8_t)p[i];
            }
        }
    }
    const WAP_ColorRGBA* colors = bled.data();
#else
    const WAP_ColorRGBA* colors = pid->colors;
#endif
    for (colorIdx = 0; colorIdx < colorsCount; colorIdx++)
    {
        WAP_ColorRGBA color = colors[colorIdx];
        uint32_t x = colorIdx % width;
        uint32_t y = colorIdx / width;

        PutPixel(surface, x, y, SDL_MapRGBA(surface->format, color.r, color.g, color.b, color.a));
    }

    SDL_Texture* texture = SDL_CreateTextureFromSurface(renderer, surface);
    assert(texture != NULL);
#endif

    SDL_FreeSurface(surface);

    return texture;
}

static int g_Filter = 0;


std::vector<Image::Source> Image::FilterableImages()
{
    std::vector<Source> v;
    for (auto& kv : FilterSources()) v.push_back(Source{ kv.first, kv.second.path, kv.second.palette });
    return v;
}

bool Image::Rebuild(WapPid* pid, SDL_Renderer* renderer)
{
    if (!pid || !renderer) return false;
    SDL_Texture* tex = NULL;
    int scale = 1;
    if (g_Filter != 0)
    {
        tex = FilteredTextureFromPid(pid, renderer, g_Filter);
        if (tex) scale = 2;
    }
    if (!tex) tex = GetTextureFromPid(pid, renderer);
    if (!tex) return false;
    RemoveSmoothTexture(m_pMirrored);
    RemoveSmoothTexture(m_pTexture);
    if (m_pMirrored) { TrackTexture(m_pMirrored, -1); SDL_DestroyTexture(m_pMirrored); m_pMirrored = NULL; }
    if (m_pTexture) { TrackTexture(m_pTexture, -1); SDL_DestroyTexture(m_pTexture); }
    m_pTexture = tex;
    TrackTexture(m_pTexture, +1);
    m_TexScale = scale;
    AddSmoothTexture(m_pTexture);
    return true;
}

void Image::SetFilter(int kind)
{
    g_Filter = (kind > 0 && kind < PixelFilters::Count) ? kind : 0;
}

int Image::Filter() { return g_Filter; }

static int g_FilteredCount = 0;
int Image::FilteredCount() { return g_FilteredCount; }

// The picture made twice as big by a pixel filter (its colours as in
// GetTextureFromPid). Null if that cannot be done (the caller makes the plain one).
SDL_Texture* Image::FilteredTextureFromPid(WapPid* pid, SDL_Renderer* renderer, int kind)
{
    const int w = (int)pid->width, h = (int)pid->height;
    if (w <= 0 || h <= 0 || w > 1024 || h > 1024 || (uint32_t)(w * h) != pid->colorsCount) return NULL;
    std::vector<uint32_t> src((size_t)w * h);
    bool opaque = true;
    for (size_t i = 0; i < src.size(); ++i)
    {
        const WAP_ColorRGBA c = pid->colors[i];
        if (c.a != 255) opaque = false;
        src[i] = ((uint32_t)c.a << 24) | ((uint32_t)c.r << 16) | ((uint32_t)c.g << 8) | c.b;
    }
    std::vector<uint32_t> big;
    PixelFilters::Upscale2x((PixelFilters::Kind)kind, src.data(), w, h, big);
    const uint32_t* pixels = big.data();
#if !defined(RECLAW_GPU)
    // (for smooth sampling: see-through pixels coloured like their neighbours;
    // the GPU shims do this themselves)
    std::vector<uint32_t> bled;
    if (const uint32_t* b = ReclawPreparePicture(pixels, w * 2, w * 2, h * 2, bled)) pixels = b;
#endif
    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormatFrom((void*)pixels, w * 2, h * 2, 32, w * 2 * 4, SDL_PIXELFORMAT_ARGB8888);
    if (!surface) return NULL;
    SDL_Texture* texture = SDL_CreateTextureFromSurface(renderer, surface);
    SDL_FreeSurface(surface);
    if (texture) ++g_FilteredCount;
    if (texture && opaque) SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_NONE);
    else if (texture) SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
    return texture;
}

#if defined(RECLAW_DREAMCAST)
Image* Image::CreateImageFromPidData(const char* data, uint32_t size, const WapPal* palette, SDL_Renderer* renderer,
                                     const char* resource)
{
    const WapPal* level = g_pApp ? g_pApp->GetCurrentPalette() : NULL;
    if (!data || size <= 32 || !palette || !level || g_Filter != 0 || !PalettedTexturesSupported(renderer)) return NULL;
    uint32_t head[8];
    memcpy(head, data, sizeof(head));
    const uint32_t flags = head[1], width = head[2], height = head[3];
    if ((flags & WAP_PID_FLAG_EMBEDDED_PALETTE) || width == 0 || height == 0 || width > 1024 || height > 1024) return NULL;
    if (palette != level && memcmp(palette->colors, level->colors, sizeof(g_LevelPalette.source)) != 0) return NULL;
    if (!g_LevelPalette.valid || memcmp(g_LevelPalette.source, level->colors, sizeof(g_LevelPalette.source)) != 0)
        g_LevelPalette.Build(level);
    if (g_LevelPalette.transparent < 0) return NULL;

    // (as WAP_PidLoadFromData reads them)
    const Uint8* in = (const Uint8*)data + 32;
    const Uint8* const end = (const Uint8*)data + size;
    const uint32_t count = width * height;
    const Uint8 clear = (Uint8)g_LevelPalette.transparent;
    std::unique_ptr<Uint8[]> pixels(new (std::nothrow) Uint8[count]);
    if (!pixels) return NULL;
    bool opaque = true;
    uint32_t at = 0;
    while (at < count)
    {
        if (in >= end) return NULL;
        uint32_t n = *in++;
        if (flags & WAP_PID_FLAG_COMPRESSION)
        {
            if (n > 128)
            {
                n = std::min<uint32_t>(n - 128, count - at);
                memset(&pixels[at], clear, n);
                at += n;
                opaque = false;
                continue;
            }
            if ((uint32_t)(end - in) < std::min<uint32_t>(n, count - at)) return NULL;
            for (; n > 0 && at < count; --n)
            {
                const Uint8 c = *in++;
                const bool see = level->colors[c].a < 128;
                if (see) opaque = false;
                pixels[at++] = see ? clear : c;
            }
        }
        else
        {
            uint32_t run = 1;
            if (n > 192)
            {
                run = n - 192;
                if (in >= end) return NULL;
                n = *in++;
            }
            const bool see = level->colors[n].a < 128;
            if (see) opaque = false;
            run = std::min<uint32_t>(run, count - at);
            memset(&pixels[at], see ? clear : (Uint8)n, run);
            at += run;
        }
    }

    if (!opaque) SDL_DC_SetSeeThroughIndex(clear);
    SDL_Texture* texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_INDEX8, SDL_TEXTUREACCESS_STATIC, (int)width, (int)height);
    if (!texture) return NULL;
    if (SDL_UpdateTexture(texture, NULL, pixels.get(), (int)width) != 0 ||
        SDL_PS2_SetTexturePalette(texture, g_LevelPalette.colors, 256) != 0)
    {
        SDL_DestroyTexture(texture);
        return NULL;
    }
    SDL_SetTextureBlendMode(texture, opaque ? SDL_BLENDMODE_NONE : SDL_BLENDMODE_BLEND);
    ++g_Paletted;

    WapPid offsets = {};
    offsets.offsetX = (int32_t)head[4];
    offsets.offsetY = (int32_t)head[5];
    if (resource) OnPidLoaded(resource, &offsets);
    Image* image = new Image();
    image->m_Width = (int)width;
    image->m_Height = (int)height;
    RestorePidSize(image, head[6], head[7], width, height);
    image->m_OffsetX = offsets.offsetX;
    image->m_OffsetY = offsets.offsetY;
    image->m_pTexture = texture;
    TrackTexture(texture, +1);
    AddSmoothTexture(texture);
    return image;
}
#endif

#if defined(RECLAW_PS2) || defined(RECLAW_PSP)
bool Image::DrawRope(SDL_Renderer* renderer, const SDL_Rect& dst, bool mirrored) const
{
    if (!m_RopeStrips) return false;
    // Scale shared edges rather than strip lengths to avoid seams.
    const int w = m_RopeStrips->width, h = m_RopeStrips->height;
    for (const auto& s : m_RopeStrips->strips)
    {
        SDL_Rect src = { s.u, s.v, s.w, s.h };
        const int x0 = s.x * dst.w / w, x1 = (s.x + s.w) * dst.w / w;
        const int y0 = s.y * dst.h / h, y1 = (s.y + s.h) * dst.h / h;
        SDL_Rect dest = { dst.x + (mirrored ? dst.w - x1 : x0), dst.y + y0, x1 - x0, y1 - y0 };
        if (mirrored) SDL_RenderCopyEx(renderer, m_pTexture, &src, &dest, 0, nullptr, SDL_FLIP_HORIZONTAL);
        else SDL_RenderCopy(renderer, m_pTexture, &src, &dest);
    }
    return true;
}
#endif

Image* Image::CreateImage(WapPid* pid, SDL_Renderer* renderer, bool filterable,
                          const char* sourcePath, WapPal* sourcePalette)
{
#if defined(RECLAW_PS2) || defined(RECLAW_PSP)
    // Pack only rope animation frames. The logical size and offsets still
    // describe the original frame, including the swinging trigger position.
    if (pid && pid->colors && pid->width <= 512 && pid->height <= 512 &&
        pid->colorsCount == pid->width * pid->height && sourcePath && g_Filter == 0 &&
        (strstr(sourcePath, "/images/rope/frame") || strstr(sourcePath, "/IMAGES/ROPE/FRAME")))
    {
        std::vector<RopeAtlas::Strip> strips;
        std::vector<WAP_ColorRGBA> pixels;
        int w = 0, h = 0;
        if (RopeAtlas::Pack(pid->colors, pid->width, pid->height, strips, pixels, w, h))
        {
            WapPid packed = *pid;
            packed.width = w;
            packed.height = h;
            packed.colors = pixels.data();
            packed.colorsCount = w * h;
            std::unique_ptr<Image> compact(new Image());
            if (compact->Initialize(&packed, renderer, false))
            {
                compact->SetLogicalSize(pid->width, pid->height);
                RestorePidSize(compact.get(), pid->unk0, pid->unk1, pid->width, pid->height);
                compact->m_RopeStrips.reset(new RopeLayout());
                compact->m_RopeStrips->width = pid->width;
                compact->m_RopeStrips->height = pid->height;
                compact->m_RopeStrips->strips.swap(strips);
                return compact.release();
            }
        }
    }
#endif
    Image* image = new Image();
    if (!image->Initialize(pid, renderer, filterable))
    {
        delete image;
        return NULL;
    }
    if (filterable && sourcePath) FilterSources()[image] = FilterSource{ sourcePath, sourcePalette };

    return image;
}

Image* Image::CreatePcxImage(char* rawBuffer, uint32_t size, SDL_Renderer* renderer, bool useColorKey, SDL_Color colorKey)
{
    Image* pImage = new Image();
    SDL_RWops* pRWops = SDL_RWFromMem((void*)rawBuffer, size);
    LOWMEM_TRACE("pcx: decode");
    SDL_Surface* pSurface = IMG_LoadPCX_RW(pRWops);
    if (pSurface == NULL)
    {
        LOG_ERROR(IMG_GetError());
        delete pImage;
        return NULL;
    }
#if defined(RECLAW_LOWMEM)
    {
        char t[96];
        snprintf(t, sizeof(t), "pcx: %dx%d, %d bit", pSurface->w, pSurface->h, pSurface->format ? pSurface->format->BitsPerPixel : 0);
        LOWMEM_TRACE(t);
    }
#endif

    if (useColorKey && colorKey.a == 1 && colorKey.r == 0 && colorKey.g == 0 && colorKey.b == 0
        && pSurface->w > 0 && pSurface->h > 0)
    {
        // Key on the raw value of the top-left pixel (palette index for 8-bit PCX).
        Uint32 key = 0;
        if (SDL_LockSurface(pSurface) == 0)
        {
            const Uint8* p = (const Uint8*)pSurface->pixels;
            switch (pSurface->format->BytesPerPixel)
            {
                case 1: key = p[0]; break;
                case 2: key = *(const Uint16*)p; break;
                case 3: key = SDL_BYTEORDER == SDL_BIG_ENDIAN ? (p[0] << 16 | p[1] << 8 | p[2])
                                                               : (p[0] | p[1] << 8 | p[2] << 16); break;
                default: key = *(const Uint32*)p; break;
            }
            SDL_UnlockSurface(pSurface);
        }
        SDL_SetColorKey(pSurface, SDL_TRUE, key);
    }
    else if (useColorKey)
    {
        SDL_SetColorKey(pSurface, SDL_TRUE, SDL_MapRGB(pSurface->format, colorKey.r, colorKey.g, colorKey.b));
    }

    // A picture larger than the GPU's textures (PS2: 1024x1024, e.g. the
    // widened menu background) is made smaller; the image keeps its size,
    // so it is simply drawn stretched.
    const int fullW = pSurface->w, fullH = pSurface->h;
    {
        SDL_RendererInfo info;
        if (SDL_GetRendererInfo(renderer, &info) == 0 && info.max_texture_width > 0 && info.max_texture_height > 0 &&
            (fullW > info.max_texture_width || fullH > info.max_texture_height))
        {
            int w = fullW, h = fullH;
            while (w > info.max_texture_width || h > info.max_texture_height) { w = (w + 1) / 2; h = (h + 1) / 2; }
            SDL_Surface* pFull = SDL_ConvertSurfaceFormat(pSurface, SDL_PIXELFORMAT_ARGB8888, 0);
            SDL_Surface* pSmall = pFull ? SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888) : NULL;
            if (pSmall)
            {
                SDL_SetSurfaceBlendMode(pFull, SDL_BLENDMODE_NONE);
                SDL_BlitScaled(pFull, NULL, pSmall, NULL);
                Uint32 key = 0;
                if (SDL_GetColorKey(pSurface, &key) == 0)
                {
                    Uint8 r, g, b;
                    SDL_GetRGB(key, pSurface->format, &r, &g, &b);
                    SDL_SetColorKey(pSmall, SDL_TRUE, SDL_MapRGB(pSmall->format, r, g, b));
                }
                SDL_FreeSurface(pSurface);
                pSurface = pSmall;
                LOG_WARNING("Picture " + std::to_string(fullW) + "x" + std::to_string(fullH) +
                            " larger than the GPU allows: made " + std::to_string(w) + "x" + std::to_string(h));
            }
            if (pFull) SDL_FreeSurface(pFull);
        }
    }

#if defined(RECLAW_SDL_SMOOTH)
    {
        // Smoothing samples the transparent pixels around a picture too:
        // their colour (the key, often pink) showed as a fringe round the
        // menus' words. Here the picture gets real transparency and the
        // transparent pixels next to the ink take the ink's colour.
        Uint32 key = 0;
        if (SDL_GetColorKey(pSurface, &key) == 0)
        {
            Uint8 kr, kg, kb;
            SDL_GetRGB(key, pSurface->format, &kr, &kg, &kb);
            SDL_Surface* pRgba = SDL_ConvertSurfaceFormat(pSurface, SDL_PIXELFORMAT_ARGB8888, 0);
            if (pRgba && SDL_LockSurface(pRgba) == 0)
            {
                const int w = pRgba->w, h = pRgba->h;
                std::vector<Uint32> px((size_t)w * h);
                for (int y = 0; y < h; ++y)
                    memcpy(&px[(size_t)y * w], (Uint8*)pRgba->pixels + (size_t)y * pRgba->pitch, (size_t)w * 4);
                const Uint32 keyRgb = ((Uint32)kr << 16) | ((Uint32)kg << 8) | kb;
                for (Uint32& c : px) c = ((c & 0xFFFFFF) == keyRgb) ? 0u : (c | 0xFF000000u);
                // two rounds: transparent pixels take the average of the
                // opaque (or already filled) ones around them, alpha stays 0
                std::vector<Uint8> filled((size_t)w * h);
                for (size_t i = 0; i < px.size(); ++i) filled[i] = (px[i] >> 24) ? 1 : 0;
                for (int round = 0; round < 2; ++round)
                {
                    std::vector<Uint32> next = px;
                    std::vector<Uint8> nextFilled = filled;
                    for (int y = 0; y < h; ++y)
                        for (int x = 0; x < w; ++x)
                        {
                            size_t i = (size_t)y * w + x;
                            if (filled[i]) continue;
                            int n = 0, r = 0, g = 0, b = 0;
                            for (int dy = -1; dy <= 1; ++dy)
                                for (int dx = -1; dx <= 1; ++dx)
                                {
                                    int xx = x + dx, yy = y + dy;
                                    if (xx < 0 || yy < 0 || xx >= w || yy >= h) continue;
                                    size_t j = (size_t)yy * w + xx;
                                    if (!filled[j]) continue;
                                    r += (px[j] >> 16) & 0xFF; g += (px[j] >> 8) & 0xFF; b += px[j] & 0xFF; ++n;
                                }
                            if (n)
                            {
                                next[i] = ((Uint32)(r / n) << 16) | ((Uint32)(g / n) << 8) | (Uint32)(b / n);
                                nextFilled[i] = 1;
                            }
                        }
                    px.swap(next);
                    filled.swap(nextFilled);
                }
                for (int y = 0; y < h; ++y)
                    memcpy((Uint8*)pRgba->pixels + (size_t)y * pRgba->pitch, &px[(size_t)y * w], (size_t)w * 4);
                SDL_UnlockSurface(pRgba);
                SDL_SetSurfaceBlendMode(pRgba, SDL_BLENDMODE_BLEND);
                SDL_FreeSurface(pSurface);
                pSurface = pRgba;
            }
            else if (pRgba)
            {
                SDL_FreeSurface(pRgba);
            }
        }
    }
#endif

    LOWMEM_TRACE("pcx: texture");
    SDL_Texture* pTexture = NULL;
#if defined(RECLAW_PALETTED)
    pTexture = PalettedTextureFromSurface(pSurface, renderer);   // (half the memory)
#endif
    if (!pTexture) pTexture = SDL_CreateTextureFromSurface(renderer, pSurface);
    SDL_FreeSurface(pSurface);
    LOWMEM_TRACE(pTexture ? "pcx: texture ok" : "pcx: texture FAILED");

    if (pTexture == NULL)
    {
        LOG_ERROR(IMG_GetError());
        delete pImage;
        return NULL;
    }

    if (!pImage->Initialize(pTexture))
    {
        LOG_ERROR(IMG_GetError());
        delete pImage;
        SDL_DestroyTexture(pTexture);
        return NULL;
    }
    pImage->m_Width = fullW;    // (drawn at the full size)
    pImage->m_Height = fullH;
    // Options > smoothing covers the menus' PCX pictures too
    AddSmoothTexture(pTexture);
    LOWMEM_TRACE("pcx: image initialized");

    return pImage;
}

Image* Image::CreatePngImage(char* rawBuffer, uint32_t size, SDL_Renderer* renderer)
{
    Image* pImage = new Image();
    SDL_RWops* pRWops = SDL_RWFromMem((void*)rawBuffer, size);
    SDL_Surface* pSurface = IMG_LoadPNG_RW(pRWops);
    if (pSurface == NULL)
    {
        LOG_ERROR(IMG_GetError());
        delete pImage;
        return NULL;
    }

    SDL_Texture* pTexture = SDL_CreateTextureFromSurface(renderer, pSurface);
    SDL_FreeSurface(pSurface);

    if (pTexture == NULL)
    {
        LOG_ERROR(IMG_GetError());
        delete pImage;
        return NULL;
    }

    if (!pImage->Initialize(pTexture))
    {
        LOG_ERROR(IMG_GetError());
        delete pImage;
        SDL_DestroyTexture(pTexture);
        return NULL;
    }
    AddSmoothTexture(pTexture);     // menu PNGs: follow Options > smoothing too

    return pImage;
}

Image* Image::CreateImageFromColor(SDL_Color color, int w, int h, SDL_Renderer* pRenderer)
{
    Image* pImage = new Image();

    SDL_Surface* pSurface = SDL_CreateRGBSurface(0, w, h, 32, 0, 0, 0, 0);
    SDL_FillRect(pSurface, NULL, SDL_MapRGB(pSurface->format, color.r, color.g, color.b));
    SDL_Texture* pTextureRect = SDL_CreateTextureFromSurface(pRenderer, pSurface);

    SDL_FreeSurface(pSurface);

    if (pTextureRect == NULL)
    {
        LOG_ERROR(IMG_GetError());
        delete pImage;
        return NULL;
    }

    if (!pImage->Initialize(pTextureRect))
    {
        LOG_ERROR(IMG_GetError());
        delete pImage;
        SDL_DestroyTexture(pTextureRect);
        return NULL;
    }

    return pImage;
}

bool Image::Initialize(WapPid* pid, SDL_Renderer* renderer, bool filterable)
{
    if (pid == NULL || renderer == NULL)
    {
        return false;
    }

    m_Width = pid->width;
    m_Height = pid->height;
    RestorePidSize(this, pid->unk0, pid->unk1, pid->width, pid->height);
    m_OffsetX = pid->offsetX;
    m_OffsetY = pid->offsetY;

    m_pTexture = NULL;
    if (filterable && g_Filter != 0)
    {
        m_pTexture = FilteredTextureFromPid(pid, renderer, g_Filter);
        if (m_pTexture) m_TexScale = 2;
    }
    if (m_pTexture == NULL) m_pTexture = GetTextureFromPid(pid, renderer);
    if (m_pTexture == NULL)
    {
        return false;
    }
    TrackTexture(m_pTexture, +1);
    AddSmoothTexture(m_pTexture);

    return true;
}

void Image::FollowSmoothing()
{
    AddSmoothTexture(m_pTexture);
}

bool Image::Initialize(SDL_Texture* pTexture)
{
    if (pTexture == NULL)
    {
        return false;
    }

    SDL_QueryTexture(pTexture, NULL, NULL, &m_Width, &m_Height);
    m_OffsetX = m_OffsetY = 0;
    m_pTexture = pTexture;
    TrackTexture(m_pTexture, +1);

    return true;
}