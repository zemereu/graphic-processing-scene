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

void main()
{
    vec3 dir = normalize(skyDir);
    vec3 color = skyColor(dir, 0.0f);
    if (rainbow > 0.0f && sunDirection.y > 0.0f) color += rainbow * rainbowColor(dir, color);
    vec4 clouds = skyClouds(dir, cameraPos, sunDirection, daylight);
    color = mix(color, clouds.rgb, clouds.a);

    float top = fogDensity > 0.0f ? 0.12f : 0.01f;
    float haze = 1.0f - smoothstep(-0.01f, top, dir.y);
    color = mix(color, hazeColor(dir), haze);

    fColor = vec4(color, 1.0f);
}
