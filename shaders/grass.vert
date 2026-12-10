#version 410 core

// one blade of grass (instanced): which blade it is (gl_InstanceID) gives its cell in a grid around the camera
layout(location=0) in vec2 bladeVertex;

out vec3 worldPos;
out float along;
out vec3 bladeColor;
out vec3 bladeNormal;

uniform mat4 view;
uniform mat4 projection;
uniform vec3 cameraPos;
uniform float time;
uniform vec2 wind;
uniform int grid;
uniform float spacing;
uniform float worldHalfSize;
uniform float snowCover;
uniform sampler2D grassMap;

#include "common/noise.glsl"

void main()
{
    int i = gl_InstanceID % grid;
    int j = gl_InstanceID / grid;
    vec2 cell = floor(cameraPos.xz / spacing) * spacing + (vec2(i, j) - 0.5f * float(grid)) * spacing;
    float h1 = hash(cell), h2 = hash(cell + 17.31f), h3 = hash(cell + 41.73f), h4 = hash(cell + 73.11f);
    vec2 pos = cell + (vec2(h1, h2) - 0.5f) * spacing;

    vec2 map = textureLod(grassMap, pos / (2.0f * worldHalfSize) + 0.5f, 0.0f).rg;
    float radius = 0.5f * float(grid) * spacing;
    float dist = length(vec3(pos.x, map.g, pos.y) - cameraPos);
    float height = mix(0.25f, 0.6f, h3) * mix(0.4f, 1.0f, valueNoise(pos * 0.08f)) * (1.0f - smoothstep(0.45f * radius, radius, dist))
                 * (1.0f - snowCover) * (1.0f - smoothstep(120.0f, 160.0f, map.g)) * step(0.5f, map.r)
                 * step(abs(pos.x), worldHalfSize) * step(abs(pos.y), worldHalfSize);
    if (height < 0.005f) {
        gl_Position = vec4(2.0f, 2.0f, 2.0f, 1.0f);   // no grass here: outside the view, not drawn
        return;
    }

    float yaw = h4 * 6.2831853f;
    vec3 facing = vec3(cos(yaw), 0.0f, sin(yaw));
    vec3 across = vec3(-facing.z, 0.0f, facing.x);
    float t = bladeVertex.y;
    vec3 p = vec3(pos.x, map.g, pos.y) + across * bladeVertex.x * 0.03f + vec3(0.0f, t * height, 0.0f);
    p += facing * t * t * height * 0.4f * (h1 - 0.3f);
    float gust = 0.6f + 0.4f * sin(time * 2.1f + pos.x * 0.35f + pos.y * 0.27f);
    p.xz += wind * 0.03f * gust * t * t * height;

    worldPos = p;
    along = t;
    bladeColor = mix(vec3(0.16f, 0.26f, 0.05f), vec3(0.30f, 0.42f, 0.09f), h2);
    bladeColor = mix(bladeColor, vec3(0.42f, 0.38f, 0.16f), 0.35f * h3 * h3);
    bladeNormal = normalize(facing + vec3(0.0f, 0.7f, 0.0f));
    gl_Position = projection * view * vec4(p, 1.0f);
}
