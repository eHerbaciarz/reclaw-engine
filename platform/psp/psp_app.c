/* PSP: memory and stack of the program (read by pspsdk's start-up code; the
   module info and the HOME button's exit callback are SDL2main's).
   Heap: everything the system gives (PSP-2000 and later: ~52 MB with
   MEMSIZE=1 in PARAM.SFO; PSP-1000: ~24 MB) but 3 MB, left for the threads'
   stacks (SDL's sound, the save and log threads). */
#include <pspkernel.h>
#include <pspthreadman.h>

PSP_HEAP_SIZE_KB(-3072);
PSP_MAIN_THREAD_STACK_SIZE_KB(512);
