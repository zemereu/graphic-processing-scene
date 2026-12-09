#version 410 core

in float distanceToCamera;
in float underside;

out vec4 fColor;

uniform vec3 lightColor;
uniform float dayFactor;

#include "common/fog.glsl"

void main()
{

    vec3 color = vec3(0.06f, 0.06f, 0.07f) * (lightColor * 0.8f + vec3(0.3f) * dayFactor);
    float fog = fogVisibility(distanceToCamera);
    fColor = vec4(color, fog);
}
