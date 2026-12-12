#shader vertex
#version 460 core

layout(location = 0) in vec3 aPos;

out vec3 localPos;

uniform mat4 projection;
uniform mat4 view;

void main()
{
    localPos = aPos;
    gl_Position = projection * view * vec4(aPos, 1.0);
}

#shader fragment
#version 460 core

out vec4 FragColor;
in vec3 localPos;

#include "Common/Constants.glsl"

uniform samplerCube environmentMap;

void main()
{
    vec3 normal = normalize(localPos);
    vec3 irradiance = vec3(0.0);

    vec3 upRef = abs(normal.y) < 0.999 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 right = normalize(cross(upRef, normal));
    vec3 up = cross(normal, right);

    const float sampleDelta = 0.025;
    int nrSamples = 0;

    for (float phi = 0.0; phi < TWO_PI; phi += sampleDelta)
    {
        float cosPhi = cos(phi);
        float sinPhi = sin(phi);
        for (float theta = 0.0; theta < HALF_PI; theta += sampleDelta)
        {
            float sinTheta = sin(theta);
            float cosTheta = cos(theta);
            vec3 sampleDir = (sinTheta * cosPhi) * right +
                             (sinTheta * sinPhi) * up +
                             cosTheta * normal;

            irradiance += texture(environmentMap, sampleDir).rgb * cosTheta * sinTheta;
            nrSamples++;
        }
    }

    irradiance = PI * irradiance / float(nrSamples);
    FragColor = vec4(irradiance, 1.0);
}
