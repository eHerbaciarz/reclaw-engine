#include "../Graphics2D/CrtEffect.h"
#include "../Util/StartupTrace.h"
#include "TitleScroll.h"

#ifndef __EMSCRIPTEN__

#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>
#include <SDL2/SDL_mixer.h>

#include <algorithm>
#include <cmath>
#include <vector>

#include "../Platform/Input/BlockingInput.h"

#include "../GameApp/BaseGameApp.h"
#include "../Audio/Audio.h"
#include "../Graphics2D/Image.h"
#include "../Resource/ResourceMgr.h"
#include "../Resource/Loaders/PcxLoader.h"
#include "../Resource/Loaders/WavLoader.h"
#include "../Video/Native/MoviePlayer.h"
#include "../Events/Events.h"
#include "../Events/EventMgr.h"
#include "../SoundStrings.h"

namespace
{
    // Layout of the original 640x480 screen.
    const int kScreenW = 640;
    const int kScreenH = 480;
    const int kRollD = 78;          // roll diameter (as thick as in the original)
    const int kRollOverhang = 8;    // rolls stick out a little above/below the paper

    // Timing (ms).
    const Uint32 kUnrollMs = 1100;
    const Uint32 kHoldMs = 2300;           // without the title melody
    const Uint32 kMinHoldMs = 800;
    const Uint32 kRollUpBeforeEndMs = 250; // start rolling up just before the melody ends
    const Uint32 kRollUpMs = 800;

    const char* kTitlePath = "/STATES/ATTRACT/SCREENS/TITLE.PCX";
    const char* kPaperPath = "/STATES/ROLLER/SCREENS/PAPER.PCX";
    const char* kMenuPath = "/STATES/MENU/SCREENS/MENU.PCX";
    const char* kUnrollSound = "/STATES/ATTRACT/SOUNDS/UNROLL.WAV";
    const char* kTitleSound = "/STATES/ATTRACT/SOUNDS/TITLE.WAV";
    const char* kRollUpSound = "/STATES/ATTRACT/SOUNDS/ROLLUP.WAV";

    const double kPi = 3.14159265358979323846;

    bool HasResource(const char* path)
    {
        Resource r(path);
        return g_pApp->GetResourceMgr()->VGetHandle(&r) != nullptr;
    }

    SDL_Surface* LoadPcxSurface(const char* path)
    {
        Resource r(path);
        shared_ptr<ResourceHandle> h = g_pApp->GetResourceMgr()->VGetHandle(&r);
        if (!h || !h->GetDataBuffer()) return nullptr;
        SDL_Surface* raw = IMG_LoadPCX_RW(SDL_RWFromConstMem(h->GetDataBuffer(), (int)h->GetSize()));
        if (!raw) return nullptr;
        SDL_Surface* argb = SDL_ConvertSurfaceFormat(raw, SDL_PIXELFORMAT_ARGB8888, 0);
        SDL_FreeSurface(raw);
        return argb;
    }

    Uint32* Row(SDL_Surface* s, int y) { return (Uint32*)((Uint8*)s->pixels + y * s->pitch); }
    int Chan(Uint32 c, int shift) { return (int)((c >> shift) & 0xFF); }

    // The map's plain texture, `wide` x 480: what lies under the title map and
    // its rolls. The main menu's own background, in the same place, so the menu
    // that unrolls next continues it; its skull and logo are covered with
    // PAPER.PCX - the same picture without them, only brighter (in ReClaw's
    // 1664x486 MENU.PCX it lies at 512, 2). With another MENU.PCX: PAPER.PCX,
    // mirrored to the sides.
    SDL_Surface* MakeTable(SDL_Surface* paper, int wide)
    {
        const int kPaperX = 512, kPaperY = 2, kFeather = 32;
        SDL_Surface* out = SDL_CreateRGBSurfaceWithFormat(0, wide, kScreenH, 32, SDL_PIXELFORMAT_ARGB8888);
        if (!out) return nullptr;
        SDL_Surface* menu = LoadPcxSurface(kMenuPath);
        if (menu && (menu->w != 1664 || menu->h != 486 || paper->w != 640 || paper->h != 480))
        {
            SDL_FreeSurface(menu);
            menu = nullptr;
        }
        if (menu)
        {
            // how much darker the menu's picture is, from the strips at the paper's sides
            double gain[3] = { 1.0, 1.0, 1.0 };
            for (int c = 0; c < 3; ++c)
            {
                double sumMenu = 0.0, sumPaper = 1.0;
                for (int y = 0; y < paper->h; ++y)
                    for (int x = 0; x < kFeather; ++x)
                        for (int px : { x, paper->w - 1 - x })
                        {
                            sumMenu += Chan(Row(menu, y + kPaperY)[kPaperX + px], c * 8);
                            sumPaper += Chan(Row(paper, y)[px], c * 8);
                        }
                gain[c] = sumMenu / sumPaper;
            }
            for (int y = 0; y < menu->h; ++y)
            {
                const Uint32* src = Row(paper, std::max(0, std::min(paper->h - 1, y - kPaperY)));
                Uint32* dst = Row(menu, y) + kPaperX;
                for (int x = 0; x < paper->w; ++x)
                {
                    const double k = std::min(1.0, (std::min(x, paper->w - 1 - x) + 0.5) / kFeather);
                    Uint32 made = 0xFF000000u;
                    for (int c = 0; c < 3; ++c)
                    {
                        const double v = Chan(src[x], c * 8) * gain[c] * k + Chan(dst[x], c * 8) * (1.0 - k);
                        made |= (Uint32)std::min(255.0, v + 0.5) << (c * 8);
                    }
                    dst[x] = made;
                }
            }
        }
        SDL_Surface* from = menu ? menu : paper;
        const double step = from->h / (double)kScreenH;   // (as the menu draws it: full height, centred)
        const int period = 2 * from->w;
        auto mirrored = [from, period](int x)
        {
            x = ((x % period) + period) % period;
            return x < from->w ? x : period - 1 - x;
        };
        for (int y = 0; y < kScreenH; ++y)
        {
            const double fy = std::max(0.0, std::min(from->h - 1.0, (y + 0.5) * step - 0.5));
            const int y0 = (int)fy, y1 = std::min(from->h - 1, y0 + 1);
            const double ky = fy - y0;
            const Uint32 *a = Row(from, y0), *b = Row(from, y1);
            Uint32* dst = Row(out, y);
            for (int x = 0; x < wide; ++x)
            {
                const double fx = from->w / 2.0 + (x + 0.5 - wide / 2.0) * step - 0.5;
                const int ix = (int)std::floor(fx), x0 = mirrored(ix), x1 = mirrored(ix + 1);
                const double kx = fx - ix;
                Uint32 made = 0xFF000000u;
                for (int sh = 0; sh < 24; sh += 8)
                {
                    const double top = Chan(a[x0], sh) * (1.0 - kx) + Chan(a[x1], sh) * kx;
                    const double low = Chan(b[x0], sh) * (1.0 - kx) + Chan(b[x1], sh) * kx;
                    made |= (Uint32)(top * (1.0 - ky) + low * ky + 0.5) << sh;
                }
                dst[x] = made;
            }
        }
        if (menu) SDL_FreeSurface(menu);
        return out;
    }

    // Lays the title map on the table's picture (in its middle). The map has torn
    // edges on black: that black (from the picture's rim inwards, not the black
    // inside the map) is left out, and the map throws a soft shadow.
    void LayTitle(SDL_Surface* table, SDL_Surface* title)
    {
        const int w = title->w, h = title->h;
        const int offX = (table->w - w) / 2, offY = (table->h - h) / 2;
        std::vector<Uint8> solid(w * h, 1);
        std::vector<int> todo;
        auto visit = [&](int x, int y)
        {
            if (x < 0 || y < 0 || x >= w || y >= h || !solid[y * w + x]) return;
            const Uint32 c = Row(title, y)[x];
            if (std::max(Chan(c, 16), std::max(Chan(c, 8), Chan(c, 0))) > 8) return;
            solid[y * w + x] = 0;
            todo.push_back(y * w + x);
        };
        for (int x = 0; x < w; ++x) { visit(x, 0); visit(x, h - 1); }
        for (int y = 0; y < h; ++y) { visit(0, y); visit(w - 1, y); }
        while (!todo.empty())
        {
            const int i = todo.back();
            todo.pop_back();
            const int x = i % w, y = i / w;
            visit(x - 1, y); visit(x + 1, y); visit(x, y - 1); visit(x, y + 1);
        }
        // How much of a (2 * radius + 1) square round x, y the map covers, 0..1
        std::vector<int> sum((w + 1) * (h + 1), 0);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                sum[(y + 1) * (w + 1) + x + 1] = solid[y * w + x] + sum[y * (w + 1) + x + 1] +
                                                 sum[(y + 1) * (w + 1) + x] - sum[y * (w + 1) + x];
        auto cover = [&](int x, int y, int radius)
        {
            const int xa = std::max(0, std::min(w, x - radius)), xb = std::max(0, std::min(w, x + radius + 1));
            const int ya = std::max(0, std::min(h, y - radius)), yb = std::max(0, std::min(h, y + radius + 1));
            const int side = 2 * radius + 1;
            return (sum[yb * (w + 1) + xb] - sum[ya * (w + 1) + xb] - sum[yb * (w + 1) + xa] +
                    sum[ya * (w + 1) + xa]) / (double)(side * side);
        };
        for (int y = 0; y < table->h; ++y)
        {
            Uint32* dst = Row(table, y);
            for (int x = 0; x < table->w; ++x)
            {
                const int tx = x - offX, ty = y - offY;
                const bool inside = tx >= 0 && ty >= 0 && tx < w && ty < h && solid[ty * w + tx];
                if (inside) { dst[x] = Row(title, ty)[tx] | 0xFF000000u; continue; }
                const double light = 1.0 - 0.65 * cover(tx - 4, ty - 5, 5);
                Uint32 made = 0xFF000000u;
                for (int sh = 0; sh < 24; sh += 8) made |= (Uint32)(Chan(dst[x], sh) * light + 0.5) << sh;
                dst[x] = made;
            }
        }
    }

    // A picture scaled once to its size on the screen: copied 1:1 afterwards, it
    // is never resampled differently from frame to frame.
    SDL_Texture* ScaledTexture(SDL_Renderer* r, SDL_Surface* picture, int w, int h)
    {
        SDL_Texture* small = SDL_CreateTextureFromSurface(r, picture);
        if (!small) return nullptr;
        SDL_SetTextureScaleMode(small, SDL_ScaleModeLinear);
        SDL_SetTextureBlendMode(small, SDL_BLENDMODE_NONE);
        SDL_Texture* scaled = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, w, h);
        if (scaled && SDL_SetRenderTarget(r, scaled) == 0)
        {
            SDL_RenderCopy(r, small, NULL, NULL);
            SDL_SetRenderTarget(r, NULL);
            SDL_SetTextureBlendMode(scaled, SDL_BLENDMODE_NONE);
        }
        else if (scaled)
        {
            SDL_DestroyTexture(scaled);
            scaled = nullptr;
        }
        SDL_DestroyTexture(small);
        return scaled;
    }

    std::vector<int> g_Channels;   // channels of the sounds started here

    // Plays a sound; returns its length in ms (0 if it does not play).
    Uint32 PlaySound(const char* path)
    {
        if (!g_pApp->GetAudio() || !g_pApp->GetAudio()->IsSoundActive() || !HasResource(path)) return 0;
        static std::vector<shared_ptr<Mix_Chunk>> s_Keep;   // chunks must outlive playback
        shared_ptr<Mix_Chunk> chunk = WavResourceLoader::LoadAndReturnSound(path);
        if (!chunk) return 0;
        s_Keep.push_back(chunk);
        int channel = Mix_PlayChannel(-1, chunk.get(), 0);
        if (channel == -1) return 0;
        g_Channels.push_back(channel);
        int freq = 0, channels = 0;
        Uint16 format = 0;
        if (!Mix_QuerySpec(&freq, &format, &channels) || freq <= 0 || channels <= 0) return 0;
        int bytesPerSample = SDL_AUDIO_BITSIZE(format) / 8;
        return (Uint32)(chunk->alen * 1000.0 / ((double)freq * channels * bytesPerSample));
    }

    double EaseOut(double t) { return 1.0 - (1.0 - t) * (1.0 - t); }
    double EaseIn(double t) { return t * t; }

    struct Roll
    {
        SDL_Texture* tex = nullptr;
        std::vector<Uint32> pixels;
        int h = kScreenH + 2 * kRollOverhang;
    };

    // Renders one roll: the paper texture wrapped around a cylinder, shaded by
    // the angle to the viewer; `turn` (in paper pixels) rotates it.
    void UpdateRoll(Roll& roll, SDL_Surface* paper, double turn)
    {
        const int w = kRollD;
        const double radius = kRollD / 2.0;
        const Uint32* src = (const Uint32*)paper->pixels;
        const int pw = paper->w, ph = paper->h, pitch = paper->pitch / 4;
        for (int x = 0; x < w; ++x)
        {
            double u = ((x + 0.5) / w) * 2.0 - 1.0;          // -1..1 across the roll
            double theta = std::asin(std::max(-1.0, std::min(1.0, u)));
            double light = 0.28 + 0.72 * std::cos(theta);     // darker towards the edges
            light *= 1.0 - 0.25 * std::max(0.0, u);           // light from the left
            int sx = (int)std::floor(theta * radius + turn);
            sx = ((sx % pw) + pw) % pw;
            for (int y = 0; y < roll.h; ++y)
            {
                int sy = y % ph;
                Uint32 c = src[sy * pitch + sx];
                int r = (int)(((c >> 16) & 0xFF) * light);
                int g = (int)(((c >> 8) & 0xFF) * light);
                int b = (int)((c & 0xFF) * light);
                roll.pixels[y * w + x] = 0xFF000000u | (r << 16) | (g << 8) | b;
            }
        }
        // rounded ends: darken the first/last rows
        for (int y = 0; y < 3; ++y)
        {
            for (int x = 0; x < w; ++x)
            {
                roll.pixels[y * w + x] = (roll.pixels[y * w + x] >> 1) & 0xFF7F7F7Fu;
                roll.pixels[(roll.h - 1 - y) * w + x] = (roll.pixels[(roll.h - 1 - y) * w + x] >> 1) & 0xFF7F7F7Fu;
            }
        }
        SDL_UpdateTexture(roll.tex, NULL, roll.pixels.data(), w * 4);
    }

    // Where the scroll is drawn, in pixels: as wide as the screen (the title
    // picture itself stays 4:3, in the middle).
    struct View
    {
        double scale;          // pixels per line of the 480
        SDL_Rect area;
        int rollW, overhang;

        static View Fit(const SDL_Rect& screen)
        {
            View v;
            v.scale = std::min(screen.w / (double)kScreenW, screen.h / (double)kScreenH);
            const int h = std::min(screen.h, (int)std::lround(kScreenH * v.scale));
            v.area = { screen.x, screen.y + (screen.h - h) / 2, screen.w, h };
            v.rollW = std::max(4, (int)std::lround(kRollD * v.scale));
            v.overhang = (int)std::lround(kRollOverhang * v.scale);
            return v;
        }
        // The picture's edges for an opening 0..1, symmetric round the middle
        int Left(double open) const { return area.x + (int)std::lround(area.w / 2 * (1.0 - open)); }
        int Right(double open) const { return 2 * area.x + area.w - Left(open); }
        // Paper that has come off each roll, in the 480 lines' pixels
        double Turn(double open) const { return (area.x + area.w / 2 - Left(open)) / scale; }
    };

    // Outside the opening: the table, or black without one
    void DrawOutside(SDL_Renderer* r, const View& v, SDL_Texture* table, int left, int right)
    {
        const SDL_Rect parts[2] = { { v.area.x, v.area.y, left - v.area.x, v.area.h },
                                    { right, v.area.y, v.area.x + v.area.w - right, v.area.h } };
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
        SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
        for (const SDL_Rect& dst : parts)
        {
            if (dst.w <= 0) continue;
            const SDL_Rect src = { dst.x - v.area.x, 0, dst.w, dst.h };
            if (table) SDL_RenderCopy(r, table, &src, &dst);
            else SDL_RenderFillRect(r, &dst);
        }
    }

    // Soft shadows next to each roll: on the open picture and on the table
    void DrawRollShadows(SDL_Renderer* r, const View& v, int left, int right, bool onTable)
    {
        const int width = std::max(1, (int)std::lround(10 * v.scale));
        // (gone with the rolls: no dark line left at the screen's edges)
        const double k0 = std::max(0.0, std::min(1.0, (left - v.area.x) / (double)v.rollW));
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
        for (int i = 0; i < width; ++i)
        {
            SDL_SetRenderDrawColor(r, 0, 0, 0, (Uint8)(90 * k0 * (width - i) / width));
            const int columns[4] = { left + i, right - 1 - i, left - v.rollW - 1 - i, right + v.rollW + i };
            for (int k = 0; k < (onTable ? 4 : 2); ++k)
            {
                if (k < 2 && i >= (right - left) / 2) continue;
                if (columns[k] < v.area.x || columns[k] >= v.area.x + v.area.w) continue;
                const SDL_Rect line = { columns[k], v.area.y, 1, v.area.h };
                SDL_RenderFillRect(r, &line);
            }
        }
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
    }

    // The rolls lie outside the open picture; closed, they meet in the middle.
    // They turn as paper comes off them (opposite directions).
    void DrawRolls(SDL_Renderer* r, const View& v, Roll& left, Roll& right, SDL_Surface* paper, double open)
    {
        const double turn = v.Turn(open);
        UpdateRoll(left, paper, turn);
        UpdateRoll(right, paper, -turn);
        const SDL_Rect l = { v.Left(open) - v.rollW, v.area.y - v.overhang, v.rollW, v.area.h + 2 * v.overhang };
        const SDL_Rect rr = { v.Right(open), l.y, l.w, l.h };
        // (their ends not over the black bars of a screen of another shape)
        SDL_RenderSetClipRect(r, &v.area);
        SDL_RenderCopy(r, left.tex, NULL, &l);
        SDL_RenderCopyEx(r, right.tex, NULL, &rr, 0.0, NULL, SDL_FLIP_HORIZONTAL);
        SDL_RenderSetClipRect(r, NULL);
    }

    void DrawFrame(SDL_Renderer* r, const View& v, SDL_Texture* title, SDL_Texture* table,
                   Roll& left, Roll& right, SDL_Surface* paper, double open)
    {
        SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
        SDL_RenderClear(r);
        const int x0 = v.Left(open), x1 = v.Right(open);
        DrawOutside(r, v, table, x0, x1);
        if (x1 > x0)
        {
            const SDL_Rect dst = { x0, v.area.y, x1 - x0, v.area.h };
            const SDL_Rect src = { x0 - v.area.x, 0, dst.w, dst.h };
            SDL_RenderCopy(r, title, &src, &dst);
        }
        DrawRollShadows(r, v, x0, x1, table != nullptr);
        DrawRolls(r, v, left, right, paper, open);
        CrtEffect::BeforePresent(r);
        SDL_RenderPresent(r);
    }
}

namespace TitleScroll
{
    namespace
    {
        bool g_MenuUnrollPending = false;
        Uint32 g_MenuUnrollElapsed = 0, g_MenuUnrollLastTick = 0;
        bool g_MenuUnrollActive = false;
        SDL_Surface* g_MenuPaper = nullptr;
        Roll g_MenuLeft, g_MenuRight;
        SDL_Renderer* g_MenuRollRenderer = nullptr;
        int g_MenuSoundFrames = -1;   // frames until the unroll sound (-1: played)
        // The table under the title map, kept until the menu has unrolled over it
        // (null when the menu opens after a level: that one has faded to black)
        SDL_Texture* g_Table = nullptr;
        SDL_Renderer* g_TableRenderer = nullptr;

        void FreeTable()
        {
            if (g_Table) SDL_DestroyTexture(g_Table);
            g_Table = nullptr;
            g_TableRenderer = nullptr;
        }

        void FreeMenuRolls()
        {
            if (g_MenuLeft.tex) SDL_DestroyTexture(g_MenuLeft.tex);
            if (g_MenuRight.tex) SDL_DestroyTexture(g_MenuRight.tex);
            g_MenuLeft.tex = g_MenuRight.tex = nullptr;
            g_MenuLeft.pixels.clear();
            g_MenuRight.pixels.clear();
            if (g_MenuPaper) SDL_FreeSurface(g_MenuPaper);
            g_MenuPaper = nullptr;
            g_MenuRollRenderer = nullptr;
            if (!g_MenuUnrollActive) FreeTable();
        }
    }

    void StartMenuUnroll()
    {
#if defined(RECLAW_LOWMEM)
        return;   // (too heavy for the PS2 / Dreamcast: 2 FPS, then out of memory)
#endif
        g_MenuUnrollPending = true;
    }

    void RenderMenuUnroll(SDL_Renderer* r)
    {
        if (!r) return;
        const Uint32 now = SDL_GetTicks();
        if (g_MenuUnrollPending)
        {
            g_MenuUnrollPending = false;
            if (!HasResource(kPaperPath)) { FreeTable(); return; }
            g_MenuUnrollActive = true;
            g_MenuUnrollElapsed = 0;
            g_MenuUnrollLastTick = now;
            // through the game's own sound system, a couple of frames in (the
            // menu has started by then: nothing stops the sound right away)
            g_MenuSoundFrames = 2;
        }
        if (!g_MenuUnrollActive) return;
        if (g_MenuSoundFrames >= 0 && g_MenuSoundFrames-- == 0)
        {
            SoundInfo soundInfo(SOUND_MENU_UNROLL);
            IEventMgr::Get()->VTriggerEvent(IEventDataPtr(new EventData_Request_Play_Sound(soundInfo)));
            STARTUP_TRACE("menu unroll: sound");
        }

        // At most 33 ms per frame, so a slow first frame does not skip it
        g_MenuUnrollElapsed += std::min<Uint32>(now - g_MenuUnrollLastTick, 33);
        g_MenuUnrollLastTick = now;
        const double t = std::min(1.0, g_MenuUnrollElapsed / (double)kUnrollMs);
        if (t >= 1.0)
        {
            g_MenuUnrollActive = false;
            FreeMenuRolls();
            return;
        }

        if (!g_MenuPaper || g_MenuRollRenderer != r)
        {
            FreeMenuRolls();
            g_MenuPaper = LoadPcxSurface(kPaperPath);
            if (!g_MenuPaper) { g_MenuUnrollActive = false; FreeTable(); return; }
            for (Roll* roll : { &g_MenuLeft, &g_MenuRight })
            {
                roll->pixels.resize(kRollD * roll->h);
                roll->tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, kRollD, roll->h);
                if (roll->tex) SDL_SetTextureScaleMode(roll->tex, SDL_ScaleModeLinear);
            }
            g_MenuRollRenderer = r;
        }
        if (!g_MenuLeft.tex || !g_MenuRight.tex) { g_MenuUnrollActive = false; FreeMenuRolls(); return; }

        // Over the menu just drawn: the table (or black) outside the open part,
        // the rolls at its edges, over the whole width of the screen
        float sx = 1.0f, sy = 1.0f;
        SDL_RenderGetScale(r, &sx, &sy);
        SDL_RenderSetScale(r, 1.0f, 1.0f);
        SDL_Rect oldVp;
        SDL_RenderGetViewport(r, &oldVp);
        SDL_RenderSetViewport(r, NULL);
        SDL_Rect screen = { 0, 0, 0, 0 };
        if (SDL_Texture* target = SDL_GetRenderTarget(r)) SDL_QueryTexture(target, NULL, NULL, &screen.w, &screen.h);
        else SDL_GetRendererOutputSize(r, &screen.w, &screen.h);
        const View v = View::Fit(screen);
        const double open = EaseOut(t);
        const int x0 = v.Left(open), x1 = v.Right(open);
        SDL_Texture* table = g_TableRenderer == r ? g_Table : nullptr;
        if (table)
        {
            // (made for the screen; the game's own picture in fullscreen has another size)
            int tw = 0, th = 0;
            SDL_QueryTexture(table, NULL, NULL, &tw, &th);
            if (tw != v.area.w || th != v.area.h)
            {
                const double kx = tw / (double)v.area.w;
                const SDL_Rect dl = { v.area.x, v.area.y, x0 - v.area.x, v.area.h };
                const SDL_Rect dr = { x1, v.area.y, v.area.x + v.area.w - x1, v.area.h };
                const SDL_Rect sl = { 0, 0, (int)std::lround(dl.w * kx), th };
                const SDL_Rect sr = { tw - (int)std::lround(dr.w * kx), 0, (int)std::lround(dr.w * kx), th };
                if (dl.w > 0 && sl.w > 0) SDL_RenderCopy(r, table, &sl, &dl);
                if (dr.w > 0 && sr.w > 0) SDL_RenderCopy(r, table, &sr, &dr);
            }
            else DrawOutside(r, v, table, x0, x1);
        }
        else DrawOutside(r, v, nullptr, x0, x1);
        DrawRollShadows(r, v, x0, x1, table != nullptr);
        DrawRolls(r, v, g_MenuLeft, g_MenuRight, g_MenuPaper, open);

        SDL_RenderSetViewport(r, &oldVp);
        SDL_RenderSetScale(r, sx, sy);
    }

    void Play(SDL_Renderer* r)
    {
#if defined(RECLAW_LOWMEM)
        // PS2, Dreamcast: no unrolling scroll before the menu (big pictures
        // copied and scaled every frame: 2 FPS, then out of memory)
        STARTUP_TRACE("title scroll: skipped on this console");
        return;
#endif
        if (!r || !HasResource(kTitlePath) || !HasResource(kPaperPath)) return;

        // placed in output pixels: no game render scale on top (Scale > 1)
        struct UnscaledRender
        {
            SDL_Renderer* r; float sx = 1.0f, sy = 1.0f;
            explicit UnscaledRender(SDL_Renderer* rr) : r(rr) { SDL_RenderGetScale(r, &sx, &sy); SDL_RenderSetScale(r, 1.0f, 1.0f); }
            ~UnscaledRender() { SDL_RenderSetScale(r, sx, sy); }
        } unscaled(r);

        STARTUP_TRACE("title scroll: begin");
        SDL_Surface* title = LoadPcxSurface(kTitlePath);
        STARTUP_TRACE("title scroll: title picture");
        SDL_Surface* paper = LoadPcxSurface(kPaperPath);
        STARTUP_TRACE("title scroll: paper");
        if (!title || !paper || paper->w <= 0 || paper->h <= 0)
        {
            if (title) SDL_FreeSurface(title);
            if (paper) SDL_FreeSurface(paper);
            return;
        }

        SDL_Texture* pPrevTarget = SDL_GetRenderTarget(r);
        SDL_SetRenderTarget(r, NULL);

        Roll left, right;
        for (Roll* roll : { &left, &right })
        {
            roll->pixels.resize(kRollD * roll->h);
            roll->tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, kRollD, roll->h);
            if (roll->tex) SDL_SetTextureScaleMode(roll->tex, SDL_ScaleModeLinear);
        }
        STARTUP_TRACE("title scroll: roll textures");

        // The whole screen; with the game's own picture (PC fullscreen) the part
        // of it that this picture, and so the menu, will take.
        SDL_Rect screen = { 0, 0, 0, 0 };
        SDL_GetRendererOutputSize(r, &screen.w, &screen.h);
        int gameW = 0, gameH = 0;
        if (pPrevTarget && SDL_QueryTexture(pPrevTarget, NULL, NULL, &gameW, &gameH) == 0 && gameW > 0 && gameH > 0)
        {
            const double fit = std::min(screen.w / (double)gameW, screen.h / (double)gameH);
            const int w = (int)(gameW * fit + 0.5), h = (int)(gameH * fit + 0.5);
            screen = { (screen.w - w) / 2, (screen.h - h) / 2, w, h };
        }
        const View v = View::Fit(screen);

        // The map's texture over the whole width, and the same with the title map on it
        FreeTable();
        SDL_Texture* scaledTitle = nullptr;
        const int wide = std::max(1, (int)std::lround(v.area.w / v.scale));
        if (SDL_Surface* picture = MakeTable(paper, wide))
        {
            g_Table = ScaledTexture(r, picture, v.area.w, v.area.h);
            g_TableRenderer = r;
            LayTitle(picture, title);
            scaledTitle = ScaledTexture(r, picture, v.area.w, v.area.h);
            SDL_FreeSurface(picture);
        }
        SDL_FreeSurface(title);
        STARTUP_TRACE("title scroll: scaled title");
        if (!scaledTitle)
        {
            if (left.tex) SDL_DestroyTexture(left.tex);
            if (right.tex) SDL_DestroyTexture(right.tex);
            FreeTable();
            SDL_SetRenderTarget(r, pPrevTarget);
            SDL_FreeSurface(paper);
            return;
        }

        enum Phase { Unroll, Hold, RollUp, Done } phase = Unroll;
        Uint32 phaseStart = SDL_GetTicks();
        double open = 0;   // 0 closed .. 1 the whole width
        Uint32 holdMs = kHoldMs;
        STARTUP_TRACE("title scroll: unroll sound");
        PlaySound(kUnrollSound);
        STARTUP_TRACE("title scroll: unroll sound started");
        int traceFrames = 0;

        while (phase != Done && left.tex && right.tex)
        {
            if (!BlockingInput::AppAlive()) break;
            int input = MoviePlayer::PollSkipInput();
            if (input == 2) break;
            Uint32 now = SDL_GetTicks();
            double t;
            switch (phase)
            {
                case Unroll:
                    t = std::min(1.0, (now - phaseStart) / (double)kUnrollMs);
                    open = EaseOut(t);
                    if (t >= 1.0 || input == 1)
                    {
                        open = 1.0;
                        phase = (input == 1) ? RollUp : Hold;
                        phaseStart = now;
                        if (phase == Hold)
                        {
                            // Stay open for the title melody, roll up as it ends.
                            STARTUP_TRACE("title scroll: melody");
                            Uint32 melodyMs = PlaySound(kTitleSound);
                            STARTUP_TRACE("title scroll: melody started");
                            if (melodyMs > 0)
                                holdMs = std::max(kMinHoldMs, melodyMs > kRollUpBeforeEndMs ? melodyMs - kRollUpBeforeEndMs : 0);
                        }
                        else
                        {
                            PlaySound(kRollUpSound);
                        }
                    }
                    break;
                case Hold:
                    if (now - phaseStart >= holdMs || input == 1)
                    {
                        phase = RollUp;
                        phaseStart = now;
                        PlaySound(kRollUpSound);
                    }
                    break;
                case RollUp:
                    t = std::min(1.0, (now - phaseStart) / (double)kRollUpMs);
                    open = 1.0 - EaseIn(t);
                    if (t >= 1.0) phase = Done;
                    break;
                default:
                    break;
            }
            Uint32 frameStart = SDL_GetTicks();
            if (traceFrames < 2) STARTUP_TRACE("title scroll: drawing a frame, open " + std::to_string((int)(100 * open)) + " %");
            DrawFrame(r, v, scaledTitle, g_Table, left, right, paper, open);
            if (traceFrames < 2) { ++traceFrames; STARTUP_TRACE("title scroll: frame drawn"); }
            Uint32 spent = SDL_GetTicks() - frameStart;
#if defined(RECLAW_GPU)
            // (the 3DS's GPU drawing waits for the screen's refresh itself)
            if (!ReclawGpu_Active() && spent < 15) SDL_Delay(15 - spent);
#else
            if (spent < 15) SDL_Delay(15 - spent);   // ~60 fps without vsync
#endif
        }

        // The melody ends with the scroll (also when it was skipped).
        for (int channel : g_Channels) Mix_FadeOutChannel(channel, 200);
        g_Channels.clear();

        // (the last frame stays on the screen, the closed rolls on the table: the
        // menu starts to unroll from just that)
        if (!g_Table)
        {
            SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
            SDL_RenderClear(r);
            CrtEffect::BeforePresent(r);
            SDL_RenderPresent(r);
        }
        SDL_DestroyTexture(scaledTitle);
        if (left.tex) SDL_DestroyTexture(left.tex);
        if (right.tex) SDL_DestroyTexture(right.tex);
        SDL_FreeSurface(paper);
        SDL_SetRenderTarget(r, pPrevTarget);
        MoviePlayer::FlushSkipInput();
        STARTUP_TRACE("title scroll: done");

        // As in the original, the main menu then unrolls the same way
        StartMenuUnroll();
    }
}

#else

namespace TitleScroll
{
    void Play(SDL_Renderer*) { }
    void StartMenuUnroll() { }
    void RenderMenuUnroll(SDL_Renderer*) { }
}

#endif
