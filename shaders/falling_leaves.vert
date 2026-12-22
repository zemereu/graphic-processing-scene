#version 410 core

// autumn: leaves falling from the leafy trees near the camera. No state: each leaf belongs to one of the
// trees, leaves its crown at a moment of its own, sways down (carried a little by the wind), lies on the
// ground a while, fades and starts again
layout(location = 0) in vec4 seed;

#define MAX_TREES 32
uniform int numTrees;
uniform vec4 treeCrown[MAX_TREES];   // xyz: the crown's middle, w: its radius
uniform float treeGround[MAX_TREES];
uniform mat4 view;
uniform mat4 projection;
uniform float time;
uniform vec2 wind;
uniform float count;   // how many of the leaves fall (more with wind)

out float viewDistance;
flat out vec3 leafColor;
flat out float leafAngle;
out float leafFade;

const float FALL_SPEED = 0.9f;   // m/s, swaying
const float LYING = 25.0f;       // seconds on the ground

void main()
{
    float id = seed.w;
    if (id >= count || numTrees == 0) {
        gl_Position = vec4(2.0f, 2.0f, 2.0f, 1.0f);
        return;
    }
    int tree = int(fract(seed.x * 13.17f + seed.z * 7.31f) * float(numTrees)) % numTrees;
    vec4 crown = treeCrown[tree];
    float ground = treeGround[tree] + 0.03f;
    // where it lets go: somewhere in the crown, a bit lower than its middle
    float a = seed.x * 6.2832f, r = crown.w * sqrt(seed.z) * 0.85f;
    vec3 start = crown.xyz + vec3(cos(a) * r, (seed.y - 0.6f) * crown.w * 0.8f, sin(a) * r);
    float height = max(start.y - ground, 0.5f);
    float fallTime = height / (FALL_SPEED * (0.75f + 0.5f * seed.y));
    float period = fallTime + LYING;
    float t = mod(time + seed.y * 97.0f + seed.x * 31.0f, period);
    vec3 p;
    float tumble;
    if (t < fallTime) {
        float u = t / fallTime;
        float sway = 0.6f + 0.6f * seed.z;
        p = start + vec3(wind.x, 0.0f, wind.y) * 0.35f * t;
        p.x += sway * sin(t * (2.2f + seed.x) + seed.z * 40.0f);
        p.z += sway * 0.6f * cos(t * (1.7f + seed.z) + seed.x * 40.0f);
        p.y = mix(start.y, ground, u);
        tumble = t * (2.0f + 3.0f * seed.y);
        leafFade = 1.0f;
    } else {   // on the ground, where it came down
        p = start + vec3(wind.x, 0.0f, wind.y) * 0.35f * fallTime;
        p.x += (0.6f + 0.6f * seed.z) * sin(fallTime * (2.2f + seed.x) + seed.z * 40.0f);
        p.z += (0.6f + 0.6f * seed.z) * 0.6f * cos(fallTime * (1.7f + seed.z) + seed.x * 40.0f);
        p.y = ground;
        tumble = fallTime * (2.0f + 3.0f * seed.y);
        leafFade = 1.0f - smoothstep(LYING - 6.0f, LYING, t - fallTime);
    }
    vec4 posEye = view * vec4(p, 1.0f);
    viewDistance = length(posEye.xyz);
    gl_Position = projection * posEye;
    gl_PointSize = clamp(110.0f / viewDistance, 2.0f, 18.0f);   // a leaf of about 10 cm, a little bigger
    float h = fract(seed.x * 7.3f + seed.z * 3.1f);
    leafColor = h < 0.35f ? vec3(0.75f, 0.55f, 0.12f) : h < 0.7f ? vec3(0.72f, 0.33f, 0.07f)
              : h < 0.88f ? vec3(0.55f, 0.13f, 0.05f) : vec3(0.42f, 0.4f, 0.12f);
    leafAngle = tumble + seed.z * 6.2832f;
}
