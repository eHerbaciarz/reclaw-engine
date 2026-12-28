#include "MovieMenu.h"

#if !defined(__EMSCRIPTEN__)

#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>

#include <algorithm>
#include <map>
#include <vector>

#include "../../GameApp/BaseGameApp.h"
#include "../../GameApp/GameLanguages.h"
#include "../../Graphics2D/CrtEffect.h"
#include "../../Platform/Input/BlockingInput.h"
#include "../../Platform/Input/PadMouse.h"
#include "../../Race/RaceUi.h"
#include "../../UserInterface/Lang.h"
#include "../../UserInterface/SecondScreen.h"
#include "../../UserInterface/Subtitles.h"
#include "../../Util/Watchdog.h"

namespace
{
    const SDL_Color kGold = { 222, 182, 84, 255 };
    const SDL_Color kSelected = { 255, 238, 160, 255 };
    const SDL_Color kTitle = { 250, 230, 180, 255 };
    const SDL_Color kDim = { 140, 120, 80, 255 };

    enum RowKind { RowSkip, RowAudio, RowAudioChoice, RowSubtitles, RowSubLanguage, RowSubChoice, RowTitle, RowBack };

    struct Choice
    {
        std::string code;      // value for GameLanguages::Set
        std::string name;
        bool current = false;
    };

    struct Row
    {
        RowKind kind;
        std::string text;
        int choice = -1;       // RowAudioChoice / RowSubChoice
        bool list = false;     // opens a page with a list
        bool current = false;
        bool enabled = true;
    };

    // The languages of a setting by name. "As the game" is not an item of its
    // own here: it is the game's language, already on the list or added to it.
    std::vector<Choice> LanguageChoices(const std::string& setting, const std::string& gameCode,
                                        const std::string& currentCode)
    {
        std::vector<Choice> out;
        bool haveGame = false;
        for (const std::string& code : GameLanguages::Choices(setting))
        {
            if (code == "auto") continue;
            if (code == gameCode) haveGame = true;
            out.push_back({ code, GameLanguages::ChoiceName(code), code == currentCode });
        }
        if (!haveGame)
            out.insert(out.begin(), { "auto", GameLanguages::ChoiceName(gameCode), gameCode == currentCode });
        return out;
    }

    std::string CurrentName(const std::vector<Choice>& choices, const std::string& code)
    {
        for (const Choice& c : choices) if (c.current) return c.name;
        return GameLanguages::ChoiceName(code);
    }

    std::vector<Choice> AudioChoices(std::string& currentCode)
    {
        std::string game = GameLanguages::Current();
        if (game.empty()) game = Lang::DataCode();
        currentCode = GameLanguages::MovieLanguage();
        if (currentCode.empty()) currentCode = game;
        return LanguageChoices("movies", game, currentCode);
    }

    struct Painter
    {
        SDL_Renderer* r;
        TTF_Font* font = nullptr;
        int w = 0, h = 0, px = 0;
        struct Text { SDL_Texture* tex = nullptr; int w = 0, h = 0; };
        std::map<std::string, Text> texts;

        explicit Painter(SDL_Renderer* renderer) : r(renderer)
        {
            SDL_GetRendererOutputSize(r, &w, &h);
            px = std::max(11, h / 24);
            if (TTF_WasInit() || TTF_Init() == 0) font = TTF_OpenFont(Lang::TextFont().c_str(), px);
        }
        ~Painter()
        {
            for (auto& kv : texts) if (kv.second.tex) SDL_DestroyTexture(kv.second.tex);
            if (font) TTF_CloseFont(font);
        }
        int Width(const std::string& s) const
        {
            int tw = 0;
            TTF_SizeUTF8(font, s.c_str(), &tw, NULL);
            return tw;
        }
        void Draw(const std::string& s, SDL_Color c, int x, int middleY)
        {
            const std::string key = std::string(1, (char)c.r) + s;
            auto it = texts.find(key);
            if (it == texts.end())
            {
                Text t;
                if (SDL_Surface* surface = TTF_RenderUTF8_Blended(font, s.c_str(), c))
                {
                    t.tex = SDL_CreateTextureFromSurface(r, surface);
                    t.w = surface->w;
                    t.h = surface->h;
                    SDL_FreeSurface(surface);
                }
                it = texts.emplace(key, t).first;
            }
            if (!it->second.tex) return;
            SDL_Rect dst = { x, middleY - it->second.h / 2, it->second.w, it->second.h };
            SDL_RenderCopy(r, it->second.tex, NULL, &dst);
        }
        // > (opens a page), from rectangles: the fonts lack it
        void Arrow(int x, int middleY, SDL_Color c)
        {
            SDL_SetRenderDrawColor(r, c.r, c.g, c.b, 255);
            const int size = std::max(3, px / 4);
            for (int i = 0; i < size; ++i)
            {
                const int half = size - 1 - i;
                SDL_Rect line = { x + i, middleY - half, 1, half * 2 + 1 };
                SDL_RenderFillRect(r, &line);
            }
        }
    };
}

namespace MovieMenu
{
    Result Run(SDL_Renderer* r, const std::function<void()>& drawPicture,
               const std::string& track, uint32_t positionMs)
    {
        Result result;
        Painter paint(r);
        if (!paint.font)
        {
            // Without a font no menu: the button skips, as it did before
            LOG_ERROR("Movie menu: font not found");
            result.action = Skip;
            return result;
        }

        std::string audioCode, subCode;
        const std::vector<Choice> audio = AudioChoices(audioCode);
        std::vector<Choice> subs;
        bool haveTrack = false;
        // The movie's subtitles at the paused moment, after every change
        auto refreshSubtitles = [&]()
        {
            subCode = GameLanguages::SubtitleLanguage();
            subs = LanguageChoices("subtitles", Lang::Code(), subCode);
            Subtitles::StopTrack();
            haveTrack = Subtitles::IsEnabled() && Subtitles::StartTrack(track);
        };
        refreshSubtitles();

        int page = -1;         // -1: the menu, RowAudio / RowSubLanguage: its list of languages
        std::vector<Row> rows;
        auto build = [&]()
        {
            rows.clear();
            if (page >= 0)
            {
                // A page of its own, like the pages of the main menu
                const bool audioPage = page == RowAudio;
                Row title = { RowTitle, audioPage ? Lang::Tr("Język audio", "Audio language")
                                                  : Lang::Tr("Język napisów", "Subtitle language") };
                title.enabled = false;
                rows.push_back(title);
                const std::vector<Choice>& choices = audioPage ? audio : subs;
                for (int i = 0; i < (int)choices.size(); ++i)
                {
                    Row c = { audioPage ? RowAudioChoice : RowSubChoice, choices[i].name, i };
                    c.current = choices[i].current;
                    rows.push_back(c);
                }
                Row back = { RowBack, Lang::Tr("Powrót", "Back") };
                rows.push_back(back);
                return;
            }

            Row skip = { RowSkip, Lang::Tr("Pomiń", "Skip") };
            rows.push_back(skip);
            Row a = { RowAudio, std::string(Lang::Tr("Język audio", "Audio language")) + ": " + CurrentName(audio, audioCode) };
            a.list = a.enabled = audio.size() > 1;
            rows.push_back(a);
            const bool on = Subtitles::IsEnabled();
            Row s = { RowSubtitles, std::string(Lang::Tr("Napisy", "Subtitles")) + ": " +
                                    (on ? Lang::Tr("wł.", "on") : Lang::Tr("wył.", "off")) };
            if (on && !haveTrack) s.text += std::string(" (") + Lang::Tr("brak pliku", "no file") + ")";
            rows.push_back(s);
            if (!on) return;
            Row l = { RowSubLanguage, std::string(Lang::Tr("Język napisów", "Subtitle language")) + ": " + CurrentName(subs, subCode) };
            l.list = l.enabled = subs.size() > 1;
            rows.push_back(l);
        };
        build();

        const int rowH = paint.px * 3 / 2, pad = paint.px * 2 / 3, indent = paint.px * 3 / 2;
        int selected = 0;
        double shownH = 0.0;   // the panel unrolls to its height
        SDL_Rect panel = {};   // hit testing uses the last rendered frame
        Uint32 lastTick = SDL_GetTicks();
        int mouseX = 0, mouseY = 0;
        PadMouse::GetState(&mouseX, &mouseY);
        bool pointer = false;

        auto rowOf = [&](RowKind kind) { for (int i = 0; i < (int)rows.size(); ++i) if (rows[i].kind == kind) return i; return 0; };
        // Back from a list to its item in the menu
        auto closePage = [&]()
        {
            const RowKind owner = (RowKind)page;
            page = -1;
            build();
            selected = rowOf(owner);
        };
        auto step = [&](int by)
        {
            const int n = (int)rows.size();
            do selected = (selected + by + n) % n; while (!rows[selected].enabled);
        };
        auto rowAt = [&](int x, int y)   // -1: beside the panel, -2: on it, but on no row
        {
            if (x < panel.x || x >= panel.x + panel.w || y < panel.y || y >= panel.y + panel.h) return -1;
            const int offset = y - panel.y - pad;
            const int i = offset / rowH;
            return offset >= 0 && pad + (i + 1) * rowH <= panel.h &&
                   i < (int)rows.size() && rows[i].enabled ? i : -2;
        };

        SDL_BlendMode prevBlend = SDL_BLENDMODE_NONE;
        SDL_GetRenderDrawBlendMode(r, &prevBlend);
        BlockingInput::Reset();
        for (bool done = false; !done; )
        {
            WATCH_FRAME();   // (a paused movie is not a stall)
            const int in = BlockingInput::Poll();
            if (in & BlockingInput::Quit) { result.action = Abort; break; }
            if (in & BlockingInput::Up) step(-1);
            if (in & BlockingInput::Down) step(1);

            bool accept = (in & BlockingInput::Accept) != 0;
            float tapX = 0.0f, tapY = 0.0f;
            if (BlockingInput::TakeTap(tapX, tapY))
            {
                const int hit = rowAt((int)(tapX * paint.w), (int)(tapY * paint.h));
                if (hit == -1) break;
                accept = hit >= 0;
                if (accept) selected = hit;
            }
            if (in & BlockingInput::Start) break;
            if (in & BlockingInput::Back)
            {
                if (page < 0) break;
                closePage();
                accept = false;
            }

            if (accept && rows[selected].enabled)
            {
                const Row row = rows[selected];
                switch (row.kind)
                {
                    case RowSkip:
                        result.action = Skip;
                        done = true;
                        break;
                    case RowAudio:
                    case RowSubLanguage:
                        page = row.kind;
                        build();
                        selected = 1;   // (under the title)
                        for (int i = 0; i < (int)rows.size(); ++i) if (rows[i].current) selected = i;
                        break;
                    case RowAudioChoice:
                        if (!audio[row.choice].current)
                        {
                            result.audioLanguage = audio[row.choice].code;
                            done = true;
                        }
                        else closePage();
                        break;
                    case RowSubtitles:
                        Subtitles::SetEnabled(!Subtitles::IsEnabled());
                        refreshSubtitles();
                        build();
                        selected = rowOf(RowSubtitles);
                        break;
                    case RowSubChoice:
                        if (!subs[row.choice].current) GameLanguages::Set("subtitles", subs[row.choice].code);
                        refreshSubtitles();
                        closePage();
                        break;
                    case RowBack:
                        closePage();
                        break;
                    case RowTitle:
                        break;
                }
                if (done) break;
            }

            // ---- draw
            const Uint32 now = SDL_GetTicks();
            const double fullH = (double)rows.size() * rowH + 2 * pad;
            const double move = (now - lastTick) * paint.h / 500.0;
            lastTick = now;
            shownH = shownH < fullH ? std::min(fullH, shownH + move) : std::max(fullH, shownH - move);
            // (as wide as the widest text so far: it does not jump about)
            for (const Row& row : rows)
                panel.w = std::max(panel.w, paint.Width(row.text) + 2 * pad + indent * 2);
            panel.w = std::min(panel.w, paint.w);
            panel.h = (int)shownH;
            panel.x = (paint.w - panel.w) / 2;
            panel.y = std::max(0, (paint.h - panel.h) / 2);

            Subtitles::SeekTrack(positionMs);
            drawPicture();
            SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(r, 20, 12, 4, 215);
            SDL_RenderFillRect(r, &panel);
            SDL_SetRenderDrawColor(r, kGold.r, kGold.g, kGold.b, 255);
            SDL_RenderDrawRect(r, &panel);
            for (int i = 0; i < (int)rows.size(); ++i)
            {
                const Row& row = rows[i];
                const int y = panel.y + pad + i * rowH;
                if (y + rowH > panel.y + panel.h) break;   // (not unrolled yet)
                if (i == selected)
                {
                    SDL_Rect bar = { panel.x + 2, y, panel.w - 4, rowH };
                    SDL_SetRenderDrawColor(r, kGold.r, kGold.g, kGold.b, 60);
                    SDL_RenderFillRect(r, &bar);
                }
                const SDL_Color c = row.kind == RowTitle ? kTitle : !row.enabled ? kDim : i == selected ? kSelected : kGold;
                const int middle = y + rowH / 2;
                const int x = panel.x + (panel.w - paint.Width(row.text)) / 2;
                paint.Draw(row.text, c, x, middle);
                if (row.list) paint.Arrow(panel.x + panel.w - pad - paint.px / 2, middle, c);
                if (row.current)
                {
                    const int dot = std::max(3, paint.px / 4);
                    SDL_Rect mark = { x - dot * 2, middle - dot / 2, dot, dot };
                    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, 255);
                    SDL_RenderFillRect(r, &mark);
                }
            }
            SDL_SetRenderDrawBlendMode(r, prevBlend);

            // The sword cursor once a mouse (or the right stick) moves
            if (pointer) RaceUi::DrawMenuCursor(r);
            else PadMouse::UpdatePosition();
            int mx = 0, my = 0;
            PadMouse::GetState(&mx, &my);
            if (mx != mouseX || my != mouseY)
            {
                pointer = true;
                mouseX = mx;
                mouseY = my;
                int ww = 0, wh = 0;
                if (g_pApp && g_pApp->GetWindow()) SDL_GetWindowSize(g_pApp->GetWindow(), &ww, &wh);
                if (ww > 0 && wh > 0)
                {
                    const int hit = rowAt(mx * paint.w / ww, my * paint.h / wh);
                    if (hit >= 0) selected = hit;
                }
            }

            CrtEffect::BeforePresent(r);
            SDL_RenderPresent(r);
            SecondScreen::MirrorNow();   // (3DS: the menu on the touch screen)
            SDL_Delay(10);
        }
        SecondScreen::MirrorEnd();
        SDL_SetRenderDrawBlendMode(r, prevBlend);
        BlockingInput::Reset();   // (the closing press is not the movie's)
        return result;
    }

    void ShowLoading(SDL_Renderer* r)
    {
        Painter paint(r);
        SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
        SDL_RenderClear(r);
        if (paint.font)
        {
            const std::string text = Lang::Tr("Wczytywanie...", "Loading...");
            paint.Draw(text, kGold, (paint.w - paint.Width(text)) / 2, paint.h / 2);
        }
        CrtEffect::BeforePresent(r);
        SDL_RenderPresent(r);
    }
}

#endif
