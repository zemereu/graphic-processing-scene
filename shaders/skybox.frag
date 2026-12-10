#version 410 core

in vec3 skyDir;

out vec4 fColor;

#include "common/fog.glsl"
#include "common/sky.glsl"
#include "common/sky_clouds.glsl"

uniform vec3 cameraPos;

void main()
{
    vec3 dir = normalize(skyDir);
    vec3 color = skyColor(dir, 0.0f);
    vec4 clouds = skyClouds(dir, cameraPos, sunDirection, daylight);
    color = mix(color, clouds.rgb, clouds.a);

    float top = fogDensity > 0.0f ? 0.12f : 0.01f;
    float haze = 1.0f - smoothstep(-0.01f, top, dir.y);
    color = mix(color, hazeColor(dir), haze);

    fColor = vec4(color, 1.0f);
}
