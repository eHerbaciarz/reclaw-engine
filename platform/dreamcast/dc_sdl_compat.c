/* Dreamcast: GPF's SDL2 port has no SDL_TryLockMutex (the second-screen code
   of the engine uses it). Blocking is fine there: the Dreamcast has no second
   screen and the lock is never held for long. */
#include <SDL2/SDL_mutex.h>

int SDL_TryLockMutex(SDL_mutex *mutex)
{
    return SDL_LockMutex(mutex);
}

/* Dreamcast: the KallistiOS threads of GPF's SDL2 port have no
   SDL_SYS_DetachThread, which SDL_DetachThread calls (the engine detaches its
   save, log and watchdog threads). With current KallistiOS the port's own
   threads are used instead of pthreads and the link failed. A thread to be
   detached is still running (SDL waits for one that has ended): thd_detach
   frees it when it ends. Weak, so SDL's own (pthreads) wins if it is there.
   The handle is the second member of SDL's struct SDL_Thread
   (src/thread/SDL_thread_c.h), a kthread_t* (thread/dreamcast/SDL_systhread_c.h). */
#include <SDL2/SDL_thread.h>
#include <kos/thread.h>

struct ReclawSdlThreadHead
{
    SDL_threadID threadid;
    kthread_t* handle;
};

__attribute__((weak)) void SDL_SYS_DetachThread(SDL_Thread* thread)
{
    if (thread) thd_detach(((struct ReclawSdlThreadHead*)thread)->handle);
}
