#include <cstdio>
#include "../Util/StartupTrace.h"
#include "../Graphics2D/CrtEffect.h"
#include "RaceUi.h"

#include <SDL2/SDL_mixer.h>
#include <SDL2/SDL_ttf.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>

#include "../GameApp/BaseGameApp.h"
#include "../Audio/Audio.h"
#include "../Graphics2D/Image.h"
#include "../Resource/ResourceMgr.h"
#include "../Resource/ResourceCache.h"
#include "../Resource/Loaders/PcxLoader.h"
#include "../Resource/Loaders/WavLoader.h"
#include "../Platform/Input/BlockingInput.h"
#include "../Platform/Input/PadMouse.h"
#include "../Platform/Platform.h"
#include "../UserInterface/Lang.h"
#include "../UserInterface/GameFont.h"
#include "../UserInterface/SecondScreen.h"

namespace
{
    const int kScreenW = 640, kScreenH = 480;
    const SDL_Color kGold = { 222, 182, 84, 255 };
    const SDL_Color kGoldLight = { 255, 238, 160, 255 };
    const SDL_Color kEdge = { 40, 20, 4, 255 };
    const SDL_Color kParchment = { 250, 230, 180, 255 };

    struct View
    {
        double scale = 1.0;
        int offX = 0, offY = 0;
        SDL_Rect Map(double x, double y, double w, double h) const
        {
            return SDL_Rect{ offX + (int)std::lround(x * scale), offY + (int)std::lround(y * scale),
                             (int)std::lround(w * scale), (int)std::lround(h * scale) };
        }
    };

    struct Text
    {
        std::shared_ptr<Image> img;   // the game's menu letters (sizes in 640x480 units)
        SDL_Texture* tex = nullptr;
        int w = 0, h = 0;
    };

    TTF_Font* OpenFont(int px)
    {
        // (by font file too: it changes with the language, Options > Language)
        static std::map<std::pair<std::string, int>, TTF_Font*> s_Fonts;
        const std::string fontPath = Lang::TextFont();
        auto it = s_Fonts.find({ fontPath, px });
        if (it != s_Fonts.end()) return it->second;
        if (!TTF_WasInit() && TTF_Init() != 0) return nullptr;
        const char* paths[] = { fontPath.c_str() };
        TTF_Font* font = nullptr;
        for (const char* p : paths)
        {
            if ((font = TTF_OpenFont(p, px)) != nullptr) break;
        }
        s_Fonts[{ fontPath, px }] = font;
        return font;
    }

    Text MakeText(SDL_Renderer* r, TTF_Font* font, const std::string& s, SDL_Color fill, SDL_Color edge, int outline)
    {
        Text t;
        if (s.empty() || !font) return t;
        // The edge: the text in the edge colour drawn around itself, not
        // FreeType's outline (the PS3 closed the game in it with this font)
        SDL_Surface* front = TTF_RenderUTF8_Blended(font, s.c_str(), fill);
        SDL_Surface* edgeText = TTF_RenderUTF8_Blended(font, s.c_str(), edge);
        SDL_Surface* back = nullptr;
        if (front && edgeText)
        {
            back = SDL_CreateRGBSurfaceWithFormat(0, front->w + 2 * outline, front->h + 2 * outline, 32, SDL_PIXELFORMAT_ARGB8888);
        }
        if (back)
        {
            SDL_FillRect(back, NULL, 0);
            SDL_SetSurfaceBlendMode(edgeText, SDL_BLENDMODE_BLEND);
            for (int dy = -outline; dy <= outline; ++dy)
                for (int dx = -outline; dx <= outline; ++dx)
                {
                    if (dx * dx + dy * dy > outline * outline + outline) continue;
                    SDL_Rect at = { outline + dx, outline + dy, edgeText->w, edgeText->h };
                    SDL_BlitSurface(edgeText, NULL, back, &at);
                }
            SDL_Rect dst = { outline, outline, front->w, front->h };
            SDL_SetSurfaceBlendMode(front, SDL_BLENDMODE_BLEND);
            SDL_BlitSurface(front, NULL, back, &dst);
            t.tex = SDL_CreateTextureFromSurface(r, back);
            t.w = back->w;
            t.h = back->h;
        }
        if (back) SDL_FreeSurface(back);
        if (front) SDL_FreeSurface(front);
        if (edgeText) SDL_FreeSurface(edgeText);
        return t;
    }

    void FreeText(Text& t)
    {
        if (t.tex && !t.img) SDL_DestroyTexture(t.tex);
        t = Text();
    }

    // The text in the game's own menu letters, like the menus (a '!' they
    // do not have is left out); empty when a letter is missing (digits).
    Text MakeGameText(const std::string& text, GameFont::Look look, int percent)
    {
        Text t;
        std::string s;
        for (char ch : text) if (ch != '!') s += ch;
        while (!s.empty() && s.back() == ' ') s.pop_back();
        if (s.empty() || !GameFont::Covers(s)) return t;
        GameFont::Pixels px;
        if (!GameFont::RenderPixels(s, look, -1, px)) return t;
        // Font: Classic - no shadow; Shaded - the shadow, like the menus
        if (percent != 100) px = GameFont::Scale(px, percent);
        if (MenuFont::IsShaded())
            px = percent != 100 ? GameFont::WithShadow(px, 2, 2, 200) : GameFont::WithShadow(px, 3, 3, 210);
        t.img = GameFont::ToImage(px);
        if (!t.img) return Text();
        t.tex = t.img->GetTexture();
        t.w = t.img->GetWidth();
        t.h = t.img->GetHeight();
        return t;
    }

    // Font: ReClaw - the text in the port's menu font, as the menus draw it
    // (sizePx: letter size on the 640x480 menu)
    Text MakeReclawText(const std::string& text, bool selected, int sizePx)
    {
        Text t;
        std::string s;
        for (char ch : text) if (ch != '!') s += ch;
        while (!s.empty() && s.back() == ' ') s.pop_back();
        if (s.empty()) return t;
        t.img = MenuFont::Render(s, selected ? 1 : 0, sizePx);
        if (!t.img || !t.img->GetTexture()) return Text();
        t.tex = t.img->GetTexture();
        t.w = t.img->GetWidth();
        t.h = t.img->GetHeight();
        return t;
    }

    void PlayMenuSound(const char* path)
    {
        if (!g_pApp->GetAudio() || !g_pApp->GetAudio()->IsSoundActive()) return;
        Resource r(path);
        if (!g_pApp->GetResourceMgr()->VGetHandle(&r)) return;
        static std::vector<shared_ptr<Mix_Chunk>> s_Keep;
        shared_ptr<Mix_Chunk> chunk = WavResourceLoader::LoadAndReturnSound(path);
        if (!chunk) return;
        if (s_Keep.size() < 8) s_Keep.push_back(chunk);
        Mix_PlayChannel(-1, chunk.get(), 0);
    }

    shared_ptr<Image> LoadMenuPcx(const char* path)
    {
        Resource r(path);
        if (!g_pApp->GetResourceMgr()->VGetHandle(&r)) return nullptr;
        return PcxResourceLoader::LoadAndReturnImage(path);
    }

    // Everything a list screen draws, built once per text change.
    struct Canvas
    {
        SDL_Renderer* r = nullptr;
        View v;
        TTF_Font* title = nullptr;
        TTF_Font* item = nullptr;
        TTF_Font* small = nullptr;
        int outline = 1;
        shared_ptr<Image> background;
        // the list in the menu's letters only when every item has them all
        // (no Q / X in the Polish menus): never some lines in one font and
        // some in the other
        bool itemsInGameFont = true;
        // the notes under the list: the same (worked out again when they change)
        bool notesInGameFont = false;
        double notesShrink = 1.0;
        std::vector<std::string> notes;

        bool Begin(SDL_Renderer* renderer)
        {
            r = renderer;
            int outW = 0, outH = 0;
            SDL_SetRenderTarget(r, NULL);
            SDL_RenderSetViewport(r, NULL);
            SDL_RenderSetScale(r, 1.0f, 1.0f);
            SDL_GetRendererOutputSize(r, &outW, &outH);
            v.scale = std::min(outW / (double)kScreenW, outH / (double)kScreenH);
            v.offX = (int)((outW - kScreenW * v.scale) / 2);
            v.offY = (int)((outH - kScreenH * v.scale) / 2);
            title = OpenFont((int)std::lround(30 * v.scale));
            item = OpenFont((int)std::lround(22 * v.scale));
            small = OpenFont((int)std::lround(14 * v.scale));
            outline = std::max(1, (int)std::lround(1.5 * v.scale));
            background = LoadMenuPcx("/STATES/MENU/SCREENS/MENU.PCX");
            return title && item && small;
        }

        void Clear()
        {
            SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
            SDL_RenderClear(r);
            if (background && background->GetTexture())
            {
                SDL_Rect bg = v.Map(0, 0, kScreenW, kScreenH);
                if (background->GetWidth() > 700 && background->GetHeight() > 0)
                {
                    // ReClaw's widescreen menu background (ASSETS): the
                    // screen's full height, centred, like the main menu
                    int outW = 0, outH = 0;
                    SDL_GetRendererOutputSize(r, &outW, &outH);
                    const double s = outH / (double)background->GetHeight();
                    bg.w = (int)(background->GetWidth() * s);
                    bg.h = outH;
                    bg.x = (outW - bg.w) / 2;
                    bg.y = 0;
                }
                SDL_RenderCopy(r, background->GetTexture(), NULL, &bg);
            }
        }

        // Centered line at design y; returns its screen rect.
        // Texts made once per screen (not every frame: each one is a new
        // texture, cleaned and uploaded on the PS3 / 3DS)
        std::map<std::string, Text> texts;
        ~Canvas()
        {
            for (auto& kv : texts) FreeText(kv.second);
        }

        const Text& Get(TTF_Font* font, const std::string& s, SDL_Color fill)
        {
            char key[64];
            snprintf(key, sizeof(key), "%p %02x%02x%02x%02x ", (void*)font, fill.r, fill.g, fill.b, fill.a);
            auto it = texts.find(key + s);
            if (it == texts.end())
            {
                if (texts.size() > 64) { for (auto& kv : texts) FreeText(kv.second); texts.clear(); }
                // the title and the items in the menu's letters, notes in the plain font
                Text made;
                const bool selected = fill.r == kGoldLight.r && fill.g == kGoldLight.g && fill.b == kGoldLight.b;
                if (MenuFont::IsReclaw() && (font == title || font == item))
                    made = MakeReclawText(s, selected, font == title ? 34 : 26);   // Font: ReClaw
                else if (font == small && notesInGameFont && !MenuFont::IsReclaw())
                    made = MakeGameText(s, GameFont::Look::Normal, 50);
                else if (font == title || (font == item && itemsInGameFont))
                    made = MakeGameText(s, selected ? GameFont::Look::Active : GameFont::Look::Normal, font == title ? 100 : 80);
                if (!made.tex) made = MakeText(r, font, s, fill, kEdge, outline);
                it = texts.insert(std::make_pair(key + s, made)).first;
            }
            return it->second;
        }

        // The notes: all in the menu's letters or none of them, and all the
        // same size (a long one makes the others smaller too).
        void Notes(const std::vector<std::string>& lines, SDL_Color fill)
        {
            if (lines == notes) return;
            notes = lines;
            const bool before = notesInGameFont;
            notesInGameFont = !MenuFont::IsReclaw() && GameFont::Available();
            for (const std::string& s : lines) if (!s.empty() && !GameFont::Covers(s)) notesInGameFont = false;
            if (before != notesInGameFont) { for (auto& kv : texts) FreeText(kv.second); texts.clear(); }
            notesShrink = 1.0;
            for (const std::string& s : lines)
            {
                const Text& t = Get(small, s, fill);
                const double w = t.w * (t.img ? v.scale : 1.0), maxW = 600 * v.scale;
                if (t.tex && w > maxW) notesShrink = std::min(notesShrink, maxW / w);
            }
        }

        SDL_Rect Line(TTF_Font* font, const std::string& s, double y, SDL_Color fill)
        {
            const Text& t = Get(font, s, fill);
            SDL_Rect dst = { 0, 0, 0, 0 };
            if (t.tex)
            {
                // (menu letters: 640x480 units)
                const double unit = t.img ? v.scale : 1.0;
                double maxW = 560 * v.scale;
                double shrink = font == small ? notesShrink : t.w * unit > maxW ? maxW / (t.w * unit) : 1.0;
                int w = (int)(t.w * unit * shrink), h = (int)(t.h * unit * shrink);
                dst = { v.offX + (int)(kScreenW * v.scale - w) / 2, v.Map(0, y, 0, 0).y - h / 2, w, h };
                SDL_RenderCopy(r, t.tex, NULL, &dst);
            }
            return dst;
        }
    };

    std::map<std::pair<std::string, int>, Text> g_TextCache;
}

namespace RaceUi
{
    void DrawMenuCursor(SDL_Renderer* pRenderer)
    {
        PadMouse::UpdatePosition();
        static std::vector<shared_ptr<Image>> s_Frames;
        static bool s_Loaded = false;
        if (!s_Loaded)
        {
            s_Loaded = true;
            for (int i = 1; i <= 19; i++)
            {
                char path[64];
                snprintf(path, sizeof(path), "/states/menu/images/cursor/cursor%02d.pcx", i);
                // (palette index 0, magenta-pink, is the transparent colour)
                if (shared_ptr<Image> f = PcxResourceLoader::LoadAndReturnImage(path, true, { 255, 0, 132, 0 }))
                    s_Frames.push_back(f);
            }
        }
        if (!pRenderer || s_Frames.empty()) return;
        SDL_Window* pWindow = g_pApp->GetWindow();
        int mx = 0, my = 0, ww = 1, wh = 1, ow = 1, oh = 1;
        PadMouse::GetState(&mx, &my);
        if (pWindow) SDL_GetWindowSize(pWindow, &ww, &wh);
        SDL_GetRendererOutputSize(pRenderer, &ow, &oh);
        if (ww <= 0 || wh <= 0) return;
        double k = ow / (double)ww;   // window points -> screen pixels
#if defined(__ANDROID__)
        if (mx <= 0 && my <= 0 && !PadMouse::Active()) return;   // (not touched yet)
        k = std::max(1.0, oh / 720.0);   // as big as in the menus (drawn in 720 lines)
#endif
        // the menus' timing (HumanView: one frame every 100 ms)
        shared_ptr<Image> f = s_Frames[(SDL_GetTicks() / 100) % s_Frames.size()];
        if (!f || !f->GetTexture()) return;
        SDL_Rect dst = { (int)(mx * ow / (double)ww), (int)(my * oh / (double)wh),
                         (int)(f->GetWidth() * k), (int)(f->GetHeight() * k) };
        SDL_RenderCopy(pRenderer, f->GetTexture(), NULL, &dst);
    }

    int Run(SDL_Renderer* pRenderer, ListScreen& screen)
    {
        if (!pRenderer) return -1;
        SDL_Texture* pPrevTarget = SDL_GetRenderTarget(pRenderer);
        float prevScaleX = 1.0f, prevScaleY = 1.0f;
        SDL_RenderGetScale(pRenderer, &prevScaleX, &prevScaleY);
        Canvas c;
        STARTUP_TRACE("list screen: fonts");
        const bool canvasOk = c.Begin(pRenderer);
        STARTUP_TRACE(canvasOk ? "list screen: fonts ready" : "list screen: no font");
        if (!canvasOk)
        {
            LOG_ERROR("Race screen: font not found");
            SDL_SetRenderTarget(pRenderer, pPrevTarget);
            SDL_RenderSetScale(pRenderer, prevScaleX, prevScaleY);
            return -1;
        }

        for (const std::string& it : screen.items)
        {
            std::string t;
            for (char ch : it) if (ch != '!') t += ch;
            while (!t.empty() && t.back() == ' ') t.pop_back();
            if (!t.empty() && !GameFont::Covers(t)) { c.itemsInGameFont = false; break; }
        }

        int result = -2;
        int scroll = 0;
        const double top = 205, rowH = 32;   // (the rows, 640x480 units)
        const int rows = 7;
        BlockingInput::Reset();
        while (result == -2)
        {
            int count = (int)screen.items.size();
            if (count > 0)
            {
                screen.selected = std::max(0, std::min(screen.selected, count - 1));
            }

            int in = BlockingInput::Poll();
            if (in & BlockingInput::Quit) { result = -1; break; }
            if (count > 0 && (in & BlockingInput::Up))
            {
                screen.selected = (screen.selected + count - 1) % count;
                PlayMenuSound("/STATES/MENU/SOUNDS/SELECT.WAV");
            }
            if (count > 0 && (in & BlockingInput::Down))
            {
                screen.selected = (screen.selected + 1) % count;
                PlayMenuSound("/STATES/MENU/SOUNDS/SELECT.WAV");
            }
            if ((in & BlockingInput::Back) && screen.backCancels) { result = -1; break; }
            bool accept = (in & BlockingInput::Accept) != 0;
            float tapX = 0.0f, tapY = 0.0f;
            if (BlockingInput::TakeTap(tapX, tapY) && count > 0 && !(count == 1 && screen.items[0].empty()))
            {
                // A finger or the mouse: the line under it, not the selected
                // one; ^ and v turn the page; beside the list = Back. (A
                // message, one empty item, closes with a tap anywhere.)
                int outW = 0, outH = 0;
                SDL_GetRendererOutputSize(pRenderer, &outW, &outH);
                const double y = (tapY * outH - c.v.offY) / c.v.scale;
                const int shown = std::min(rows, count - scroll);
                const int row = (int)std::floor((y - (top - rowH / 2)) / rowH);
                accept = false;
                if (row >= 0 && row < shown)
                {
                    screen.selected = scroll + row;
                    accept = true;
                }
                else if (row == -1 && scroll > 0)
                {
                    scroll = std::max(0, scroll - (rows - 1));
                    screen.selected = scroll;
                    PlayMenuSound("/STATES/MENU/SOUNDS/SELECT.WAV");
                }
                else if (row == shown && scroll + rows < count)
                {
                    scroll = std::min(count - rows, scroll + rows - 1);
                    screen.selected = scroll + rows - 1;
                    PlayMenuSound("/STATES/MENU/SOUNDS/SELECT.WAV");
                }
                else if (screen.backCancels && (row < -1 || row > shown)) { result = -1; break; }
            }
            if (accept && count > 0)
            {
                PlayMenuSound("/STATES/MENU/SOUNDS/CLICK.WAV");
                result = screen.selected;
                break;
            }
            if (screen.tick)
            {
                int r = screen.tick(screen);
                if (r != -2) { result = r; break; }
            }

            // ---- draw
            static bool s_TracedDraw = false;
            const bool traceDraw = !s_TracedDraw;
            s_TracedDraw = true;
            if (traceDraw) STARTUP_TRACE("list screen: background");
            c.Clear();
            if (traceDraw) STARTUP_TRACE("list screen: title");
            c.Line(c.title, screen.title, 150, kGold);
            if (traceDraw) STARTUP_TRACE("list screen: items");
            if (screen.selected < scroll) scroll = screen.selected;
            if (screen.selected >= scroll + rows) scroll = screen.selected - rows + 1;
            scroll = std::max(0, std::min(scroll, std::max(0, (int)screen.items.size() - rows)));
            for (int row = 0; row < rows && scroll + row < (int)screen.items.size(); ++row)
            {
                int i = scroll + row;
                c.Line(c.item, screen.items[i], top + row * rowH, i == screen.selected ? kGoldLight : kGold);
            }
            if (scroll > 0) c.Line(c.small, "^", top - 22, kGold);
            if (scroll + rows < (int)screen.items.size()) c.Line(c.small, "v", top + rows * rowH - 12, kGold);
            double y = top + std::min<int>((int)screen.items.size(), rows) * rowH + 14;
            c.Notes(screen.footer, kParchment);
            for (const std::string& line : screen.footer)
            {
                c.Line(c.small, line, y, kParchment);
                y += 20;
            }
            if (traceDraw) STARTUP_TRACE("list screen: drawn, showing");
            DrawMenuCursor(pRenderer);
            CrtEffect::BeforePresent(pRenderer);
            SDL_RenderPresent(pRenderer);
            SecondScreen::MirrorNow();   // (3DS: the list on the touch screen)
            {
                static bool s_FirstShown = false;
                if (!s_FirstShown) { s_FirstShown = true; STARTUP_TRACE("list screen: first frame shown"); }
            }
            SDL_Delay(15);
        }

        SDL_SetRenderTarget(pRenderer, pPrevTarget);
        SDL_RenderSetScale(pRenderer, prevScaleX, prevScaleY);
        BlockingInput::Flush();
        return result;
    }

    void ShowMessage(SDL_Renderer* pRenderer, const std::string& title, const std::vector<std::string>& lines)
    {
        ListScreen s;
        s.title = title;
        s.footer = lines;
        s.footer.push_back("");
        s.footer.push_back(std::string(Platform::AcceptButtonName()) + Lang::Tr(" - dalej", " - continue"));
        s.items.clear();
        s.backCancels = true;
        Uint32 start = SDL_GetTicks();
        s.tick = [start](ListScreen&) -> int
        {
            // Accept closes it (no items, so poll here); ignore the first
            // moment so a held button does not skip the message.
            if (SDL_GetTicks() - start < 400) { BlockingInput::Reset(); return -2; }
            return -2;
        };
        // Items are empty: Accept is handled by giving one invisible item.
        s.items.push_back("");
        Run(pRenderer, s);
    }

    void DrawText(SDL_Renderer* pRenderer, const std::string& text, int px, int x, int y, int align, SDL_Color fill)
    {
        if (text.empty()) return;
        // (Options > Graphics > Font: another one, another picture)
        auto key = std::make_pair(text + "#" + std::to_string(fill.r) + "," + std::to_string(fill.g) + "#" +
                                  std::to_string(MenuFont::Current()), px);
        auto it = g_TextCache.find(key);
        if (it == g_TextCache.end())
        {
            if (g_TextCache.size() > 96) FreeTextCache();
            // the menu's letters where they can write it (no digits)
            // Font: ReClaw - that font, in the colour asked for
            Text t;
            if (!MenuFont::IsReclaw()) t = MakeGameText(text, GameFont::Look::Normal, 100);
            if (!t.tex) t = MakeText(pRenderer, OpenFont(px), text, fill, kEdge, std::max(1, px / 14));
            it = g_TextCache.insert(std::make_pair(key, t)).first;
        }
        const Text& t = it->second;
        if (!t.tex) return;
        SDL_Rect dst = { x, y, t.w, t.h };
        if (t.img)
        {
            // letters about as tall as the plain font's at px
            const double k = px * 1.6 / std::max(1, t.h);
            dst.w = (int)(t.w * k);
            dst.h = (int)(t.h * k);
            dst.y -= (dst.h - (int)(px * 1.2)) / 2;
        }
        if (align == 0) dst.x -= dst.w / 2;
        else if (align > 0) dst.x -= dst.w;
        SDL_RenderCopy(pRenderer, t.tex, NULL, &dst);
    }

    void FreeTextCache()
    {
        for (auto& kv : g_TextCache) FreeText(kv.second);
        g_TextCache.clear();
    }
}
