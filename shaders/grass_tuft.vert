#version 410 core

// one tuft (instanced): two crossed quads with a picture of a tuft of grass, a few flowers or a tall weed
layout(location=0) in vec3 tuftVertex;

out vec3 worldPos;
out vec2 texCoords;
out float along;
out vec3 tuftNormal;
out float tint;

uniform mat4 view;
uniform mat4 projection;
uniform vec3 cameraPos;
uniform float time;
uniform vec2 wind;
uniform int grid;
uniform float spacing;
uniform float worldHalfSize;
uniform float snowCover;
uniform float bladeRadius;
uniform bool flowersEnabled;
uniform sampler2D grassMap;

#include "common/noise.glsl"

void main()
{
    int i = gl_InstanceID % grid;
    int j = gl_InstanceID / grid;
    vec2 cell = floor(cameraPos.xz / spacing) * spacing + (vec2(i, j) - 0.5f * float(grid)) * spacing;
    float h1 = hash(cell + 3.7f), h2 = hash(cell + 23.9f), h3 = hash(cell + 57.1f), h4 = hash(cell + 91.3f);
    vec2 pos = cell + (vec2(h1, h2) - 0.5f) * spacing;
    vec2 map = textureLod(grassMap, pos / (2.0f * worldHalfSize) + 0.5f, 0.0f).rg;
    float dist = length(vec3(pos.x, map.g, pos.y) - cameraPos);
    float radius = 0.5f * float(grid) * spacing;

    float type = 0.0f;
    if (flowersEnabled) type = h3 < 0.85f ? 0.0f : (h3 < 0.91f ? 1.0f : (h3 < 0.97f ? 2.0f : 3.0f));
    float size;
    if (type == 0.0f) {
        size = smoothstep(0.4f * bladeRadius, 0.9f * bladeRadius, dist);
    } else {
        size = h4 < 0.4f ? 1.0f : smoothstep(0.4f * bladeRadius, 0.9f * bladeRadius, dist);
    }
    size *= (1.0f - smoothstep(0.55f * radius, radius, dist)) * (1.0f - snowCover) * (1.0f - smoothstep(120.0f, 160.0f, map.g)) * step(0.5f, map.r)
            * step(abs(pos.x), worldHalfSize) * step(abs(pos.y), worldHalfSize);
    if (size < 0.005f) {
        gl_Position = vec4(2.0f, 2.0f, 2.0f, 1.0f);
        return;
    }
    size *= mix(0.75f, 1.25f, h4) * (1.0f + 0.3f * smoothstep(60.0f, 200.0f, dist));
    float grassHeight = mix(0.4f, 1.0f, valueNoise(pos * 0.08f));
    float height = (type == 0.0f ? 0.45f * grassHeight : (type == 3.0f ? 0.8f : 0.5f * max(grassHeight, 0.7f))) * size;
    float width = (type == 3.0f ? 0.35f : 0.4f) * size;

    float yaw = h2 * 6.2831853f + (tuftVertex.z > 0.5f ? 1.5707963f : 0.0f);
    vec3 across = vec3(cos(yaw), 0.0f, sin(yaw));
    float t = tuftVertex.y;
    vec3 p = vec3(pos.x, map.g, pos.y) + across * tuftVertex.x * width + vec3(0.0f, t * height, 0.0f);
    float gust = 0.6f + 0.4f * sin(time * 2.1f + pos.x * 0.35f + pos.y * 0.27f);
    p.xz += wind * 0.03f * gust * t * t * height;

    worldPos = p;
    along = t;
    texCoords = vec2((type + clamp(tuftVertex.x * 0.5f + 0.5f, 0.01f, 0.99f)) * 0.25f, t);
    tuftNormal = normalize(vec3(-across.z, 0.0f, across.x) + vec3(0.0f, 0.7f, 0.0f));
    tint = h1;
    gl_Position = projection * view * vec4(p, 1.0f);
}
