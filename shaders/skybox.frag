#version 410 core

in vec3 skyDir;

out vec4 fColor;

#include "common/fog.glsl"   // (only its density: the haze rises above the horizon in a fog)
#include "common/sky.glsl"


void main()
{
    vec3 dir = normalize(skyDir);
    vec3 color = skyColor(dir, 0.0f);

    // below the horizon the photos show their own water; the scene has its terrain there, so it is hidden in the haze.
    // With fog, the haze also rises a little above the horizon, like the fog on the distant objects.
    float top = fogDensity > 0.0f ? 0.12f : 0.01f;
    float haze = 1.0f - smoothstep(-0.01f, top, dir.y);
    color = mix(color, hazeColor(dir), haze);

    fColor = vec4(color, 1.0f);
}
