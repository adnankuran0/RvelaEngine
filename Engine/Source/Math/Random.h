#pragma once

#include <random>

namespace rv::math {

inline float RandomFloat(float min, float max)
{
    if (min >= max) return min;
    thread_local std::mt19937 rng{ std::random_device{}() };
    std::uniform_real_distribution<float> dist(min, max);
    return dist(rng);
}

inline int RandomInt(int min, int max)
{
    if (min >= max) return min;
    thread_local std::mt19937 rng{ std::random_device{}() };
    std::uniform_int_distribution<int> dist(min, max);
    return dist(rng);
}

}
