#include "rvelapch.h"
#include "Time.h"
#include <thread>
#include <chrono>

using namespace rv;

namespace {
    const auto s_StartTime = std::chrono::steady_clock::now();
}

float Time::deltaTime = 0.0f;
double Time::lastFrameTime = 0.0;
float Time::fps = 0.0f;
float Time::timeScale = 1.0f;
float Time::fixedDeltaTime = 1.0f / 60.0f;
float Time::fixedTimeAccumulator = 0.0f;
double Time::lastFpsUpdateTime = 0.0;
int Time::maxFPS = 0;
int Time::fpsUpdateTime = 10;
int Time::frameCount = 0;

double Time::GetCurrentTime() noexcept
{
    auto now = std::chrono::steady_clock::now();
    return std::chrono::duration<double>(now - s_StartTime).count();
}

void Time::Update() noexcept
{
    double currentFrameTime = GetCurrentTime();
    const double frameTimeTarget = (maxFPS <= 0) ? 0.0 : (1.0 / static_cast<double>(maxFPS));

    double timeElapsed = currentFrameTime - lastFrameTime;

    if (frameTimeTarget > 0.0 && timeElapsed < frameTimeTarget)
    {
        double remaining = frameTimeTarget - timeElapsed;
        while (remaining > 0.0015)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            currentFrameTime = GetCurrentTime();
            timeElapsed = currentFrameTime - lastFrameTime;
            remaining = frameTimeTarget - timeElapsed;
        }

        while (timeElapsed < frameTimeTarget)
        {
            std::this_thread::yield();
            currentFrameTime = GetCurrentTime();
            timeElapsed = currentFrameTime - lastFrameTime;
        }
    }

    deltaTime = static_cast<float>(currentFrameTime - lastFrameTime);
    if (deltaTime > 0.25f)
    {
        deltaTime = 0.25f;
    }

    lastFrameTime = currentFrameTime;

    frameCount++;
    const double fpsUpdateInterval = static_cast<double>(fpsUpdateTime) / 1000.0;
    if (currentFrameTime - lastFpsUpdateTime >= fpsUpdateInterval)
    {
        fps = static_cast<float>(frameCount / (currentFrameTime - lastFpsUpdateTime));
        frameCount = 0;
        lastFpsUpdateTime = currentFrameTime;
    }

    fixedTimeAccumulator += deltaTime;

    const float maxAccumulator = fixedDeltaTime * 5.0f;
    if (fixedTimeAccumulator > maxAccumulator)
    {
        fixedTimeAccumulator = maxAccumulator;
    }
}
