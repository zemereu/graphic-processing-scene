#version 410 core

// depth pass: the scene seen from the sun, only the depth is kept (in the shadow map)
layout(location=0) in vec3 vPosition;
layout(location=2) in vec2 vTexCoords;

out vec2 fTexCoords;   // only needed for the alpha test of the foliage
out vec3 fWorld;       // for the fading out with the distance from the camera

uniform mat4 lightSpaceTrMatrix;
uniform mat4 model;

#include "common/wind.glsl"   // (the same as basic.vert, so the shadows sway too)

void main()
{
    fTexCoords = vTexCoords;
    vec3 position = windSway(vPosition);
    vec3 n;
    if (flagWave > 0.0f) position = flagCloth(vPosition, n);
    fWorld = (model * vec4(position, 1.0f)).xyz;
    gl_Position = lightSpaceTrMatrix * vec4(fWorld, 1.0f);
}
