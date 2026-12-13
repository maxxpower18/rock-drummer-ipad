// Small deterministic random generator (splitmix64). Deterministic output means
// the same Part always plays the same way at the same bar, so loops and
// re-renders are consistent.
#pragma once

#include <cstdint>

namespace rd
{

inline uint64_t mix64 (uint64_t z)
{
    z += 0x9E3779B97F4A7C15ULL;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

inline uint64_t hashCombine (uint64_t a, uint64_t b)
{
    return mix64 (a * 0x100000001B3ULL ^ mix64 (b));
}

struct Rng
{
    explicit Rng (uint64_t seed) : state (seed) {}

    uint64_t next()
    {
        state += 0x9E3779B97F4A7C15ULL;
        uint64_t z = state;
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
        return z ^ (z >> 31);
    }

    float uniform() { return (float) (next() >> 40) * (1.0f / 16777216.0f); } // [0,1)
    bool chance (float p) { return uniform() < p; }
    int range (int n) { return n <= 0 ? 0 : (int) (next() % (uint64_t) n); }

    // Roughly normal, mean 0, sd ~1 (sum of uniforms), bounded to about +-2.6
    float gauss()
    {
        float s = uniform() + uniform() + uniform() + uniform();
        return (s - 2.0f) * 1.732f;
    }

    uint64_t state;
};

} // namespace rd
