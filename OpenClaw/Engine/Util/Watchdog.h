#pragma once
// ReClaw (PS2 / Dreamcast, with the startup trace): a watchdog thread. When
// no frame comes for 3 s (the game stopped without an error - PCSX2 shows
// nothing then) it writes to reclaw.log where the main loop stands: the
// phase, the actor being updated, the last file read.
#include <SDL2/SDL.h>
#include <cstring>
#include <cstdio>

#if defined(OPENCLAW_STARTUP_TRACE) && defined(RECLAW_LOWMEM)
#define RECLAW_WATCHDOG 1
#include "../Logger/Logger.h"
#if defined(RECLAW_PS2)
#include <sio.h>   // sio_puts: straight to the EE serial port (PCSX2's log), no IOP
extern "C" void ReclawRaiseThreadToTop(void);   // platform/ps2/ps2_crash.c
#endif

namespace Watchdog
{
    inline volatile Uint32 g_Frame = 0;
    inline const char* volatile g_Phase = "start";
    inline const char* volatile g_Actor = "";
    inline char g_File[96] = "";

    inline void Frame() { g_Frame = g_Frame + 1; }
    inline void Phase(const char* phase) { g_Phase = phase; }
    inline void Actor(const std::string& name)
    {
        // (not a copy: for each of hundreds of actors a step it took 6 % of
        // the time on the Dreamcast; read only when the game hangs)
        g_Actor = name.c_str();
    }
    inline void File(const std::string& name)
    {
        strncpy(g_File, name.c_str(), sizeof(g_File) - 1);
    }

    // reclaw.log goes through the IOP (host: file I/O). If the IOP hangs,
    // that write hangs too - so on the PS2 the line also goes to the EE
    // serial port, which PCSX2 shows in its log window / emulog.txt.
    inline void Emit(const char* line)
    {
#if defined(RECLAW_PS2)
        sio_puts(line);
#endif
        LOG_WARNING(line);
    }

    inline int Run(void*)
    {
        // (above the game's thread: it runs even if that one spins)
#if defined(RECLAW_PS2)
        // The PS2 main thread runs at priority 1 and SDL's "high" is 32 -
        // lower: the watchdog only ran when the game waited, never when it
        // was stuck in a loop (no "ReClaw alive" during play).
        ReclawRaiseThreadToTop();
#else
        SDL_SetThreadPriority(SDL_THREAD_PRIORITY_HIGH);
#endif
        Uint32 last = g_Frame;
        int still = 0;
        bool reported = false;
        int ticks = 0;
        for (;;)
        {
            SDL_Delay(1000);
            const Uint32 frame = g_Frame;
#if defined(RECLAW_PS2)
            // a sign of life every 20 s, serial port only: in PCSX2's log
            // the last one shows when the EE was still running
            if (++ticks % 20 == 0)
            {
                char alive[200];
                snprintf(alive, sizeof(alive), "ReClaw alive: frame %u, main loop in \"%s\", last file \"%s\"",
                         (unsigned)frame, (const char*)g_Phase, g_File);
                sio_puts(alive);
            }
#else
            (void)ticks;
#endif
            if (frame != last)
            {
                last = frame;
                still = 0;
                reported = false;
                continue;
            }
            if (++still >= 3 && !reported)
            {
                char line[256];
                snprintf(line, sizeof(line), "WATCHDOG: no frame for %d s - main loop in \"%s\", last actor updated \"%.47s\", last file read \"%s\"",
                         still, (const char*)g_Phase, (const char*)g_Actor, g_File);
                Emit(line);
                reported = true;
            }
            else if (reported && still % 10 == 0)
            {
                char line[160];
                snprintf(line, sizeof(line), "WATCHDOG: still no frame (%d s), \"%s\"", still, (const char*)g_Phase);
                Emit(line);
            }
        }
        return 0;
    }

    inline void Start()
    {
        static bool s_Started = false;
        if (s_Started) return;
        s_Started = true;
        if (SDL_Thread* t = SDL_CreateThreadWithStackSize(&Run, "Watchdog", 16 * 1024, nullptr))
        {
            SDL_DetachThread(t);
        }
    }
}
#define WATCH_FRAME() Watchdog::Frame()
#define WATCH_PHASE(p) Watchdog::Phase(p)
#define WATCH_ACTOR(n) Watchdog::Actor(n)
#define WATCH_FILE(n) Watchdog::File(n)
#else
#define WATCH_FRAME() do {} while (0)
#define WATCH_PHASE(p) do {} while (0)
#define WATCH_ACTOR(n) do {} while (0)
#define WATCH_FILE(n) do {} while (0)
#endif
