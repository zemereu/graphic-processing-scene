#version 410 core

in vec3 worldPos;
in float along;
in vec3 bladeColor;
in vec3 bladeNormal;

out vec4 fColor;

uniform mat4 view;
#include "common/grass_light.glsl"
#include "common/season.glsl"

void main()
{
    vec3 light = grassLight(bladeNormal, worldPos);
    vec3 color = seasonColor(bladeColor, worldPos, false) * light * mix(0.55f, 1.0f, along);
    fColor = vec4(applyFog(color, worldPos), 1.0f);
}
