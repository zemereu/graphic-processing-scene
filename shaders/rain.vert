#version 410 core

// one raindrop = one line segment (2 vertices)
layout(location = 0) in vec4 seed;

uniform mat4 view;
uniform mat4 projection;
uniform vec3 cameraPos;
uniform float time;
uniform float fallSpeed;
uniform vec2 wind;
uniform float areaSize;
uniform float areaHeight;
uniform float dropLength;
uniform bool snow;

out float viewDistance;

void main()
{
    vec3 velocity = vec3(wind.x, -fallSpeed, wind.y);
    vec3 p = vec3(seed.x * areaSize, seed.y * areaHeight, seed.z * areaSize) + velocity * time;

    p.x = cameraPos.x + mod(p.x - cameraPos.x, areaSize) - 0.5f * areaSize;
    p.y = cameraPos.y + mod(p.y - cameraPos.y, areaHeight) - 0.5f * areaHeight;
    p.z = cameraPos.z + mod(p.z - cameraPos.z, areaSize) - 0.5f * areaSize;

    if (snow) {
        p.x += 0.6f * sin(time * 1.3f + seed.x * 40.0f);
        p.z += 0.6f * cos(time * 1.1f + seed.z * 40.0f);
    } else {
        p -= normalize(velocity) * dropLength * seed.w;
    }

    vec4 posEye = view * vec4(p, 1.0f);
    viewDistance = length(posEye.xyz);
    gl_Position = projection * posEye;
    if (snow) {
        gl_PointSize = clamp(40.0f / viewDistance, 1.5f, 7.0f);   // nearer flakes look bigger
        if (seed.w > 0.5f) gl_Position = vec4(2.0f, 2.0f, 2.0f, 1.0f);
    }
}
