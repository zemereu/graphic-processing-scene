#version 410 core

// Gerstner waves: each point of the surface goes round in a small circle, up and forward on the crests,
// so the crests are sharp and the troughs wide. Four waves of different lengths and directions around the
// wind's; their height follows the wind. The normal comes from the same sum (its derivatives)
layout(quads, fractional_odd_spacing, ccw) in;

in vec3 ePosition[];
in vec2 eTexCoords[];

out vec3 fPosition;
out vec3 fNormal;
out vec2 fTexCoords;
flat out vec3 fInstancePaint;

uniform mat4 model;
uniform mat4 view;
uniform mat4 projection;
uniform vec4 clipPlane;
uniform float time;
uniform vec2 waveWind;        // the wind's direction (x, z), normalized
uniform float waveStrength;   // 0 calm .. 1 strong wind
uniform vec3 cameraPosition;
uniform int season;   // 3: winter, the lake is frozen

const int WAVES = 4;
const float GRAVITY = 9.81f;

void wave(int i, out vec2 dir, out float waveLength, out float amplitude, out float steepness)
{
    float angles[WAVES] = float[](0.0f, 0.55f, -0.4f, 1.1f);
    float lengths[WAVES] = float[](14.0f, 8.5f, 5.3f, 3.1f);
    float amplitudes[WAVES] = float[](0.14f, 0.08f, 0.05f, 0.025f);
    float a = angles[i];
    dir = vec2(cos(a) * waveWind.x - sin(a) * waveWind.y, sin(a) * waveWind.x + cos(a) * waveWind.y);
    waveLength = lengths[i];
    amplitude = amplitudes[i] * mix(0.3f, 1.6f, waveStrength);
    steepness = 0.55f;
}

void main()
{
    vec2 t = gl_TessCoord.xy;
    vec3 p = mix(mix(ePosition[0], ePosition[1], t.x), mix(ePosition[3], ePosition[2], t.x), t.y);
    vec2 uv = mix(mix(eTexCoords[0], eTexCoords[1], t.x), mix(eTexCoords[3], eTexCoords[2], t.x), t.y);
    vec3 world = (model * vec4(p, 1.0f)).xyz;

    // far from the camera the waves are flat: they would only shimmer there
    float near = 1.0f - smoothstep(150.0f, 400.0f, distance(world, cameraPosition));
    if (season == 3) near = 0.0f;
    vec3 offset = vec3(0.0f);
    vec3 tangent = vec3(1.0f, 0.0f, 0.0f), bitangent = vec3(0.0f, 0.0f, 1.0f);
    for (int i = 0; i < WAVES; i++) {
        vec2 d;
        float len, amp, q;
        wave(i, d, len, amp, q);
        amp *= near;
        float k = 6.2831853f / len;
        float w = sqrt(GRAVITY * k);
        float phase = k * dot(d, world.xz) - w * time;
        float c = cos(phase), s = sin(phase);
        float qa = q / (k * amp * float(WAVES) + 1e-5f) * amp;   // keeps the loops from crossing
        offset += vec3(qa * d.x * c, amp * s, qa * d.y * c);
        // derivatives of the displaced surface along x and z
        tangent += vec3(-qa * d.x * d.x * k * s, amp * d.x * k * c, -qa * d.x * d.y * k * s);
        bitangent += vec3(-qa * d.x * d.y * k * s, amp * d.y * k * c, -qa * d.y * d.y * k * s);
    }
    world += offset;
    vec3 normal = normalize(cross(bitangent, tangent));

    fPosition = (inverse(model) * vec4(world, 1.0f)).xyz;
    fNormal = mat3(transpose(model)) * normal;
    fTexCoords = uv;
    fInstancePaint = vec3(1.0f);
    gl_Position = projection * view * vec4(world, 1.0f);
    gl_ClipDistance[0] = dot(vec4(world, 1.0f), clipPlane);
}
