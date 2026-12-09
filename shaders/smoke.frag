#version 410 core

in vec2 puffCoord;
in float age;
in float seedOut;
in float distanceToCamera;

out vec4 fColor;

uniform vec3 smokeColor;
uniform float opacity;
uniform vec3 lightColor;
uniform float dayFactor;

#include "common/fog.glsl"
#include "common/noise.glsl"

void main()
{

    float r = length(puffCoord);
    if (r > 1.0f) discard;
    vec2 q = puffCoord * 2.5f + seedOut * 17.0f;
    float cloud = 0.6f * valueNoise(q) + 0.4f * valueNoise(q * 2.3f);
    float density = smoothstep(1.0f, 0.2f, r) * mix(0.5f, 1.0f, cloud);

    density *= smoothstep(0.0f, 0.08f, age) * (1.0f - smoothstep(0.5f, 1.0f, age));

    float fog = fogVisibility(distanceToCamera);
    float alpha = density * opacity * fog;

    vec3 light = lightColor * (0.75f + 0.25f * puffCoord.y) + vec3(0.25f) * dayFactor + vec3(0.02f);
    fColor = vec4(smokeColor * light, alpha);
}
