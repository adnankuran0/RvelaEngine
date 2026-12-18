#include "rvelapch.h"
#include "Animation/AnimationTree.h"

namespace rv::Animation {

namespace {

const char* ParamTypeToString(AnimParamType t)
{
    switch (t)
    {
    case AnimParamType::Float:   return "Float";
    case AnimParamType::Bool:    return "Bool";
    case AnimParamType::Trigger: return "Trigger";
    }
    return "Float";
}

AnimParamType StringToParamType(const std::string& s)
{
    if (s == "Bool") return AnimParamType::Bool;
    if (s == "Trigger") return AnimParamType::Trigger;
    return AnimParamType::Float;
}

const char* CompareOpToString(AnimCompareOp op)
{
    switch (op)
    {
    case AnimCompareOp::Equal:        return "Equal";
    case AnimCompareOp::NotEqual:     return "NotEqual";
    case AnimCompareOp::Greater:      return "Greater";
    case AnimCompareOp::GreaterEqual: return "GreaterEqual";
    case AnimCompareOp::Less:         return "Less";
    case AnimCompareOp::LessEqual:    return "LessEqual";
    }
    return "Greater";
}

AnimCompareOp StringToCompareOp(const std::string& s)
{
    if (s == "Equal") return AnimCompareOp::Equal;
    if (s == "NotEqual") return AnimCompareOp::NotEqual;
    if (s == "GreaterEqual") return AnimCompareOp::GreaterEqual;
    if (s == "Less") return AnimCompareOp::Less;
    if (s == "LessEqual") return AnimCompareOp::LessEqual;
    return AnimCompareOp::Greater;
}

const char* StateTypeToString(AnimStateType t)
{
    switch (t)
    {
    case AnimStateType::Clip:    return "Clip";
    case AnimStateType::Blend1D: return "Blend1D";
    case AnimStateType::Blend2D: return "Blend2D";
    }
    return "Clip";
}

AnimStateType StringToStateType(const std::string& s)
{
    if (s == "Blend1D") return AnimStateType::Blend1D;
    if (s == "Blend2D") return AnimStateType::Blend2D;
    return AnimStateType::Clip;
}

const char* BlendModeToString(AnimLayerBlendMode m)
{
    return m == AnimLayerBlendMode::Additive ? "Additive" : "Override";
}

AnimLayerBlendMode StringToBlendMode(const std::string& s)
{
    return s == "Additive" ? AnimLayerBlendMode::Additive : AnimLayerBlendMode::Override;
}

json SerializeLayer(const AnimLayer& layer)
{
    json jl;
    jl["name"] = layer.name;
    jl["enabled"] = layer.enabled;
    jl["blendMode"] = BlendModeToString(layer.blendMode);
    jl["defaultWeight"] = layer.defaultWeight;
    jl["weightParamName"] = layer.weightParamName;
    jl["entryState"] = layer.entryState;

    json jMask;
    jMask["rootBoneName"] = layer.boneMask.rootBoneName;
    jMask["includeBones"] = layer.boneMask.includeBones;
    jl["boneMask"] = jMask;

    json jStates = json::array();
    for (const auto& s : layer.states)
    {
        json js;
        js["name"] = s.name;
        js["type"] = StateTypeToString(s.type);
        js["clipName"] = s.clipName;
        js["blendParamX"] = s.blendParamX;
        js["blendParamY"] = s.blendParamY;
        js["speed"] = s.speed;
        js["syncNormalizedTime"] = s.syncNormalizedTime;
        js["editorPos"] = { s.editorPos.x, s.editorPos.y };

        json j1d = json::array();
        for (const auto& p : s.blend1DPoints)
        {
            j1d.push_back({ { "clipName", p.clipName }, { "threshold", p.threshold } });
        }
        js["blend1DPoints"] = j1d;

        json j2d = json::array();
        for (const auto& p : s.blend2DPoints)
        {
            j2d.push_back({ { "clipName", p.clipName }, { "x", p.position.x }, { "y", p.position.y } });
        }
        js["blend2DPoints"] = j2d;

        jStates.push_back(js);
    }
    jl["states"] = jStates;

    json jTransitions = json::array();
    for (const auto& tr : layer.transitions)
    {
        json jt;
        jt["fromState"] = tr.fromState;
        jt["toState"] = tr.toState;
        jt["hasExitTime"] = tr.hasExitTime;
        jt["exitTime"] = tr.exitTime;
        jt["blendDuration"] = tr.blendDuration;

        json jConds = json::array();
        for (const auto& c : tr.conditions)
        {
            jConds.push_back({
                { "paramName", c.paramName },
                { "op", CompareOpToString(c.op) },
                { "floatThreshold", c.floatThreshold },
                { "boolValue", c.boolValue }
            });
        }
        jt["conditions"] = jConds;
        jTransitions.push_back(jt);
    }
    jl["transitions"] = jTransitions;

    return jl;
}

void DeserializeLayer(const json& jl, AnimLayer& layer)
{
    layer.name = jl.value("name", layer.name);
    layer.enabled = jl.value("enabled", layer.enabled);
    layer.blendMode = StringToBlendMode(jl.value("blendMode", std::string("Override")));
    layer.defaultWeight = jl.value("defaultWeight", 1.0f);
    layer.weightParamName = jl.value("weightParamName", std::string(""));
    layer.entryState = jl.value("entryState", std::string(""));

    layer.boneMask = {};
    if (jl.contains("boneMask") && jl["boneMask"].is_object())
    {
        const auto& jm = jl["boneMask"];
        layer.boneMask.rootBoneName = jm.value("rootBoneName", std::string(""));
        if (jm.contains("includeBones") && jm["includeBones"].is_array())
        {
            layer.boneMask.includeBones = jm["includeBones"].get<std::vector<std::string>>();
        }
    }

    layer.states.clear();
    if (jl.contains("states") && jl["states"].is_array())
    {
        for (const auto& js : jl["states"])
        {
            AnimState s;
            s.name = js.value("name", std::string("State"));
            s.type = StringToStateType(js.value("type", std::string("Clip")));
            s.clipName = js.value("clipName", std::string(""));
            s.blendParamX = js.value("blendParamX", std::string(""));
            s.blendParamY = js.value("blendParamY", std::string(""));
            s.speed = js.value("speed", 1.0f);
            s.syncNormalizedTime = js.value("syncNormalizedTime", true);

            if (js.contains("editorPos") && js["editorPos"].is_array() && js["editorPos"].size() == 2)
            {
                s.editorPos.x = js["editorPos"][0].get<float>();
                s.editorPos.y = js["editorPos"][1].get<float>();
            }

            if (js.contains("blend1DPoints") && js["blend1DPoints"].is_array())
            {
                for (const auto& jp : js["blend1DPoints"])
                {
                    Blend1DPoint pt;
                    pt.clipName = jp.value("clipName", std::string(""));
                    pt.threshold = jp.value("threshold", 0.0f);
                    s.blend1DPoints.push_back(pt);
                }
            }

            if (js.contains("blend2DPoints") && js["blend2DPoints"].is_array())
            {
                for (const auto& jp : js["blend2DPoints"])
                {
                    Blend2DPoint pt;
                    pt.clipName = jp.value("clipName", std::string(""));
                    pt.position.x = jp.value("x", 0.0f);
                    pt.position.y = jp.value("y", 0.0f);
                    s.blend2DPoints.push_back(pt);
                }
            }

            layer.states.push_back(std::move(s));
        }
    }

    layer.transitions.clear();
    if (jl.contains("transitions") && jl["transitions"].is_array())
    {
        for (const auto& jt : jl["transitions"])
        {
            AnimTransition tr;
            tr.fromState = jt.value("fromState", std::string(""));
            tr.toState = jt.value("toState", std::string(""));
            tr.hasExitTime = jt.value("hasExitTime", false);
            tr.exitTime = jt.value("exitTime", 0.9f);
            tr.blendDuration = jt.value("blendDuration", 0.2f);

            if (jt.contains("conditions") && jt["conditions"].is_array())
            {
                for (const auto& jc : jt["conditions"])
                {
                    AnimCondition c;
                    c.paramName = jc.value("paramName", std::string(""));
                    c.op = StringToCompareOp(jc.value("op", std::string("Greater")));
                    c.floatThreshold = jc.value("floatThreshold", 0.0f);
                    c.boolValue = jc.value("boolValue", true);
                    tr.conditions.push_back(std::move(c));
                }
            }

            layer.transitions.push_back(std::move(tr));
        }
    }
}

} // anonymous namespace

const AnimState* AnimLayer::FindState(const std::string& stateName) const
{
    for (const auto& s : states)
        if (s.name == stateName)
            return &s;
    return nullptr;
}

AnimState* AnimLayer::FindState(const std::string& stateName)
{
    for (auto& s : states)
        if (s.name == stateName)
            return &s;
    return nullptr;
}

int AnimLayer::FindStateIndex(const std::string& stateName) const
{
    for (size_t i = 0; i < states.size(); ++i)
        if (states[i].name == stateName)
            return static_cast<int>(i);
    return -1;
}

const AnimParamDef* AnimationTree::FindParam(const std::string& paramName) const
{
    for (const auto& p : parameters)
        if (p.name == paramName)
            return &p;
    return nullptr;
}

AnimParamDef* AnimationTree::FindParam(const std::string& paramName)
{
    for (auto& p : parameters)
        if (p.name == paramName)
            return &p;
    return nullptr;
}

json AnimationTree::Serialize() const
{
    json j;
    j["version"] = 1;
    j["name"] = name;

    json jParams = json::array();
    for (const auto& p : parameters)
    {
        jParams.push_back({
            { "name", p.name },
            { "type", ParamTypeToString(p.type) },
            { "defaultFloat", p.defaultFloat },
            { "defaultBool", p.defaultBool }
        });
    }
    j["parameters"] = jParams;
    j["baseLayer"] = SerializeLayer(baseLayer);
    j["overlayLayer"] = SerializeLayer(overlayLayer);
    return j;
}

void AnimationTree::Deserialize(const json& j)
{
    name = j.value("name", std::string("Animation Tree"));
    parameters.clear();
    if (j.contains("parameters") && j["parameters"].is_array())
    {
        for (const auto& jp : j["parameters"])
        {
            AnimParamDef p;
            p.name = jp.value("name", std::string(""));
            p.type = StringToParamType(jp.value("type", std::string("Float")));
            p.defaultFloat = jp.value("defaultFloat", 0.0f);
            p.defaultBool = jp.value("defaultBool", false);
            if (!p.name.empty())
                parameters.push_back(std::move(p));
        }
    }

    if (j.contains("baseLayer") && j["baseLayer"].is_object())
        DeserializeLayer(j["baseLayer"], baseLayer);

    if (j.contains("overlayLayer") && j["overlayLayer"].is_object())
        DeserializeLayer(j["overlayLayer"], overlayLayer);
}

} // namespace rv::Animation
