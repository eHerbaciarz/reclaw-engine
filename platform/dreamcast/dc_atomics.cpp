// Dreamcast: the toolchain's libstdc++ counts shared_ptr references under a
// mutex (it was made without atomic operations for the SH-4): lock, wake,
// unlock at every copy - 40000 a second in a level, a quarter of all the
// processor time. One core: interrupts off for the few instructions is enough.
// These replace libstdc++'s (the linker takes the program's own first).
#include <ext/atomicity.h>
#include <arch/irq.h>

namespace __gnu_cxx
{
    _Atomic_word __exchange_and_add(volatile _Atomic_word* mem, int val) throw()
    {
        const irq_mask_t old = irq_disable();
        const _Atomic_word result = *mem;
        *mem = result + val;
        irq_restore(old);
        return result;
    }

    void __atomic_add(volatile _Atomic_word* mem, int val) throw()
    {
        const irq_mask_t old = irq_disable();
        *mem += val;
        irq_restore(old);
    }
}
