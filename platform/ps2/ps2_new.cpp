// ReClaw PS2: operator new that writes the size of a request it cannot meet
// (with how much of the heap is in use), then throws std::bad_alloc as usual.
#include <cstdlib>
#include <new>
#include <malloc.h>
#include <SDL2/SDL_log.h>

static void* ReclawTryNew(std::size_t n, const char* kind)
{
    if (n == 0) n = 1;
    if (void* p = std::malloc(n)) return p;
    static int s_Count = 0;
    if (s_Count++ < 5)
    {
        const struct mallinfo mi = mallinfo();
        SDL_Log("ERROR: out of memory: %s of %u bytes (heap in use %d KB, arena %d KB)", kind,
                (unsigned)n, (int)(mi.uordblks / 1024), (int)(mi.arena / 1024));
    }
    return nullptr;
}

static void* ReclawNew(std::size_t n)
{
    if (void* p = ReclawTryNew(n, "new")) return p;
    throw std::bad_alloc();
}

void* operator new(std::size_t n) { return ReclawNew(n); }
void* operator new[](std::size_t n) { return ReclawNew(n); }
// nothrow: no throw/catch at all. A bad_alloc thrown here never reached the
// catch - the PS2 game ended ("# Restart" in PCSX2) every time memory ran out,
// even where the code checks for NULL (the map screen's 650 KB sound).
void* operator new(std::size_t n, const std::nothrow_t&) noexcept
{
    return ReclawTryNew(n, "new (nothrow)");
}
void* operator new[](std::size_t n, const std::nothrow_t&) noexcept
{
    return ReclawTryNew(n, "new[] (nothrow)");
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

extern "C" void ReclawLogWhere(const char* what) { LogWhere(what); }
extern "C" void ReclawInstallCrashHandler(void);   // ps2_crash.c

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
            ReclawInstallCrashHandler();
            std::set_terminate(&ReclawTerminate);
            std::atexit(&ReclawAtExit);
        }
    } s_InstallEndHandlers;
}

// ---------------------------------------------------------------------------
// malloc that fails in C code (SDL, gsKit, Box2D's block allocator, the WAV
// loader) returns NULL and the caller writes through it - the game dies with
// nothing in the log (level 1, ~2 minutes in, heap arena near its 26 MB
// ceiling). Linked with --wrap: every failed request is written to
// reclaw.log with the size, the heap state and where the main loop was.
#include <cstddef>
extern "C" {
void* __real_malloc(size_t n);
void* __real_calloc(size_t n, size_t s);
void* __real_realloc(void* p, size_t n);
void* __real_memalign(size_t a, size_t n);
}

static void LogFailedAlloc(const char* fn, size_t n)
{
    static volatile int s_Inside = 0;
    static int s_Count = 0;
    if (s_Inside || s_Count >= 10) return;
    s_Inside = 1;
    ++s_Count;
    const struct mallinfo mi = mallinfo();
    char what[200];
    snprintf(what, sizeof(what), "out of memory: %s of %u bytes failed (heap in use %d KB, arena %d KB)", fn,
             (unsigned)n, (int)(mi.uordblks / 1024), (int)(mi.arena / 1024));
    LogWhere(what);
    s_Inside = 0;
}

extern "C" void* __wrap_malloc(size_t n)
{
    void* p = __real_malloc(n);
    if (!p && n) LogFailedAlloc("malloc", n);
    return p;
}

extern "C" void* __wrap_calloc(size_t n, size_t s)
{
    void* p = __real_calloc(n, s);
    if (!p && n && s) LogFailedAlloc("calloc", n * s);
    return p;
}

extern "C" void* __wrap_realloc(void* old, size_t n)
{
    void* p = __real_realloc(old, n);
    if (!p && n) LogFailedAlloc("realloc", n);
    return p;
}

extern "C" void* __wrap_memalign(size_t a, size_t n)
{
    void* p = __real_memalign(a, n);
    if (!p && n) LogFailedAlloc("memalign", n);
    return p;
}
