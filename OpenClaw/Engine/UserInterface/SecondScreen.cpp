#include "SecondScreen.h"

#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>
#include <SDL2/SDL_ttf.h>

#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include "../GameApp/BaseGameApp.h"
#include "../GameApp/BaseGameLogic.h"
#include "../Actor/Actor.h"
#include "../Actor/Components/ControllerComponents/AmmoComponent.h"
#include "../Actor/Components/ControllerComponents/HealthComponent.h"
#include "../Actor/Components/ControllerComponents/LifeComponent.h"
#include "../Actor/Components/ControllerComponents/PowerupComponent.h"
#include "../Actor/Components/ControllerComponents/ScoreComponent.h"
#include "../Platform/Platform.h"
#include "../Platform/Input/PadMouse.h"
#include "../Resource/ResourceCache.h"
#include "../Race/Race.h"
#include "Lang.h"
#include "../Graphics2D/Image.h"
#include "../Resource/ResourceMgr.h"
#include "Minimap.h"

#if defined(__WIIU__)
extern "C" void ReclawWiiU_ShowOnGamepad(SDL_Window* window, int on);   // platform/wiiu/gamepad_window.c
#endif

namespace
{
    SDL_Window* g_pWindow = nullptr;
    SDL_Renderer* g_pRenderer = nullptr;
    SDL_Texture* g_pBackground = nullptr;
    TTF_Font* g_pFontBig = nullptr;
    TTF_Font* g_pFontSmall = nullptr;
    int g_FontGeneration = 0;   // (ReloadFonts: the kept picture of the panel made again)
    int g_Width = 0, g_Height = 0;
    std::string g_LastState;
    Uint32 g_LastDraw = 0;

    // The menu shown on this screen (3DS): a copy of the top screen's picture
    SDL_Texture* g_pMirror = nullptr;
    int g_MirrorW = 0, g_MirrorH = 0;
    SDL_Rect g_MirrorRect = { 0, 0, 0, 0 };   // where it is drawn here
    SDL_Rect g_MirrorSrc = { 0, 0, 0, 0 };    // the part of the top screen shown
    bool g_MirrorShown = false;

    bool InMenu()
    {
        if (!g_pApp || !g_pApp->GetGameLogic()) return false;
        return g_pApp->GetGameLogic()->GetGameState() == GameState_Menu || g_pApp->IsMenuActive();
    }

    bool InScoreScreen()
    {
        return g_pApp && g_pApp->GetGameLogic() && g_pApp->GetGameLogic()->GetGameState() == GameState_ScoreScreen;
    }

#if defined(__WIIU__)
    int g_Redraws = 0;   // the status drawn again a few times (the GamePad has two buffers)

    // The game's picture on the GamePad too, instead of the status screen
    void GameOnGamepad(bool on)
    {
        if (on == g_MirrorShown || !g_pApp || !g_pApp->GetWindow()) return;
        ReclawWiiU_ShowOnGamepad(g_pApp->GetWindow(), on ? 1 : 0);
        g_MirrorShown = on;
        g_LastState.clear();
        g_Redraws = on ? 0 : 2;
    }
#endif

    const SDL_Color kGold = { 246, 205, 86, 255 };
    const SDL_Color kCream = { 250, 236, 200, 255 };
    const SDL_Color kDim = { 190, 170, 130, 255 };
    const SDL_Color kEdge = { 30, 15, 2, 255 };

    // The main menu's background (the map) from the game data, as a texture
    // of this screen's renderer.
    void LoadBackground()
    {
        if (g_pBackground || !g_pApp || !g_pApp->GetResourceCache()) return;
        Resource resource("/STATES/MENU/SCREENS/MENU.PCX");
        shared_ptr<ResourceHandle> handle = g_pApp->GetResourceCache()->GetHandle(&resource);
        if (!handle || !handle->GetDataBuffer()) return;
        SDL_RWops* rw = SDL_RWFromConstMem(handle->GetDataBuffer(), (int)handle->GetSize());
        SDL_Surface* loaded = rw ? IMG_LoadPCX_RW(rw) : nullptr;
        if (rw) SDL_RWclose(rw);
        if (!loaded) return;
        SDL_Surface* surface = SDL_ConvertSurfaceFormat(loaded, SDL_PIXELFORMAT_ARGB8888, 0);
        SDL_FreeSurface(loaded);
        if (!surface) return;
        g_pBackground = SDL_CreateTextureFromSurface(g_pRenderer, surface);
        SDL_FreeSurface(surface);
    }


    // The game's own HUD pictures (from CLAW.REZ), as textures of this screen's
    // renderer, in the current level's palette. Cleared when the level changes.
    std::map<std::string, shared_ptr<Image>> g_HudImages;
    // The parchment bar of a HUD picture (the icon sits over its right end):
    // its columns and rows, measured on the picture's pixels.
    struct Bar { int x0 = -1, x1 = -1, y0 = 0, y1 = 0; };
    std::map<const Image*, Bar> g_Bars;
    // The rows of a picture that are not transparent (digits sit in a
    // bigger picture: centring the picture put them off the bar).
    struct Rows { int y0 = 0, y1 = 0; };
    std::map<const Image*, Rows> g_Rows;
    int g_HudLevel = -1;

    Bar MeasureBar(const WapPid* pid)
    {
        Bar best;
        if (!pid || pid->width < 8 || pid->height < 4) return best;
        auto pale = [&](int x, int y) {
            const WAP_ColorRGBA& c = pid->colors[y * pid->width + x];
            int mx = std::max(c.r, std::max(c.g, c.b)), mn = std::min(c.r, std::min(c.g, c.b));
            return c.a > 128 && (c.r + c.g + c.b) / 3 > 150 && mx - mn < 120;
        };
        // the longest light run starting in the left half, on any row
        int bestLen = 0, bestY = 0;
        std::vector<int> rowEnd(pid->height, -1), rowStart(pid->height, -1);
        for (int y = 0; y < pid->height; ++y)
        {
            int x = 0;
            while (x < pid->width / 2 && !pale(x, y)) ++x;
            if (x >= pid->width / 2) continue;
            int start = x;
            while (x < pid->width && pale(x, y)) ++x;
            rowStart[y] = start; rowEnd[y] = x;
            if (x - start > bestLen) { bestLen = x - start; best.x0 = start; best.x1 = x; bestY = y; }
        }
        if (bestLen < pid->width / 4) return Bar();
        // The bar's height: only its light top edge is pale (the weapon bars
        // are shaded), so measure the solid part around that row in the
        // bar's columns, the median over them.
        std::vector<int> tops, bottoms;
        for (int x = best.x0 + 1; x < best.x1 - 1; ++x)
        {
            auto solid = [&](int y) { return pid->colors[y * pid->width + x].a > 128; };
            if (!solid(bestY)) continue;
            int y0 = bestY, y1 = bestY + 1;
            while (y0 > 0 && solid(y0 - 1)) --y0;
            while (y1 < pid->height && solid(y1)) ++y1;
            tops.push_back(y0);
            bottoms.push_back(y1);
        }
        if (tops.empty()) { best.y0 = bestY; best.y1 = bestY + 1; }
        else
        {
            std::sort(tops.begin(), tops.end());
            std::sort(bottoms.begin(), bottoms.end());
            best.y0 = tops[tops.size() / 2];
            best.y1 = bottoms[bottoms.size() / 2];
        }
        LOG_WARNING("HUD bar " + ToStr(pid->width) + "x" + ToStr(pid->height) + ": x " + ToStr(best.x0) + "-" + ToStr(best.x1) +
            ", y " + ToStr(best.y0) + "-" + ToStr(best.y1));
        return best;
    }

    shared_ptr<Image> HudImage(const std::string& path)
    {
        auto it = g_HudImages.find(path);
        if (it != g_HudImages.end()) return it->second;
        shared_ptr<Image> img;
        if (g_pApp && g_pApp->GetResourceCache())
        {
            Resource resource(path.c_str());
            shared_ptr<ResourceHandle> h = g_pApp->GetResourceCache()->GetHandle(&resource);
            if (h && h->GetDataBuffer())
            {
                std::vector<char> data(h->GetDataBuffer(), h->GetDataBuffer() + h->GetSize());
                if (WapPid* pid = WAP_PidLoadFromData(data.data(), data.size(), g_pApp->GetCurrentPalette()))
                {
                    img.reset(Image::CreateImage(pid, g_pRenderer));
                    if (img)
                    {
                        g_Bars[img.get()] = MeasureBar(pid);
                        Rows r; r.y0 = pid->height; r.y1 = 0;
                        for (int y = 0; y < (int)pid->height; ++y)
                            for (int x = 0; x < (int)pid->width; ++x)
                                if (pid->colors[y * pid->width + x].a > 128) { r.y0 = std::min(r.y0, y); r.y1 = std::max(r.y1, y + 1); break; }
                        if (r.y1 <= r.y0) { r.y0 = 0; r.y1 = pid->height; }
                        g_Rows[img.get()] = r;
                    }
                    WAP_PidDestroy(pid);
                }
            }
        }
        g_HudImages[path] = img;
        return img;
    }

    // First picture of an animated HUD element (chest, heart, weapons...).
    shared_ptr<Image> HudIcon(const std::string& folder)
    {
        auto it = g_HudImages.find(folder);
        if (it != g_HudImages.end()) return it->second;
        shared_ptr<Image> img;
        if (g_pApp && g_pApp->GetResourceCache())
        {
            std::vector<std::string> files = g_pApp->GetResourceCache()->Match(folder + "*");
            std::sort(files.begin(), files.end());
            if (!files.empty()) img = HudImage(files.front());
        }
        g_HudImages[folder] = img;
        return img;
    }

    // Draws a picture scaled, centred vertically on cy; returns its width.
    int Draw(const shared_ptr<Image>& img, int x, int cy, double scale, Uint8 alpha = 255)
    {
        if (!img || !img->GetTexture()) return 0;
        SDL_Rect dst = { x, cy - (int)(img->GetHeight() * scale) / 2,
                         (int)(img->GetWidth() * scale), (int)(img->GetHeight() * scale) };
        SDL_SetTextureAlphaMod(img->GetTexture(), alpha);
        SDL_RenderCopy(g_pRenderer, img->GetTexture(), NULL, &dst);
        SDL_SetTextureAlphaMod(img->GetTexture(), 255);
        return dst.w;
    }

    // A number in the HUD's digit pictures ("scorenumbers", "healthnumbers",
    // "smallnumbers"), with leading zeros to `digits`; returns the width.
    int Digits(const char* set, int value, int digits, int x, int cy, double scale, Uint8 alpha = 255)
    {
        std::string s = std::to_string(std::max(0, value));
        while ((int)s.size() < digits) s = "0" + s;
        int w = 0;
        for (char c : s)
        {
            shared_ptr<Image> d = HudImage(std::string("/game/images/interface/") + set + "/00" + c + ".pid");
            if (!d) continue;
            // the visible rows centred on cy (not the whole picture)
            int shift = 0;
            auto it = g_Rows.find(d.get());
            if (it != g_Rows.end())
                shift = (int)((d->GetHeight() / 2.0 - (it->second.y0 + it->second.y1) / 2.0) * scale);
            w += Draw(d, x + w, cy + shift, scale, alpha);
        }
        return w;
    }

    void Text(TTF_Font* font, const std::string& s, int x, int y, SDL_Color color, int align = -1)
    {
        if (!font || s.empty()) return;
        int outline = std::max(1, TTF_FontHeight(font) / 14);
        TTF_SetFontOutline(font, outline);
        SDL_Surface* back = TTF_RenderUTF8_Blended(font, s.c_str(), kEdge);
        TTF_SetFontOutline(font, 0);
        SDL_Surface* front = TTF_RenderUTF8_Blended(font, s.c_str(), color);
        if (back && front)
        {
            SDL_Rect inner = { outline, outline, front->w, front->h };
            SDL_SetSurfaceBlendMode(front, SDL_BLENDMODE_BLEND);
            SDL_BlitSurface(front, NULL, back, &inner);
            SDL_Texture* tex = SDL_CreateTextureFromSurface(g_pRenderer, back);
            SDL_Rect dst = { x, y, back->w, back->h };
            if (align == 0) dst.x -= back->w / 2;
            else if (align > 0) dst.x -= back->w;
            SDL_RenderCopy(g_pRenderer, tex, NULL, &dst);
            SDL_DestroyTexture(tex);
        }
        if (back) SDL_FreeSurface(back);
        if (front) SDL_FreeSurface(front);
    }

    // The level's name as on its loading screen.
    std::string LevelTitle(LevelData& level)
    {
        static const char* kNames[] = { "La Roca", "Battlements", "Thief's Forest", "Dark Woods", "Town",
                                         "Puerto De Lobo", "Docks", "Shipyards", "Pirate's Cove", "Cliffs",
                                         "Caverns", "Undersea Caves", "Tiger Island", "Temple" };
        int n = (int)level.GetLevelNumber();
        if (!level.IsCustomLevel() && n >= 1 && n <= 14) return kNames[n - 1];
        std::string name = level.GetLevelName();
        return name.empty() || name == "Unknown" ? std::string(Lang::Tr("Poziom ", "Level ")) + ToStr(n) : name;
    }

    template <class T>
    shared_ptr<T> Component(const StrongActorPtr& actor, const char* name)
    {
        return actor ? MakeStrongPtr(actor->GetComponent<T>(name)) : nullptr;
    }


    // What the bottom screen shows while playing.
    struct HudJob
    {
        bool inGame = false;
        std::string level, health, lives, score, ammo[3], powerup, race;
        int activeAmmo = -1;
    };

    // The status screen (the HUD while playing, the map picture otherwise).
    void DrawScreen(const HudJob& j)
    {
        const bool inGame = j.inGame;
        const std::string &level = j.level, &health = j.health, &lives = j.lives, &score = j.score,
                          &powerup = j.powerup, &race = j.race;
        const std::string* ammo = j.ammo;
        const int activeAmmo = j.activeAmmo;
        // (how long a redraw takes: reclaw.log every 10 s while playing)
        struct DrawTimer
        {
            Uint64 t0 = SDL_GetPerformanceCounter();
            ~DrawTimer()
            {
                static int s_Count = 0;
                static double s_Max = 0, s_Sum = 0;
                static Uint32 s_Last = SDL_GetTicks();
                const double ms = (SDL_GetPerformanceCounter() - t0) * 1000.0 / SDL_GetPerformanceFrequency();
                ++s_Count; s_Sum += ms; s_Max = std::max(s_Max, ms);
                if (SDL_GetTicks() - s_Last >= 10000)
                {
                    SDL_Log("bottom screen: %d redraws in 10 s, %.1f ms avg, %.1f ms max", s_Count, s_Sum / s_Count, s_Max);
                    s_Count = 0; s_Sum = s_Max = 0; s_Last = SDL_GetTicks();
                }
            }
        } drawTimer;

        auto backdrop = [&]() {
            SDL_SetRenderDrawColor(g_pRenderer, 0, 0, 0, 255);
            SDL_RenderClear(g_pRenderer);
            if (g_pBackground)
            {
                // The map fills the screen, cropped to its aspect ratio.
                int tw = 0, th = 0;
                SDL_QueryTexture(g_pBackground, NULL, NULL, &tw, &th);
                double scale = std::max(g_Width / (double)tw, g_Height / (double)th);
                SDL_Rect dst = { (int)(g_Width - tw * scale) / 2, (int)(g_Height - th * scale) / 2,
                                 (int)(tw * scale), (int)(th * scale) };
                SDL_RenderCopy(g_pRenderer, g_pBackground, NULL, &dst);
            }
        };
        if (!inGame) backdrop();

        if (inGame)
        {
            // The game's HUD, moved here from the top screen (3DS): the same
            // pictures as in the level, at their own size, in tidy rows on a
            // dark panel (the menu picture's plates would show through).

            const bool big = g_Width >= 640;               // Wii U GamePad
            const double k = big ? 2.0 : 1.0;              // pictures
            const double kNum = big ? 2.4 : 1.2;           // small numbers
            const int pad = big ? 24 : 8;

            SDL_Rect panel = { pad, pad, g_Width - 2 * pad, g_Height - 2 * pad };

            auto imgW = [](const shared_ptr<Image>& img, double s) { return img ? (int)(img->GetWidth() * s) : 0; };
            auto digitsW = [&](const char* set, int digits, double s) {
                shared_ptr<Image> d = HudImage(std::string("/game/images/interface/") + set + "/000.pid");
                return d ? (int)(d->GetWidth() * s) * digits : 0;
            };
            auto line = [&](int y) {
                SDL_SetRenderDrawColor(g_pRenderer, kGold.r, kGold.g, kGold.b, 70);
                SDL_RenderDrawLine(g_pRenderer, panel.x + pad, y, panel.x + panel.w - pad, y);
            };

            // rows: title | score | health, lives | weapons | stopwatch / race
            const int top = panel.y, h = panel.h;
            const int yTitle = top + h * 10 / 100, yScore = top + h * 29 / 100, yHealth = top + h * 50 / 100,
                      yWeapons = top + h * 71 / 100, yExtra = top + h * 90 / 100;

            // The parts that stay (the map, the dark panel, the level's name,
            // the lines) drawn once into a picture of their own: drawing them
            // every time the score changed (the scaled map, the blended panel,
            // the name's letters) took tens of ms on the 3DS's CPU, a stutter
            // at every coin picked up or enemy killed. Now one plain copy.
            {
                static SDL_Texture* s_pBase = nullptr;
                static std::string s_BaseKey;
                const std::string baseKey = level + (g_pBackground ? "|b" : "|") + std::to_string(g_FontGeneration);
                auto drawBase = [&]() {
                    backdrop();
                    SDL_SetRenderDrawBlendMode(g_pRenderer, SDL_BLENDMODE_BLEND);
                    SDL_SetRenderDrawColor(g_pRenderer, 8, 4, 0, 205);
                    SDL_RenderFillRect(g_pRenderer, &panel);
                    SDL_SetRenderDrawColor(g_pRenderer, kGold.r, kGold.g, kGold.b, 150);
                    SDL_RenderDrawRect(g_pRenderer, &panel);
                    Text(g_pFontBig, level, g_Width / 2, yTitle - TTF_FontHeight(g_pFontBig) / 2, kGold, 0);
                    line(top + h * 19 / 100);
                    line(top + h * 39 / 100);
                    line(top + h * 61 / 100);
                };
                if (!s_pBase)
                {
                    s_pBase = SDL_CreateTexture(g_pRenderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, g_Width, g_Height);
                    if (s_pBase) SDL_SetTextureBlendMode(s_pBase, SDL_BLENDMODE_NONE);
                    s_BaseKey = "\x01";
                }
                if (s_pBase && s_BaseKey != baseKey && SDL_SetRenderTarget(g_pRenderer, s_pBase) == 0)
                {
                    drawBase();
                    SDL_SetRenderTarget(g_pRenderer, NULL);
                    s_BaseKey = baseKey;
                }
                if (s_pBase && s_BaseKey == baseKey) SDL_RenderCopy(g_pRenderer, s_pBase, NULL, NULL);
                else drawBase();
                SDL_SetRenderDrawBlendMode(g_pRenderer, SDL_BLENDMODE_BLEND);
            }

            // treasure: chest + score, centred
            shared_ptr<Image> chest = HudIcon("/game/images/interface/treasurechest/");
            int scoreDigits = 8, gap = big ? 10 : 5;
            int rowW = imgW(chest, k) + gap + digitsW("scorenumbers", scoreDigits, k);
            int x = (g_Width - rowW) / 2;
            x += Draw(chest, x, yScore, k) + gap;
            Digits("scorenumbers", atoi(score.c_str()), scoreDigits, x, yScore, k);

            // A HUD picture with its number on the bar, left of the icon
            // (centred on cx); returns nothing.
            // (free: the part of the bar the number is centred in; the lives
            // bar has an "x" printed at its right end)
            auto barred = [&](const shared_ptr<Image>& img, const char* set, int value, int digits,
                              double ks, int cx, int cy, Uint8 alpha, double free = 1.0) {
                int w = imgW(img, k);
                int x0 = cx - w / 2;
                int dw = digitsW(set, digits, ks);
                Bar bar;
                if (img) { auto it = g_Bars.find(img.get()); if (it != g_Bars.end()) bar = it->second; }
                if (bar.x1 < 0)
                {
                    // no bar: the number just left of the picture
                    x0 = cx - (w + gap + dw) / 2;
                    Digits(set, value, digits, x0, cy, ks, alpha);
                    Draw(img, x0 + dw + gap, cy, k, alpha);
                    return;
                }
                Draw(img, x0, cy, k, alpha);
                // small numbers as tall as most of the bar
                if (ks != k)
                {
                    shared_ptr<Image> d0 = HudImage(std::string("/game/images/interface/") + set + "/000.pid");
                    auto it = d0 ? g_Rows.find(d0.get()) : g_Rows.end();
                    if (it != g_Rows.end() && it->second.y1 > it->second.y0)
                    {
                        double want = (bar.y1 - bar.y0) * k * 0.8 / (it->second.y1 - it->second.y0);
                        ks = std::max(k, std::min(k * 2.5, want));
                        dw = digitsW(set, digits, ks);
                    }
                }
                // on the parchment: centred on the bar's free part (up to the icon)
                int top = cy - (int)(img->GetHeight() * k) / 2;
                int bx0 = x0 + (int)(bar.x0 * k), bx1 = x0 + (int)((bar.x0 + (bar.x1 - bar.x0) * free) * k);
                int by = top + (int)((bar.y0 + bar.y1) * k / 2);
                Digits(set, value, digits, bx0 + std::max(0, (bx1 - bx0 - dw) / 2), by, ks, alpha);
            };

            // health on the left half, lives on the right half
            barred(HudIcon("/game/images/interface/healthheart/"), "healthnumbers", atoi(health.c_str()), 3, k,
                   panel.x + panel.w / 4, yHealth, 255);
            barred(HudIcon("/game/images/interface/liveshead/"), "smallnumbers", atoi(lives.c_str()), 1, kNum,
                   panel.x + panel.w * 3 / 4, yHealth, 255, 0.4);

            // the three weapons in equal columns; the selected one framed
            const char* weapons[3] = { "pistol", "magic", "dynamite" };
            const int colW = (panel.w - 2 * pad) / 3;
            for (int i = 0; i < 3; ++i)
            {
                shared_ptr<Image> icon = HudIcon(std::string("/game/images/interface/weapons/") + weapons[i] + "/");
                Uint8 a = (i == activeAmmo) ? 255 : 120;
                int cx = panel.x + pad + colW * i;
                if (i == activeAmmo)
                {
                    int bh = std::max(icon ? (int)(icon->GetHeight() * k) : 0, (int)(h * 0.16)) + 4;
                    SDL_Rect sel = { cx + 2, yWeapons - bh / 2, colW - 4, bh };
                    SDL_SetRenderDrawColor(g_pRenderer, kGold.r, kGold.g, kGold.b, 60);
                    SDL_RenderFillRect(g_pRenderer, &sel);
                    SDL_SetRenderDrawColor(g_pRenderer, kGold.r, kGold.g, kGold.b, 200);
                    SDL_RenderDrawRect(g_pRenderer, &sel);
                }
                barred(icon, "smallnumbers", atoi(ammo[i].c_str()), 2, kNum, cx + colW / 2, yWeapons, a, i == 0 ? 0.55 : 0.75);
            }

            // power-up time left, or the race
            if (!powerup.empty())
            {
                shared_ptr<Image> watch = HudIcon("/game/images/interface/stopwatch/");
                rowW = imgW(watch, k) + gap + digitsW("scorenumbers", 3, k);
                x = (g_Width - rowW) / 2;
                x += Draw(watch, x, yExtra, k) + gap;
                Digits("scorenumbers", atoi(powerup.c_str()), 3, x, yExtra, k);
            }
            else if (!race.empty())
            {
                Text(g_pFontSmall, race, g_Width / 2, yExtra - TTF_FontHeight(g_pFontSmall) / 2, kGold, 0);
            }
        }
        SDL_RenderPresent(g_pRenderer);
    }

    // Every picture DrawScreen uses, loaded now (main thread).
    void PreloadHudImages()
    {
        static int s_Done = -2;
        if (s_Done == g_HudLevel) return;
        s_Done = g_HudLevel;
        const char* icons[] = { "treasurechest", "healthheart", "liveshead", "weapons/pistol", "weapons/magic",
                                "weapons/dynamite", "stopwatch" };
        for (const char* icon : icons) HudIcon(std::string("/game/images/interface/") + icon + "/");
        const char* sets[] = { "scorenumbers", "healthnumbers", "smallnumbers" };
        for (const char* set : sets)
            for (char c = '0'; c <= '9'; ++c)
                HudImage(std::string("/game/images/interface/") + set + "/00" + c + ".pid");
    }

    // The drawing thread (3DS: low priority on the game's core, so it runs
    // while the game waits for the screen's refresh).
    SDL_mutex* g_pDrawLock = nullptr;     // held while drawing on g_pRenderer
    SDL_mutex* g_pJobLock = nullptr;
    SDL_sem* g_pJobSem = nullptr;
    HudJob g_Job;
    bool g_ThreadStarted = false;

    int HudThread(void*)
    {
        SDL_SetThreadPriority(SDL_THREAD_PRIORITY_LOW);
        for (;;)
        {
            SDL_SemWait(g_pJobSem);
            HudJob job;
            SDL_LockMutex(g_pJobLock);
            job = g_Job;
            SDL_UnlockMutex(g_pJobLock);
            SDL_LockMutex(g_pDrawLock);
            if (g_pRenderer) DrawScreen(job);
            SDL_UnlockMutex(g_pDrawLock);
        }
        return 0;
    }

    void SubmitHud(const HudJob& job)
    {
#if defined(__3DS__)
        if (!g_ThreadStarted)
        {
            g_ThreadStarted = true;
            g_pJobLock = SDL_CreateMutex();
            g_pJobSem = SDL_CreateSemaphore(0);
            SDL_Thread* t = (g_pDrawLock && g_pJobLock && g_pJobSem) ? SDL_CreateThread(HudThread, "hud", nullptr) : nullptr;
            if (t) SDL_DetachThread(t);
            else { SDL_DestroySemaphore(g_pJobSem); g_pJobSem = nullptr; }
        }
        if (g_pJobSem)
        {
            SDL_LockMutex(g_pJobLock);
            g_Job = job;
            SDL_UnlockMutex(g_pJobLock);
            if (SDL_SemValue(g_pJobSem) == 0) SDL_SemPost(g_pJobSem);
            return;
        }
#endif
        DrawScreen(job);
    }

    // Main thread: drawing on g_pRenderer waits for the drawing thread.
    struct DrawGuard
    {
        bool ok = true;
        DrawGuard() { if (g_pDrawLock) ok = SDL_TryLockMutex(g_pDrawLock) == 0; }
        ~DrawGuard() { if (g_pDrawLock && ok) SDL_UnlockMutex(g_pDrawLock); }
    };

}

namespace SecondScreen
{
    void Init()
    {
        if (!Platform::HasSecondScreen() || g_pWindow) return;
#if defined(__3DS__)
        g_Width = 320; g_Height = 240;
        g_pWindow = SDL_CreateWindow("ReClaw", SDL_WINDOWPOS_UNDEFINED_DISPLAY(1),
                                     SDL_WINDOWPOS_UNDEFINED_DISPLAY(1), g_Width, g_Height, SDL_WINDOW_SHOWN);
#elif defined(__WIIU__)
        g_Width = 854; g_Height = 480;
        g_pWindow = SDL_CreateWindow("ReClaw", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
                                     g_Width, g_Height, SDL_WINDOW_SHOWN | SDL_WINDOW_WIIU_GAMEPAD_ONLY);
#endif
        if (!g_pWindow)
        {
            LOG_WARNING(std::string("Second screen: no window: ") + SDL_GetError());
            return;
        }
        g_pRenderer = SDL_CreateRenderer(g_pWindow, -1, 0);
        if (!g_pRenderer)
        {
            LOG_WARNING(std::string("Second screen: no renderer: ") + SDL_GetError());
            SDL_DestroyWindow(g_pWindow);
            g_pWindow = nullptr;
            return;
        }
        if (!TTF_WasInit()) TTF_Init();
        std::string font = Lang::TextFont();
        g_pFontBig = TTF_OpenFont(font.c_str(), g_Height / 12);
        g_pFontSmall = TTF_OpenFont(font.c_str(), g_Height / 18);
        LOG("Second screen ready: " + ToStr(g_Width) + "x" + ToStr(g_Height));
    }

    void Shutdown()
    {
        if (g_pDrawLock) SDL_LockMutex(g_pDrawLock);   // (the drawing thread stays out from now on)
        if (g_pBackground) SDL_DestroyTexture(g_pBackground);
        if (g_pFontBig) TTF_CloseFont(g_pFontBig);
        if (g_pFontSmall) TTF_CloseFont(g_pFontSmall);
        g_HudImages.clear();
        g_Bars.clear();
        if (g_pMirror) SDL_DestroyTexture(g_pMirror);
        g_pMirror = nullptr;
        if (g_pRenderer) SDL_DestroyRenderer(g_pRenderer);
        if (g_pWindow) SDL_DestroyWindow(g_pWindow);
        g_pBackground = nullptr;
        g_pFontBig = g_pFontSmall = nullptr;
        g_pRenderer = nullptr;
        g_pWindow = nullptr;
    }

    bool IsActive() { return g_pRenderer != nullptr; }

    void ReloadFonts()
    {
        if (!g_pRenderer) return;
        // (the drawing thread waits: it may be drawing with the old fonts)
        if (g_pDrawLock) SDL_LockMutex(g_pDrawLock);
        if (g_pFontBig) TTF_CloseFont(g_pFontBig);
        if (g_pFontSmall) TTF_CloseFont(g_pFontSmall);
        const std::string font = Lang::TextFont();
        g_pFontBig = TTF_OpenFont(font.c_str(), g_Height / 12);
        g_pFontSmall = TTF_OpenFont(font.c_str(), g_Height / 18);
        g_FontGeneration++;
        g_LastState.clear();   // drawn again on the next update
        if (g_pDrawLock) SDL_UnlockMutex(g_pDrawLock);
        LOG("Second screen: fonts " + font);
    }

    bool ShowsHud()
    {
#if defined(__3DS__)
        return g_pRenderer != nullptr;
#else
        return false;
#endif
    }

    void DrawBackground()
    {
        SDL_SetRenderDrawColor(g_pRenderer, 0, 0, 0, 255);
        SDL_RenderClear(g_pRenderer);
        if (g_pBackground)
        {
            int tw = 0, th = 0;
            SDL_QueryTexture(g_pBackground, NULL, NULL, &tw, &th);
            double scale = std::max(g_Width / (double)tw, g_Height / (double)th);
            SDL_Rect dst = { (int)(g_Width - tw * scale) / 2, (int)(g_Height - th * scale) / 2,
                             (int)(tw * scale), (int)(th * scale) };
            SDL_RenderCopy(g_pRenderer, g_pBackground, NULL, &dst);
        }
    }

    // The menu as on the top screen (3DS), about 20 times a second.
    // (ownLoop: a screen with its own loop, whatever the game's state)
    // Wii U: the TV's picture on the GamePad, by the GPU, also on the score screen.
    bool UpdateMirror(bool ownLoop = false)
    {
#if defined(__WIIU__)
        (void)ownLoop;
        const bool on = InMenu() || InScoreScreen();
        GameOnGamepad(on);
        return on;
#elif defined(__3DS__)
        if (!InMenu() && !ownLoop)
        {
            if (g_MirrorShown) { g_MirrorShown = false; g_LastState.clear(); }
            return false;
        }
        static Uint32 s_last = 0;
        if (SDL_GetTicks() - s_last < 50) return true;
        s_last = SDL_GetTicks();
        SDL_Renderer* top = g_pApp->GetRenderer();
        int w = 0, h = 0;
        if (SDL_Texture* target = SDL_GetRenderTarget(top)) SDL_QueryTexture(target, NULL, NULL, &w, &h);
        else SDL_GetRendererOutputSize(top, &w, &h);
        if (w <= 0 || h <= 0) return false;
        // Read only the central 4:3 crop straight into the bottom texture.
        // Keep the full dimensions for touch-to-top coordinate conversion.
        const int srcW = std::min(w, h * g_Width / g_Height);
        if (!g_pMirror || w != g_MirrorW || h != g_MirrorH || srcW != g_MirrorSrc.w)
        {
            if (g_pMirror) SDL_DestroyTexture(g_pMirror);
            g_pMirror = SDL_CreateTexture(g_pRenderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, srcW, h);
            g_MirrorW = w; g_MirrorH = h;
            g_MirrorSrc = { (w - srcW) / 2, 0, srcW, h };
        }
        if (!g_pMirror) return false;
        void* pixels = nullptr;
        int pitch = 0;
        if (SDL_LockTexture(g_pMirror, nullptr, &pixels, &pitch) != 0) return false;
        float sx = 1.0f, sy = 1.0f;
        SDL_RenderGetScale(top, &sx, &sy);
        SDL_RenderSetScale(top, 1.0f, 1.0f);
        int ok = SDL_RenderReadPixels(top, &g_MirrorSrc, SDL_PIXELFORMAT_ARGB8888, pixels, pitch);
        SDL_RenderSetScale(top, sx, sy);
        SDL_UnlockTexture(g_pMirror);
        if (ok != 0) return false;
        // The opaque mirror covers the whole screen. No background pass.
        g_MirrorRect = { 0, 0, g_Width, g_Height };
        SDL_RenderCopy(g_pRenderer, g_pMirror, nullptr, &g_MirrorRect);
        SDL_RenderPresent(g_pRenderer);
        g_MirrorShown = true;
        return true;
#else
        (void)ownLoop;
        return false;
#endif
    }

    void MirrorNow()
    {
#if defined(__3DS__)
        if (!g_pRenderer) return;
        DrawGuard guard;
        if (guard.ok) UpdateMirror(true);
#endif
    }

    void MirrorEnd()
    {
#if defined(__3DS__)
        if (g_pRenderer && !InMenu()) ShowBackgroundOnly();
#endif
    }

    void TouchToGame(float& x, float& y)
    {
#if defined(__3DS__)
        if (g_MirrorW > 0 && g_MirrorSrc.w > 0) x = (g_MirrorSrc.x + x * g_MirrorSrc.w) / g_MirrorW;
        else x = 0.1f + x * 0.8f;   // (320 of the 400 pixels, in the middle)
        (void)y;
#else
        (void)x; (void)y;
#endif
    }

    void ShowBackgroundOnly()
    {
        if (!g_pRenderer) return;
#if defined(__WIIU__)
        GameOnGamepad(false);
#endif
        DrawGuard guard;
        if (!guard.ok) return;
        LoadBackground();
        DrawBackground();
        SDL_RenderPresent(g_pRenderer);
        g_MirrorShown = false;
        g_LastState = "background";
    }

    void Update()
    {
        if (!g_pRenderer) return;
        if (!g_pDrawLock) g_pDrawLock = SDL_CreateMutex();
        DrawGuard guard;
        if (!guard.ok) return;   // (the drawing thread is busy: next time)
        if (g_pApp && g_pApp->GetGameLogic())
        {
            GameState st = g_pApp->GetGameLogic()->GetGameState();
            if (st == GameState_LoadingLevel || st == GameState_LoadingMenu || st == GameState_LoadingScoreScreen)
            {
                if (g_LastState != "background") ShowBackgroundOnly();
                return;
            }
        }
        if (UpdateMirror()) return;
        // A few times per second is plenty for a status screen.
        if (SDL_GetTicks() - g_LastDraw < 200) return;

        LoadBackground();

        BaseGameLogic* pLogic = g_pApp->GetGameLogic();
        StrongActorPtr pClaw = pLogic ? pLogic->GetClawActor() : nullptr;
        const bool inGame = pLogic && pClaw && pLogic->GetGameState() == GameState_IngameRunning;

#if defined(__3DS__)
        // The level map (Select) is drawn here, over the map picture.
        if (inGame && Minimap::IsVisible())
        {
            static Uint32 s_lastMap = 0;
            if (SDL_GetTicks() - s_lastMap < 100) return;
            s_lastMap = SDL_GetTicks();
            DrawBackground();
            SDL_Rect full = { 0, 0, g_Width, g_Height };
            Minimap::Render(g_pRenderer, full, pClaw->GetGUID());
            SDL_RenderPresent(g_pRenderer);
            g_LastState = "map";
            return;
        }
#endif

        // Gather what is shown; redraw only when it changed.
        std::string level, health, lives, score, ammo[3], powerup, race;
        int activeAmmo = -1;
        if (inGame)
        {
            if (shared_ptr<LevelData> pLevel = pLogic->GetCurrentLevelData())
            {
                level = LevelTitle(*pLevel);
            }
            if (auto p = Component<HealthComponent>(pClaw, HealthComponent::g_Name)) health = ToStr(std::max(0, (int)p->GetHealth()));
            if (auto p = Component<LifeComponent>(pClaw, LifeComponent::g_Name)) lives = ToStr(p->GetLives());
            if (auto p = Component<ScoreComponent>(pClaw, ScoreComponent::g_Name)) score = ToStr((int)p->GetScore());
            if (auto p = Component<AmmoComponent>(pClaw, AmmoComponent::g_Name))
            {
                ammo[0] = ToStr((int)p->GetRemainingAmmo(AmmoType_Pistol));
                ammo[1] = ToStr((int)p->GetRemainingAmmo(AmmoType_Magic));
                ammo[2] = ToStr((int)p->GetRemainingAmmo(AmmoType_Dynamite));
                activeAmmo = (int)p->GetActiveAmmoType();
            }
            if (auto p = Component<PowerupComponent>(pClaw, PowerupComponent::g_Name))
            {
                if (p->HasPowerup()) powerup = ToStr(std::max(0, (int)(p->GetRemainingPowerupTime() / 1000))) + " s";
            }
            if (Race::IsActive())
            {
                race = Race::IsBattle() ? Lang::Tr("Bitwa", "Battle") :
                    Race::IsDuel() ? Lang::Tr("Pojedynek", "Duel") :
                    Race::IsKingOfHill() ? Lang::Tr("Król wzgórza", "King of the hill") :
                    Race::GetSetup().mode == Race::Mode::Coop ? Lang::Tr("Kampania we dwoje", "Co-op campaign") :
                    Race::GetSetup().mode == Race::Mode::BossRush ? Lang::Tr("Boss Rush we dwoje", "Co-op Boss Rush") :
                    Race::GetSetup().mode == Race::Mode::Tag ? Lang::Tr("Berek", "Tag") :
                    Race::GetSetup().mode == Race::Mode::Crown ? Lang::Tr("Złota korona", "Golden crown") :
                    Race::GetSetup().mode == Race::Mode::HotBomb ? Lang::Tr("Gorąca bomba", "Hot bomb") :
                    Race::GetSetup().mode == Race::Mode::SharedLoot ? Lang::Tr("Wspólny łup", "Shared loot") :
                    Race::IsSurvival() ? Lang::Tr("Przetrwanie", "Survival") :
                    Race::IsTreasureHunt() ? Lang::Tr("Polowanie na skarby", "Treasure hunt") :
                    Lang::Tr("Wyścig", "Race");
            }
        }
        std::string state = level + "|" + health + "|" + lives + "|" + score + "|" + ammo[0] + ammo[1] + ammo[2] +
                            "|" + ToStr(activeAmmo) + "|" + powerup + "|" + race + (g_pBackground ? "b" : "");
#if defined(__WIIU__)
        if (state == g_LastState && g_Redraws <= 0) return;
        if (state == g_LastState) --g_Redraws;
#else
        if (state == g_LastState) return;
#endif
        g_LastState = state;
        g_LastDraw = SDL_GetTicks();
        if (!inGame)
        {
            DrawScreen(HudJob());
            return;
        }
        // Playing: the pictures it needs are loaded here (the resource cache
        // belongs to this thread), the drawing itself is done by a thread of
        // its own while the game waits for the screen's refresh (3DS: the
        // software drawing of this screen took ~16 ms, a skipped frame at
        // every coin or kill).
        {
            int levelNo = 0;
            if (shared_ptr<LevelData> pLevel = pLogic->GetCurrentLevelData()) levelNo = pLevel->GetLevelNumber();
            if (levelNo != g_HudLevel) { g_HudImages.clear(); g_Bars.clear(); g_Rows.clear(); g_HudLevel = levelNo; }
            PreloadHudImages();
        }
        HudJob job;
        job.inGame = true;
        job.level = level; job.health = health; job.lives = lives; job.score = score;
        for (int i = 0; i < 3; ++i) job.ammo[i] = ammo[i];
        job.powerup = powerup; job.race = race; job.activeAmmo = activeAmmo;
        SubmitHud(job);
    }

    bool HandleTouch(const SDL_Event& evt)
    {
#if defined(__3DS__) || defined(__WIIU__)
        if (evt.type != SDL_FINGERDOWN && evt.type != SDL_FINGERUP && evt.type != SDL_FINGERMOTION) return false;
        SDL_Window* top = g_pApp->GetWindow();
        if (!top) return true;
        const bool score = InScoreScreen();
#if defined(__3DS__)
        // Only the menu on the bottom screen takes touches (and the score
        // screen: anywhere).
        if (!score && (!g_MirrorShown || !InMenu())) return true;
#else
        if (!score && !InMenu()) return true;
#endif
        float gx = evt.tfinger.x, gy = evt.tfinger.y;
        TouchToGame(gx, gy);
        int winW = 0, winH = 0;
        SDL_GetWindowSize(top, &winW, &winH);
        const int wx = std::max(0, std::min(winW - 1, (int)(gx * winW)));
        const int wy = std::max(0, std::min(winH - 1, (int)(gy * winH)));
        // the sword cursor follows the finger
#if defined(__3DS__)
        SDL_WarpMouseInWindow(top, wx, wy);
#else
        // (not SDL's mouse: it is kept inside the GamePad's 854x480 window)
        PadMouse::SetPosition(wx, wy);
        if (evt.type != SDL_FINGERUP)
        {
            // (before a press too, so that it lands on that item)
            SDL_Event m;
            SDL_zero(m);
            m.type = SDL_MOUSEMOTION;
            m.motion.windowID = SDL_GetWindowID(top);
            m.motion.state = SDL_BUTTON_LMASK;
            m.motion.x = wx;
            m.motion.y = wy;
            g_pApp->OnEvent(m);
        }
#endif
        if (evt.type != SDL_FINGERMOTION)
        {
            SDL_Event e;
            SDL_zero(e);
            e.type = evt.type == SDL_FINGERDOWN ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
            e.button.windowID = SDL_GetWindowID(top);
            e.button.button = SDL_BUTTON_LEFT;
            e.button.state = evt.type == SDL_FINGERDOWN ? SDL_PRESSED : SDL_RELEASED;
            e.button.clicks = 1;
            e.button.x = wx;
            e.button.y = wy;
#if defined(__3DS__)
            SDL_PushEvent(&e);
#else
            g_pApp->OnEvent(e);   // (from the queue it would take the cursor away from PadMouse)
#endif
        }
        return true;
#else
        (void)evt;
        return false;
#endif
    }
}
