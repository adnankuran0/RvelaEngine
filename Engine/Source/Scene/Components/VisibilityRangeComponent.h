#pragma once
#include <nlohmann/json.hpp>
#include <algorithm>

namespace rv {

using json = nlohmann::json;

struct VisibilityRangeComponent
{
public:
    float begin = 0.0f;
    float beginMargin = 0.0f;
    float end = 0.0f;
    float endMargin = 0.0f;
    bool fade = false;

    VisibilityRangeComponent() = default;
    VisibilityRangeComponent(const VisibilityRangeComponent&) = default;
    VisibilityRangeComponent& operator=(const VisibilityRangeComponent&) = default;

    json Serialize() const;
    void Deserialize(const json& j);

    bool Evaluate(float dist, float& outFade) const
    {
        outFade = 1.0f;

        if (end > 0.0f)
        {
            if (dist > end)
                return false;

            if (fade && endMargin > 0.0f)
            {
                float fadeStart = std::max(0.0f, end - endMargin);
                if (dist > fadeStart)
                    outFade = std::clamp((end - dist) / endMargin, 0.0f, 1.0f);
            }
        }

        if (begin > 0.0f)
        {
            float minVisibleDist = begin;
            if (fade && beginMargin > 0.0f)
                minVisibleDist = std::max(0.0f, begin - beginMargin);

            if (dist < minVisibleDist)
                return false;

            if (fade && beginMargin > 0.0f && dist < begin)
            {
                float beginFade = std::clamp((dist - (begin - beginMargin)) / beginMargin, 0.0f, 1.0f);
                outFade = std::min(outFade, beginFade);
            }
        }

        return true;
    }
};

}
