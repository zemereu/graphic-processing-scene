#version 410 core

// leaves blown by the wind around the camera: no state, each leaf's path follows from its seed and the time
layout(location = 0) in vec4 seed;

uniform mat4 view;
uniform mat4 projection;
uniform vec3 cameraPos;
uniform float time;
uniform vec2 wind;
uniform float areaSize;
uniform float groundLevel;   // the ground under the camera
uniform float count;         // how many of the leaves fly (more with stronger wind)

out float viewDistance;
flat out vec3 leafColor;
flat out float leafAngle;
out float leafFade;

void main()
{
    leafFade = 1.0f;
    float id = seed.w;
    if (id >= count) {
        gl_Position = vec4(2.0f, 2.0f, 2.0f, 1.0f);
        return;
    }
    const float HEIGHT = 14.0f;
    // carried by the wind, sinking slowly, fluttering sideways and up and down
    float fall = 0.6f + 0.6f * seed.y;
    vec3 p = vec3(seed.x * areaSize, 0.0f, seed.z * areaSize) + vec3(wind.x, 0.0f, wind.y) * time * (0.7f + 0.4f * seed.y);
    p.x += 1.2f * sin(time * (0.9f + seed.z) + seed.x * 50.0f);
    p.z += 1.2f * cos(time * (0.8f + seed.x) + seed.z * 50.0f);
    p.x = cameraPos.x + mod(p.x - cameraPos.x, areaSize) - 0.5f * areaSize;
    p.z = cameraPos.z + mod(p.z - cameraPos.z, areaSize) - 0.5f * areaSize;
    p.y = groundLevel + mod(seed.y * HEIGHT - time * fall, HEIGHT) + 0.3f * sin(time * 2.3f + seed.x * 30.0f);

    vec4 posEye = view * vec4(p, 1.0f);
    viewDistance = length(posEye.xyz);
    gl_Position = projection * posEye;
    gl_PointSize = clamp(55.0f / viewDistance, 1.0f, 14.0f);
    leafColor = mix(mix(vec3(0.22f, 0.36f, 0.08f), vec3(0.62f, 0.52f, 0.12f), fract(seed.x * 7.3f)),
                    vec3(0.45f, 0.22f, 0.07f), step(0.6f, fract(seed.z * 5.1f)));
    leafAngle = time * (2.0f + 3.0f * seed.y) + seed.z * 6.2832f;   // tumbling
}
