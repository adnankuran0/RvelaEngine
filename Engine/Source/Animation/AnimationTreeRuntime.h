#pragma once
#include "Animation/AnimationTree.h"
#include <string>
#include <unordered_map>

namespace rv::Animation {

struct AnimLayerRuntime
{
    std::string currentStateName;
    float stateTime = 0.0f;
    float stateNormalizedTime = 0.0f;
    float stateDirection = 1.0f;

    std::string previousStateName;
    float previousStateTime = 0.0f;
    float previousStateNormalizedTime = 0.0f;
    float previousStateDirection = 1.0f;

    bool isTransitioning = false;
    float transitionDuration = 0.0f;
    float transitionElapsed = 0.0f;

    // < 0 means use layer's weightParamName or defaultWeight
    float layerWeightOverride = -1.0f;
    bool initialized = false;

    void Reset()
    {
        currentStateName.clear();
        stateTime = 0.0f;
        stateNormalizedTime = 0.0f;
        stateDirection = 1.0f;
        previousStateName.clear();
        previousStateTime = 0.0f;
        previousStateNormalizedTime = 0.0f;
        previousStateDirection = 1.0f;
        isTransitioning = false;
        transitionDuration = 0.0f;
        transitionElapsed = 0.0f;
        initialized = false;
    }
};

struct AnimationTreeRuntime
{
    std::unordered_map<std::string, float> floatParams;
    std::unordered_map<std::string, bool> boolParams;
    std::unordered_map<std::string, bool> triggers;

    AnimLayerRuntime baseLayer;
    AnimLayerRuntime overlayLayer;
    bool initialized = false;

    void Reset()
    {
        floatParams.clear();
        boolParams.clear();
        triggers.clear();
        baseLayer.Reset();
        overlayLayer.Reset();
        initialized = false;
    }

    void InitFromTree(const AnimationTree& tree)
    {
        Reset();
        for (const auto& p : tree.parameters)
        {
            if (p.type == AnimParamType::Float)
                floatParams[p.name] = p.defaultFloat;
            else if (p.type == AnimParamType::Bool)
                boolParams[p.name] = p.defaultBool;
            else if (p.type == AnimParamType::Trigger)
                triggers[p.name] = false;
        }

        if (!tree.baseLayer.entryState.empty())
            baseLayer.currentStateName = tree.baseLayer.entryState;
        else if (!tree.baseLayer.states.empty())
            baseLayer.currentStateName = tree.baseLayer.states.front().name;
        baseLayer.initialized = true;

        if (!tree.overlayLayer.entryState.empty())
            overlayLayer.currentStateName = tree.overlayLayer.entryState;
        else if (!tree.overlayLayer.states.empty())
            overlayLayer.currentStateName = tree.overlayLayer.states.front().name;
        overlayLayer.initialized = true;

        initialized = true;
    }

    void SetFloat(const std::string& name, float value) { floatParams[name] = value; }
    float GetFloat(const std::string& name) const
    {
        auto it = floatParams.find(name);
        return it != floatParams.end() ? it->second : 0.0f;
    }

    void SetBool(const std::string& name, bool value) { boolParams[name] = value; }
    bool GetBool(const std::string& name) const
    {
        auto it = boolParams.find(name);
        return it != boolParams.end() ? it->second : false;
    }

    void SetTrigger(const std::string& name) { triggers[name] = true; }
    void ResetTrigger(const std::string& name) { triggers[name] = false; }
    bool GetTrigger(const std::string& name) const
    {
        auto it = triggers.find(name);
        return it != triggers.end() ? it->second : false;
    }

    AnimLayerRuntime& GetLayerRuntime(int layerIndex)
    {
        return layerIndex == 1 ? overlayLayer : baseLayer;
    }

    const AnimLayerRuntime& GetLayerRuntime(int layerIndex) const
    {
        return layerIndex == 1 ? overlayLayer : baseLayer;
    }

    void SetLayerWeight(float weight, int layerIndex = 1)
    {
        GetLayerRuntime(layerIndex).layerWeightOverride = weight;
    }

    const std::string& GetCurrentStateName(int layerIndex = 0) const
    {
        return GetLayerRuntime(layerIndex).currentStateName;
    }

    float GetStateNormalizedTime(int layerIndex = 0) const
    {
        return GetLayerRuntime(layerIndex).stateNormalizedTime;
    }

    void ForceState(const std::string& stateName, float blendTime = 0.0f, int layerIndex = 0)
    {
        auto& lr = GetLayerRuntime(layerIndex);
        if (lr.currentStateName == stateName && !lr.isTransitioning)
            return;

        if (blendTime > 0.0f && !lr.currentStateName.empty())
        {
            lr.previousStateName = lr.currentStateName;
            lr.previousStateTime = lr.stateTime;
            lr.previousStateNormalizedTime = lr.stateNormalizedTime;
            lr.previousStateDirection = lr.stateDirection;
            lr.isTransitioning = true;
            lr.transitionDuration = blendTime;
            lr.transitionElapsed = 0.0f;
        }
        else
        {
            lr.previousStateName.clear();
            lr.isTransitioning = false;
            lr.transitionDuration = 0.0f;
            lr.transitionElapsed = 0.0f;
        }

        lr.currentStateName = stateName;
        lr.stateTime = 0.0f;
        lr.stateNormalizedTime = 0.0f;
        lr.stateDirection = 1.0f;
        lr.initialized = true;
    }
};

} // namespace rv::Animation
