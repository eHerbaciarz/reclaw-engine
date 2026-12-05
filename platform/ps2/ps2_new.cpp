// ReClaw PS2: operator new that writes the size of a request it cannot meet
// (with how much of the heap is in use), then throws std::bad_alloc as usual.
#include <cstdlib>
#include <new>
#include <malloc.h>
#include <SDL2/SDL_log.h>

static void* ReclawNew(std::size_t n)
{
    if (n == 0) n = 1;
    if (void* p = std::malloc(n)) return p;
    static int s_Count = 0;
    if (s_Count++ < 5)
    {
        const struct mallinfo mi = mallinfo();
        SDL_Log("ERROR: out of memory: new of %u bytes (heap in use %d KB, arena %d KB)",
                (unsigned)n, (int)(mi.uordblks / 1024), (int)(mi.arena / 1024));
    }
    throw std::bad_alloc();
}

void* operator new(std::size_t n) { return ReclawNew(n); }
void* operator new[](std::size_t n) { return ReclawNew(n); }
void* operator new(std::size_t n, const std::nothrow_t&) noexcept
{
    try { return ReclawNew(n); } catch (...) { return nullptr; }
}
void* operator new[](std::size_t n, const std::nothrow_t&) noexcept
{
    try { return ReclawNew(n); } catch (...) { return nullptr; }
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

// ---------------------------------------------------------------------------
// When the game ends without a CPU error (PCSX2 shows nothing, the game just
// stops - level 1 did twice): a failed assert (Box2D's b2Assert too) or an
// uncaught exception calls abort(), whose message goes to stderr, which the
// PS2 has nowhere. They are written to reclaw.log first, with where the main
// loop was (Util/Watchdog.h).
#include <cstdio>
#include <exception>
#include <typeinfo>
#include "../../OpenClaw/Engine/Util/Watchdog.h"

static void LogWhere(const char* what)
{
#if defined(RECLAW_WATCHDOG)
    SDL_Log("ERROR: %s - main loop in \"%s\", last actor updated \"%s\", last file read \"%s\"", what,
            (const char*)Watchdog::g_Phase, Watchdog::g_Actor, Watchdog::g_File);
#else
    SDL_Log("ERROR: %s", what);
#endif
}

extern "C" void __assert_func(const char* file, int line, const char* func, const char* expr)
{
    char what[320];
    snprintf(what, sizeof(what), "assert failed: \"%s\" in %s (%s:%d)", expr ? expr : "?", func ? func : "?",
             file ? file : "?", line);
    LogWhere(what);
    std::abort();
}

extern "C" void __assert(const char* file, int line, const char* expr)
{
    __assert_func(file, line, nullptr, expr);
}

static void ReclawTerminate()
{
    char what[320] = "uncaught exception";
    try
    {
        if (std::exception_ptr e = std::current_exception()) std::rethrow_exception(e);
    }
    catch (const std::exception& e)
    {
        snprintf(what, sizeof(what), "uncaught exception %s: %s", typeid(e).name(), e.what());
    }
    catch (...)
    {
        snprintf(what, sizeof(what), "uncaught exception (not a std::exception)");
    }
    LogWhere(what);
    std::abort();
}

static void ReclawAtExit()
{
    LogWhere("the game is ending (exit)");
}

namespace
{
    struct InstallEndHandlers
    {
        InstallEndHandlers()
        {
            std::set_terminate(&ReclawTerminate);
            std::atexit(&ReclawAtExit);
        }
    } s_InstallEndHandlers;
}
