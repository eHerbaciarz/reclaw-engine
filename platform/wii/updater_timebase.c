#include <stdint.h>

// The pinned Wii mbedTLS package was compiled against the older libogc
// gettime() ABI. Modern libogc inlines the PowerPC timebase read instead.
// Export the old symbol, weak so a native SDK implementation takes precedence.
__attribute__((weak)) uint64_t gettime(void)
{
    uint32_t high, low, check;
    do
    {
        __asm__ volatile ("mftbu %0" : "=r"(high));
        __asm__ volatile ("mftb %0" : "=r"(low));
        __asm__ volatile ("mftbu %0" : "=r"(check));
    } while (high != check);
    return ((uint64_t)high << 32) | low;
}
