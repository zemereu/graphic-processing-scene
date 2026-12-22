#version 410 core

in vec3 skyDir;

out vec4 fColor;

#include "common/fog.glsl"
#include "common/sky.glsl"
#include "common/sky_clouds.glsl"

uniform vec3 cameraPos;
uniform float rainbow;   // 0..1

// the rainbow: sunlight bent and split by the drops, a circle of 42 degrees around the point opposite the sun
// (red outside, violet inside), a fainter second one at 51 degrees with the colors reversed, the sky
// brighter inside the first and darker between the two (Alexander's band)
vec3 spectrum(float t)   // 0 violet .. 1 red
{
    float h = (1.0f - t) * 0.75f;   // the hue: red (0) .. green .. blue .. violet (0.75)
    return clamp(vec3(abs(h * 6.0f - 3.0f) - 1.0f, 2.0f - abs(h * 6.0f - 2.0f), 2.0f - abs(h * 6.0f - 4.0f)), 0.0f, 1.0f);
}

vec3 rainbowColor(vec3 dir, vec3 sky)
{
    float angle = degrees(acos(clamp(dot(dir, -sunDirection), -1.0f, 1.0f)));
    float primary = (angle - 40.6f) / 1.9f;      // 0 violet .. 1 red
    float secondary = (53.6f - angle) / 3.2f;    // reversed
    vec3 c = vec3(0.0f);
    if (primary > 0.0f && primary < 1.0f) c += spectrum(primary) * sin(primary * 3.14159f) * 0.9f;
    if (secondary > 0.0f && secondary < 1.0f) c += spectrum(secondary) * sin(secondary * 3.14159f) * 0.35f;
    float brightness = dot(sky, vec3(0.3f, 0.5f, 0.2f));
    vec3 inside = angle < 40.6f ? sky * 0.12f * smoothstep(25.0f, 40.6f, angle) : vec3(0.0f);
    vec3 band = (angle > 42.5f && angle < 50.4f) ? -sky * 0.08f : vec3(0.0f);
    return (c * brightness * 1.4f + inside + band) * smoothstep(-0.02f, 0.06f, dir.y);
}

// airliners crossing high above (about 10 km): two at a time, each its own slow arc across the sky. By day
// a tiny glint with a white contrail that spreads and fades behind it; at night the red and green
// navigation lights, a red beacon and the double white flash of the strobes
uniform bool planesEnabled;

vec3 planePosition(float k, float u)
{
    float h = fract(k * 0.6180339f + 0.37f);   // quasi-random per plane
    float azimuth = h * 6.2832f;
    float across = 2.0f + 1.6f * fract(h * 13.1f);   // how far round it goes
    float a = azimuth + across * (u - 0.5f);
    float lift = 0.05f + 0.55f * fract(h * 7.7f);     // how high its arc rises
    float elevation = mix(-0.02f, lift, sin(u * 3.14159f));
    return normalize(vec3(cos(a) * cos(elevation), sin(elevation), sin(a) * cos(elevation)));
}

float pointLight(vec3 dir, vec3 at, float size)
{
    float d = length(dir - at) / size;
    return exp(-d * d);
}

vec3 airplanes(vec3 dir)
{
    if (!planesEnabled || dir.y < -0.02f) return vec3(0.0f);
    vec3 c = vec3(0.0f);
    float night = 1.0f - daylight;
    for (int i = 0; i < 2; i++) {
        const float CROSSING = 150.0f;   // seconds from one horizon to the other
        float t = skyTime / CROSSING + float(i) * 0.5f;
        float k = floor(t) * 2.0f + float(i);
        float u = fract(t);
        vec3 p = planePosition(k, u);
        if (dot(dir, p) < 0.97f) continue;
        vec3 forward = normalize(planePosition(k, u + 0.002f) - p);
        vec3 side = normalize(cross(forward, p));
        const float SIZE = 0.0011f;
        // by day: the glint of the body and the contrail behind it
        float body = pointLight(dir, p, SIZE * 1.2f);
        c += daylight * vec3(0.9f, 0.9f, 0.85f) * body * 0.6f;
        if (daylight > 0.05f) {   // the contrail: a line of segments, wider and fainter with age
            vec3 a = p;
            float trail = 0.0f;
            for (int j = 1; j <= 8; j++) {
                float age = float(j) / 8.0f;
                vec3 b = planePosition(k, u - age * 0.05f);
                vec3 ab = b - a;
                float along = clamp(dot(dir - a, ab) / max(dot(ab, ab), 1e-12f), 0.0f, 1.0f);
                float at = age - (1.0f - along) / 8.0f;
                float width = SIZE * (0.6f + 6.0f * at);
                float d = length(dir - (a + ab * along)) / width;
                trail = max(trail, exp(-d * d) * (1.0f - at) * (1.0f - at) * smoothstep(0.0f, 0.03f, at));
                a = b;
            }
            c += daylight * vec3(0.95f) * trail * 0.45f;
        }
        // at night: the lights
        if (night > 0.05f) {
            float s = skyTime + float(i) * 0.37f;
            float strobe = (fract(s / 1.3f) < 0.05f || abs(fract(s / 1.3f) - 0.12f) < 0.025f) ? 1.0f : 0.0f;
            float beacon = fract(s / 1.0f + 0.5f) < 0.12f ? 1.0f : 0.0f;
            c += night * (vec3(1.0f, 0.1f, 0.08f) * pointLight(dir, p - side * SIZE * 1.6f, SIZE * 0.7f) * 1.6f
                        + vec3(0.1f, 1.0f, 0.3f) * pointLight(dir, p + side * SIZE * 1.6f, SIZE * 0.7f) * 1.6f
                        + vec3(1.0f, 0.15f, 0.1f) * pointLight(dir, p, SIZE * 0.8f) * beacon * 1.6f
                        + vec3(1.0f) * pointLight(dir, p, SIZE) * strobe * 4.0f);
        }
    }
    return c * smoothstep(-0.02f, 0.05f, dir.y);
}

void main()
{
    vec3 dir = normalize(skyDir);
    vec3 color = skyColor(dir, 0.0f);
    if (rainbow > 0.0f && sunDirection.y > 0.0f) color += rainbow * rainbowColor(dir, color);
    color += airplanes(dir);   // under the clouds' cover: high above them
    vec4 clouds = skyClouds(dir, cameraPos, sunDirection, daylight);
    color = mix(color, clouds.rgb, clouds.a);

    float top = fogDensity > 0.0f ? 0.12f : 0.01f;
    float haze = 1.0f - smoothstep(-0.01f, top, dir.y);
    color = mix(color, hazeColor(dir), haze);
    // inside the morning mist the sky is hidden too, most near the horizon
    color = mix(hazeColor(dir), color, groundFogVisibility(cameraPos, cameraPos + dir * 3000.0f));

    fColor = vec4(color, 1.0f);
}
