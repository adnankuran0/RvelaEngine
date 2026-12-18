#pragma once
#include <string>
#include <vector>
#include <glm/glm.hpp>
#include <nlohmann/json.hpp>

namespace rv::Animation {

using json = nlohmann::json;

enum class AnimParamType
{
    Float = 0,
    Bool = 1,
    Trigger = 2
};

enum class AnimCompareOp
{
    Equal = 0,
    NotEqual = 1,
    Greater = 2,
    GreaterEqual = 3,
    Less = 4,
    LessEqual = 5
};

enum class AnimStateType
{
    Clip = 0,
    Blend1D = 1,
    Blend2D = 2
};

enum class AnimLayerBlendMode
{
    Override = 0,
    Additive = 1
};

struct AnimParamDef
{
    std::string name;
    AnimParamType type = AnimParamType::Float;
    float defaultFloat = 0.0f;
    bool defaultBool = false;
};

struct AnimCondition
{
    std::string paramName;
    AnimCompareOp op = AnimCompareOp::Greater;
    float floatThreshold = 0.0f;
    bool boolValue = true;
};

struct Blend1DPoint
{
    std::string clipName;
    float threshold = 0.0f;
};

struct Blend2DPoint
{
    std::string clipName;
    glm::vec2 position{ 0.0f, 0.0f };
};

struct AnimState
{
    std::string name = "NewState";
    AnimStateType type = AnimStateType::Clip;
    std::string clipName;
    std::string blendParamX;
    std::string blendParamY;
    std::vector<Blend1DPoint> blend1DPoints;
    std::vector<Blend2DPoint> blend2DPoints;
    float speed = 1.0f;
    bool syncNormalizedTime = true;
    glm::vec2 editorPos{ 100.0f, 100.0f };
};

struct AnimTransition
{
    std::string fromState;
    std::string toState;
    bool hasExitTime = false;
    float exitTime = 0.9f;
    float blendDuration = 0.2f;
    std::vector<AnimCondition> conditions;
};

struct BoneMask
{
    std::string rootBoneName;
    std::vector<std::string> includeBones;

    bool IsEmpty() const
    {
        return rootBoneName.empty() && includeBones.empty();
    }
};

struct AnimLayer
{
    std::string name = "Base";
    bool enabled = true;
    AnimLayerBlendMode blendMode = AnimLayerBlendMode::Override;
    float defaultWeight = 1.0f;
    std::string weightParamName;
    BoneMask boneMask;
    std::string entryState;
    std::vector<AnimState> states;
    std::vector<AnimTransition> transitions;

    const AnimState* FindState(const std::string& stateName) const;
    AnimState* FindState(const std::string& stateName);
    int FindStateIndex(const std::string& stateName) const;
};

struct AnimationTree
{
    std::string name = "New Animation Tree";
    std::vector<AnimParamDef> parameters;
    AnimLayer baseLayer;
    AnimLayer overlayLayer;

    AnimationTree()
    {
        baseLayer.name = "Base";
        baseLayer.enabled = true;
        baseLayer.defaultWeight = 1.0f;

        overlayLayer.name = "Overlay";
        overlayLayer.enabled = false;
        overlayLayer.defaultWeight = 1.0f;
        overlayLayer.blendMode = AnimLayerBlendMode::Override;
    }

    const AnimParamDef* FindParam(const std::string& paramName) const;
    AnimParamDef* FindParam(const std::string& paramName);

    json Serialize() const;
    void Deserialize(const json& j);
};

} // namespace rv::Animation
