#include "VideoMode.h"

#include <SDL2/SDL.h>

#include <string>
#include <vector>

#if defined(RECLAW_PS2) || defined(RECLAW_DREAMCAST)
#define RECLAW_TV_MODES 1
#include "../Logger/Logger.h"
#include "../Race/RaceUi.h"
#include "../UserInterface/Lang.h"
#include "../Util/PortSettings.h"
#include "../Util/StringUtil.h"
#include "Platform.h"
#endif

#if defined(RECLAW_PS2)
// SDL's PS2 renderer (platform/deps/patches/SDL-ps2-video-mode.patch)
extern "C" int SDL_PS2_SetVideoMode(SDL_Renderer* renderer, int mode);
extern "C" Uint32 SDL_PS2_GetVblankCount(void);
extern "C" int SDL_PS2_IsPal(SDL_Renderer* renderer);
#elif defined(RECLAW_DREAMCAST)
#include <dc/pvr.h>
#include <dc/video.h>
// SDL's Dreamcast video driver (GPF/SDL2): its question "50 or 60 Hz?" at the start
extern "C" void SDL_DC_ShowAskHz(SDL_bool value);
extern "C" void SDL_DC_Default60Hz(SDL_bool value);
#endif

namespace VideoMode
{
#if defined(RECLAW_TV_MODES)
    namespace
    {
        int s_Half = -1;        // the saved setting, read once (asked every frame)
        Pacer s_Pacer;

        Mode Saved()
        {
            const int m = PortSettings::GetInt("video_mode", Auto);
            return m >= Auto && m <= P480 ? (Mode)m : Auto;
        }

        unsigned VblankCount()
        {
#if defined(RECLAW_PS2)
            return SDL_PS2_GetVblankCount();
#else
            return (unsigned)pvr_get_vbl_count();
#endif
        }

        // Dreamcast with a VGA cable: always 480p, 60 Hz
        bool VgaCable()
        {
#if defined(RECLAW_DREAMCAST)
            return vid_check_cable() == CT_VGA;
#else
            return false;
#endif
        }

        std::vector<Mode> Choices()
        {
#if defined(RECLAW_PS2)
            return { Auto, Hz50, Hz60, P480 };
#else
            if (VgaCable()) return {};
            // (no Auto: there it is the question at the start, not a picture)
            return { Hz50, Hz60 };
#endif
        }

        std::string Name(Mode m)
        {
            switch (m)
            {
                case Hz50: return "PAL 50 HZ";
                case Hz60: return "NTSC 60 HZ";
                case P480: return "480P 60 HZ";
                default: return Lang::Tr("Automatycznie", "Automatic");
            }
        }

        // The mode on the screen now (Dreamcast, Auto: as answered at the start)
        Mode Current()
        {
#if defined(RECLAW_DREAMCAST)
            return (vid_mode->flags & VID_PAL) ? Hz50 : Hz60;
#else
            return Saved();
#endif
        }

        bool Apply(SDL_Renderer* pRenderer, Mode m)
        {
            LOG_WARNING("TV picture: " + Name(m));
            s_Pacer = Pacer();
#if defined(RECLAW_PS2)
            if (SDL_PS2_SetVideoMode(pRenderer, m) == 0) return true;
            LOG_ERROR("TV picture not changed: " + std::string(SDL_GetError()));
            return false;
#else
            // The same 640x480 picture and video memory, other TV timings; the
            // frame being drawn is finished first.
            (void)pRenderer;
            pvr_wait_render_done();
            vid_waitvbl();
            vid_set_mode(m == Hz50 ? DM_640x480_PAL_IL : DM_640x480, vid_mode->pm);
            return Current() == m;
#endif
        }

        // "Keep this picture?" - back to the old one after 10 s without an answer
        bool Confirm(SDL_Renderer* pRenderer, Mode m)
        {
            const Uint32 start = SDL_GetTicks();
            RaceUi::ListScreen s;
            s.title = Lang::Tr("Zachować ten obraz?", "Keep this picture?");
            s.items = { Lang::Tr("Przywróć poprzedni", "Restore the old one"), Lang::Tr("Zachowaj", "Keep") };
            s.footer = { Name(m), "" };
            s.tick = [start](RaceUi::ListScreen& screen) {
                const int left = 10 - (int)((SDL_GetTicks() - start) / 1000);
                if (left <= 0) return 0;
                screen.footer[1] = std::string(Lang::Tr("Poprzedni wróci sam za ", "The old one comes back in ")) + ToStr(left) + " s";
                return -2;
            };
            return RaceUi::Run(pRenderer, s) == 1;
        }
    }

    bool Supported() { return true; }

    bool HalfRate()
    {
        if (s_Half < 0) s_Half = PortSettings::GetInt("half_frame_rate", 0) != 0 ? 1 : 0;
        return s_Half == 1;
    }

    void BeforeWindow()
    {
        const Mode m = Saved();
#if defined(RECLAW_PS2)
        SDL_SetHint("RECLAW_PS2_VIDEO_MODE", ToStr((int)m).c_str());
        // A frame that is late is shown at once, not at the next refresh: the
        // logic runs in every other frame, and that one a little too long made
        // 60 (50) frames a second 40. dynamic_vsync=0 in port_settings.txt:
        // always wait (no tear in a late frame).
        SDL_SetHint(SDL_HINT_PS2_DYNAMIC_VSYNC, PortSettings::GetInt("dynamic_vsync", 1) != 0 ? "1" : "0");
#else
        if (m != Auto)
        {
            SDL_DC_ShowAskHz(SDL_FALSE);
            SDL_DC_Default60Hz(m == Hz50 ? SDL_FALSE : SDL_TRUE);
        }
#endif
        LOG_WARNING("TV picture: " + Name(m) + (HalfRate() ? ", half frame rate" : ""));
    }

    void RunMenu(SDL_Renderer* pRenderer)
    {
        int selected = 0;
        for (;;)
        {
            const std::vector<Mode> modes = Choices();
            const Mode now = Current();
            RaceUi::ListScreen s;
            s.title = Lang::Tr("Obraz TV", "TV picture");
            for (Mode m : modes) s.items.push_back(m == now ? "> " + Name(m) + " <" : Name(m));
            s.items.push_back(HalfRate() ? Lang::Tr("Płynność: połowa klatek", "Frame rate: half")
                                         : Lang::Tr("Płynność: pełna", "Frame rate: full"));
            s.selected = selected;
            s.footer.push_back(Lang::Tr("Szybkość gry jest zawsze taka sama.", "The game always runs at the same speed."));
#if defined(RECLAW_PS2)
            s.footer.push_back(Lang::Tr("480P: tylko przez kabel component.", "480P: component cable only."));
#else
            if (modes.empty()) s.footer.push_back(Lang::Tr("Kabel VGA: zawsze 480P, 60 HZ.", "VGA cable: always 480P, 60 HZ."));
#endif
            s.footer.push_back(std::string(Platform::BackButtonName()) + Lang::Tr(" - wróć", " - back"));
            const int choice = RaceUi::Run(pRenderer, s);
            if (choice < 0) return;
            selected = choice;
            if (choice >= (int)modes.size())
            {
                s_Half = HalfRate() ? 0 : 1;
                s_Pacer = Pacer();
                PortSettings::SetInt("half_frame_rate", s_Half);
                LOG_WARNING(std::string("Frame rate: ") + (s_Half ? "half" : "full"));
                continue;
            }
            const Mode wanted = modes[choice];
            if (wanted == now) continue;
            if (Apply(pRenderer, wanted) && Confirm(pRenderer, wanted))
                PortSettings::SetInt("video_mode", wanted);
            else
                Apply(pRenderer, now);
        }
    }

    void PaceFrame()
    {
        if (!HalfRate()) return;
        while (s_Pacer.Wait(VblankCount(), 2) > 0) SDL_Delay(1);
        s_Pacer.Shown(2);
    }

    int MaxStepsPerFrame(SDL_Renderer* pRenderer)
    {
#if defined(RECLAW_PS2)
        const bool pal = SDL_PS2_IsPal(pRenderer) != 0;
#else
        (void)pRenderer;
        const bool pal = Current() == Hz50;
#endif
        return pal || HalfRate() ? 4 : 3;
    }
#else
    bool Supported() { return false; }
    void BeforeWindow() {}
    void RunMenu(SDL_Renderer*) {}
    void PaceFrame() {}
    bool HalfRate() { return false; }
    int MaxStepsPerFrame(SDL_Renderer*) { return 3; }
#endif
}
