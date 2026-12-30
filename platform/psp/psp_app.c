/* PSP: memory and stack of the program (read by pspsdk's start-up code; the
   module info and the HOME button's exit callback are SDL2main's).
   Heap: everything the system gives (PSP-2000 and later: ~52 MB with
   MEMSIZE=1 in PARAM.SFO; PSP-1000: ~24 MB) but 3 MB, left for the threads'
   stacks (SDL's sound, the save and log threads). */
#include <pspkernel.h>
#include <pspthreadman.h>
#include <pspiofilemgr.h>
#include <string.h>

// The ordinary log opens after SDL and directory discovery. Use native I/O
// in the standard install folder even if the working directory is wrong.
void ReclawBootMark(const char *step)
{
    static int started;
    SceUID fd = sceIoOpen("ms0:/PSP/GAME/RECLAW/reclaw_boot.txt",
                         PSP_O_WRONLY | PSP_O_CREAT | (started ? PSP_O_APPEND : PSP_O_TRUNC), 0777);
    if (fd < 0) return;
    started = 1;
    sceIoWrite(fd, step, strlen(step));
    sceIoWrite(fd, "\n", 1);
    sceIoClose(fd);
}

__attribute__((constructor(200))) static void recordPspBoot(void)
{
    ReclawBootMark("1 PSP runtime");
}

PSP_HEAP_SIZE_KB(-3072);
PSP_MAIN_THREAD_STACK_SIZE_KB(512);
