#include <cstdint>
#include <cstdlib>

// Match the Linux route recordings for autoplay on MinGW only.
extern "C" int __real_rand();
extern "C" void __real_srand(unsigned);

namespace {
// Degree-31 additive generator with a lag of three and 310 warm-up draws.
// The recorded enemy and attack choices use the full 31-bit result.
struct RouteRandom {
    uint32_t words[31];
    unsigned cursor;
    int next() {
        const unsigned lag = (cursor + 28) % 31;
        words[cursor] += words[lag];
        const int value = static_cast<int>(words[cursor] >> 1);
        cursor = (cursor + 1) % 31;
        return value;
    }
    void reset(unsigned seed) {
        words[0] = seed ? seed : 1;
        int64_t value = static_cast<int32_t>(words[0]);
        for (int i = 1; i < 31; ++i) {
            value = (16807 * value) % 2147483647;
            if (value < 0) value += 2147483647;
            words[i] = static_cast<uint32_t>(value);
        }
        cursor = 3;
        for (int i = 0; i < 310; ++i) next();
    }
    RouteRandom() { reset(1); }
};
RouteRandom& generator() {
    static RouteRandom rng;
    return rng;
}
bool replay() {
    static const bool enabled = [] {
        const char* path = std::getenv("RECLAW_AUTOPLAY");
        return path && *path;
    }();
    return enabled;
}
}
extern "C" int __wrap_rand() {
    return replay() ? generator().next() : __real_rand();
}
extern "C" void __wrap_srand(unsigned seed) {
    if (replay()) generator().reset(seed);
    else __real_srand(seed);
}
