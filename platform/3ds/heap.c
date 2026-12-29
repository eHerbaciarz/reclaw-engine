#include <3ds.h>

// libctru calls __system_allocateHeaps before main() and before the C/C++
// heap exists. Wrap that call so the library still performs the allocation,
// but never ask it for the fixed 56 MiB on a low-memory process (issue #4).
extern u32 __ctru_linear_heap_size;
extern void __real___system_allocateHeaps(void);

void __wrap___system_allocateHeaps(void)
{
    const u32 preferredLinear = 56u * 1024 * 1024;
    const u32 minimumNormal = 24u * 1024 * 1024;
    Handle limit = 0;
    s64 maximum = 0, committed = 0;
    ResourceLimitType type = RESLIMIT_COMMIT;

    // Zero lets libctru split the remaining memory automatically. This is
    // also the fallback if querying the process limit fails.
    __ctru_linear_heap_size = 0;
    if (R_SUCCEEDED(svcGetResourceLimit(&limit, CUR_PROCESS_HANDLE))) {
        Result maxResult = svcGetResourceLimitLimitValues(&maximum, limit, &type, 1);
        Result usedResult = svcGetResourceLimitCurrentValues(&committed, limit, &type, 1);
        svcCloseHandle(limit);
        if (R_SUCCEEDED(maxResult) && R_SUCCEEDED(usedResult) &&
            maximum >= committed && maximum - committed >= (s64)preferredLinear + minimumNormal) {
            __ctru_linear_heap_size = preferredLinear;
        }
    }
    __real___system_allocateHeaps();
}
