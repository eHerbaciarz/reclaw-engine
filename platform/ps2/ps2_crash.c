// ReClaw PS2: CPU errors written to reclaw.log.
//
// Level 1 stops at random moments (while loading, while playing): the PCSX2
// window stays open with no picture, nothing in reclaw.log or emulog.txt.
// A bad pointer that is not a TLB miss (address error, bus error, reserved
// instruction, trap - e.g. an integer division by zero) goes to the BIOS's
// default handler, which just spins: the game freezes without a word.
//
// ps2sdk's eedebug takes the level 1 exceptions. The handler (kernel mode, on
// eedebug's own stack, no file I/O possible) copies the registers and sends
// the thread on to ReclawCrashReport, on a stack of its own, which writes them
// to the log (the program counter maps to a function with addr2line on the
// ELF from the CI artifacts) and then sleeps forever.
#include <kernel.h>
#include <ee_debug.h>
#include <stdio.h>
#include <sio.h>
#include <SDL2/SDL_log.h>

static volatile u32 s_Epc, s_BadVAddr, s_Cause, s_Ra, s_Sp, s_Status;
static volatile int s_Reported = 0;
static u128 s_ReportStack[4096 / 16] __attribute__((aligned(128)));

extern void ReclawLogWhere(const char* what);   // ps2_new.cpp

static const char* ExcName(int code)
{
    switch (code)
    {
        case 1: return "TLB modified";
        case 2: return "TLB miss (load/fetch)";
        case 3: return "TLB miss (store)";
        case 4: return "address error (load/fetch)";
        case 5: return "address error (store)";
        case 6: return "bus error (fetch)";
        case 7: return "bus error (data)";
        case 10: return "reserved instruction";
        case 11: return "coprocessor unusable";
        case 12: return "overflow";
        case 13: return "trap (division by zero?)";
        default: return "?";
    }
}

static void ReclawCrashReport(void)
{
    char what[240];
    const int code = (int)((s_Cause >> 2) & 0x1F);
    snprintf(what, sizeof(what),
             "CPU exception %d %s at pc 0x%08x (in branch delay: %s), address 0x%08x, ra 0x%08x, sp 0x%08x",
             code, ExcName(code), (unsigned)s_Epc, (s_Cause & 0x80000000u) ? "yes" : "no",
             (unsigned)s_BadVAddr, (unsigned)s_Ra, (unsigned)s_Sp);
    sio_puts(what);   // PCSX2's log, even if the IOP (reclaw.log) is stuck
    ReclawLogWhere(what);
    SDL_Log("ERROR: the game is stopped (map pc/ra to functions: addr2line -f -C -e reclaw.elf 0x...)");
    for (;;) SleepThread();
}

static int ReclawExceptionHandler(EE_RegFrame* frame)
{
    if (s_Reported++)
    {
        // a second error (e.g. in the report itself): stop here
        for (;;) {}
    }
    s_Epc = frame->epc;
    s_BadVAddr = frame->badvaddr;
    s_Cause = frame->cause;
    s_Ra = frame->ra[0];
    s_Sp = frame->sp[0];
    s_Status = frame->status;
    // back to user code, in ReclawCrashReport on its own stack
    frame->epc = (u32)&ReclawCrashReport;
    frame->sp[0] = (u32)((u8*)s_ReportStack + sizeof(s_ReportStack) - 64);
    frame->sp[1] = frame->sp[2] = frame->sp[3] = 0;
    return 0;
}

// The watchdog thread above the main thread (priority 1): priority 0, the
// highest (shared with ps2sdk's kernel top thread; the watchdog sleeps 1 s at
// a time).
void ReclawRaiseThreadToTop(void)
{
    ChangeThreadPriority(GetThreadId(), 0);
}

void ReclawInstallCrashHandler(void)
{
    static const int codes[] = { 1, 2, 3, 4, 5, 6, 7, 10, 11, 12, 13 };
    unsigned i;
    sio_puts("ReClaw: EE serial log on (watchdog and CPU errors also go here)");
    if (ee_dbg_install(1) != 0) return;
    for (i = 0; i < sizeof(codes) / sizeof(codes[0]); ++i)
        ee_dbg_set_level1_handler(codes[i], &ReclawExceptionHandler);
}
