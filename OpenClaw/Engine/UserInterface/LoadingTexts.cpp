#include "LoadingTexts.h"

#include <algorithm>
#include <cmath>
#include <string>

#include <SDL2/SDL.h>

#include "GameFont.h"
#include "Lang.h"
#include "../GameApp/BaseGameApp.h"
#include "../Graphics2D/Image.h"
#include "../Logger/Logger.h"
#include "../Resource/Loaders/PcxLoader.h"
#include "../Resource/ResourceCache.h"
#include "../Resource/ResourceMgr.h"
#include "../Util/StringUtil.h"

namespace
{
    const double kPlateW = 648.0, kPlateH = 486.0;   // the plate is the 640x480 screen

    // Where the characters of each level stand on the plate
    // (printed by scripts/make_loading_plates.py)
    const SDL_Rect kCharacters[14] = {
        { 157, 88, 335, 135 },   // 1
        { 151, 62, 340, 173 },   // 2
        { 176, 64, 317, 155 },   // 3
        { 174, 96, 330, 128 },   // 4
        { 207, 45, 273, 182 },   // 5
        { 189, 75, 269, 106 },   // 6
        { 184, 63, 280, 153 },   // 7
        { 137, 83, 380, 143 },   // 8
        { 168, 83, 322, 144 },   // 9
        { 153, 96, 352, 132 },   // 10
        { 208, 100, 241, 125 },   // 11
        { 137, 87, 441, 136 },   // 12
        { 106, 92, 457, 136 },   // 13
        { 132, 107, 399, 121 },   // 14
    };

    // Rows of the texts (their middle, 640x480) and sizes: percent of a menu item
    const double kLevelY = 33.0, kNameY = 252.0, kLoadingY = 324.0;
    const int kSmallPercent = 85, kNamePercent = 165;
    const double kMaxWidth = 610.0;

    struct Line { std::shared_ptr<Image> image; double y; };

    bool g_Active = false;
    int g_Level = 0;
    std::shared_ptr<Image> g_Plate, g_Characters;
    Line g_Lines[3];

    std::shared_ptr<Image> Load(const std::string& path)
    {
        Resource r(path.c_str());
        if (!g_pApp->GetResourceMgr()->VGetHandle(&r)) return nullptr;
        std::shared_ptr<Image> p = PcxResourceLoader::LoadAndReturnImage(path.c_str());
        return p && p->GetTexture() ? p : nullptr;
    }
}

namespace LoadingTexts
{
    bool Begin(int level)
    {
        End();
        if (level < 1 || level > 14 || !(MenuFont::IsReclaw() || MenuFont::IsShaded())) return false;

        const std::string title = "/CHECKPOINTS/0" + ToStr(10 + level) + "_TITLE.PCX";
        const char* name = MenuFont::PictureText(title, std::string(Lang::Code()) == "pl");
        if (!name) return false;
        const std::string texts[3] = { std::string(Lang::Tr("Poziom ", "Level ")) + ToStr(level), name,
                                       Lang::Tr("Wczytywanie...", "Loading...") };
        const double rows[3] = { kLevelY, kNameY, kLoadingY };
        for (int i = 0; i < 3; ++i)
        {
            g_Lines[i].image = MenuFont::InFont(texts[i], 0, i == 1 ? kNamePercent : kSmallPercent);
            g_Lines[i].y = rows[i];
            if (!g_Lines[i].image) { End(); return false; }   // (never some in one font and some in the other)
        }
        g_Plate = Load("/GAME/SCREENS/LOADING_PLATE.PCX");
        g_Characters = Load("/GAME/SCREENS/LOADING_LEVEL" + ToStr(level) + ".PCX");
        if (!g_Plate || !g_Characters)
        {
            LOG_WARNING("Loading screen: no parchment without texts, the game's picture stays");
            End();
            return false;
        }
        g_Level = level;
        g_Active = true;
        return true;
    }

    bool IsActive() { return g_Active; }

    std::shared_ptr<Image> Plate() { return g_Plate; }

    void Render(SDL_Renderer* r, int x0, double scale)
    {
        if (!g_Active) return;
        const SDL_Rect screen = { x0, 0, (int)(640.0 * scale), (int)(480.0 * scale) };
        SDL_RenderCopy(r, g_Plate->GetTexture(), NULL, &screen);

        const SDL_Rect& c = kCharacters[g_Level - 1];
        auto X = [&](int x) { return x0 + (int)std::lround(x * 640.0 / kPlateW * scale); };
        auto Y = [&](int y) { return (int)std::lround(y * 480.0 / kPlateH * scale); };
        const SDL_Rect at = { X(c.x), Y(c.y), X(c.x + c.w) - X(c.x), Y(c.y + c.h) - Y(c.y) };
        SDL_RenderCopy(r, g_Characters->GetTexture(), NULL, &at);

        for (const Line& line : g_Lines)
        {
            double k = scale;
            if (line.image->GetWidth() > kMaxWidth) k *= kMaxWidth / line.image->GetWidth();
            const int w = (int)(line.image->GetWidth() * k), h = (int)(line.image->GetHeight() * k);
            const SDL_Rect dst = { x0 + (int)(320.0 * scale) - w / 2, (int)(line.y * scale) - h / 2, w, h };
            SDL_RenderCopy(r, line.image->GetTexture(), NULL, &dst);
        }
    }

    void End()
    {
        g_Active = false;
        g_Plate.reset();
        g_Characters.reset();
        for (Line& line : g_Lines) line.image.reset();
    }
}
