#pragma once

namespace rv {

class Time
{
public:
    static void Update() noexcept;

    inline static float GetDeltaTime() noexcept
    {
        return static_cast<float>(deltaTime);
    }

    inline static float GetFixedDeltaTime() noexcept
    {
        return fixedDeltaTime;
    }

    inline static void SetFixedDeltaTime(float dt) noexcept
    {
        if (dt > 0.0f)
            fixedDeltaTime = dt;
    }

    inline static bool ShouldRunFixedUpdate() noexcept
    {
        return fixedTimeAccumulator >= fixedDeltaTime;
    }

    inline static void ConsumeFixedDeltaTime() noexcept
    {
        fixedTimeAccumulator -= fixedDeltaTime;
    }

    inline static float GetFixedTimeAccumulator() noexcept
    {
        return fixedTimeAccumulator;
    }

    inline static float GetFPS() noexcept
    {
        return fps;
    }

    inline static void SetTimeScale(float scale) noexcept
    {
        timeScale = scale;
    }

    inline static float GetTimeScale() noexcept
    {
        return timeScale;
    }

    inline static int GetMaxFPS() noexcept
    {
        return maxFPS;
    }

    inline static void SetMaxFPS(int maxFPS) noexcept
    {
        Time::maxFPS = maxFPS;
    }

    static double GetCurrentTime() noexcept;

    inline static void SetFPSUpdateTime(int fpsUpdateTimeAsMiliseconds)
    {
        fpsUpdateTime = fpsUpdateTimeAsMiliseconds;
    }

    inline static float GetInterpolationAlpha() noexcept
    {
        return fixedTimeAccumulator / fixedDeltaTime;
    }

private:
    static double lastFrameTime;
    static float deltaTime;
    static double lastFpsUpdateTime;
    static float timeScale;
    static float fps;
    static int maxFPS;
    static float fixedDeltaTime;
    static float fixedTimeAccumulator;
    static int frameCount;
    static int fpsUpdateTime;
};

}