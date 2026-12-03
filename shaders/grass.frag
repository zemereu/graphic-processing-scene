#version 410 core

in vec3 worldPos;
in float along;
in vec3 bladeColor;
in vec3 bladeNormal;

out vec4 fColor;

uniform mat4 view;
#include "common/grass_light.glsl"

void main()
{
    vec3 light = grassLight(bladeNormal, worldPos);
    // darker at the root, where the blades shade each other
    vec3 color = bladeColor * light * mix(0.55f, 1.0f, along);
    fColor = vec4(applyFog(color, worldPos), 1.0f);
}
