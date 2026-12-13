#include "clouds.glsl"

uniform bool volumetricClouds;

const float CLOUD_BOTTOM = 1000.0f;     // meters: the volumetric clouds fill this slab
const float CLOUD_TOP = 1700.0f;
const float CLOUD_MAX_RAY = 7000.0f;    // meters of the slab marched at most, the rest is too far to matter
const int CLOUD_STEPS = 32;
const int CLOUD_LIGHT_STEPS = 4;
const float CLOUD_LIGHT_STEP = 70.0f;   // meters
const float CLOUD_EXTINCTION = 0.012f;  // per meter at density 1: light gets through about 80 m of cloud

// the colors that light the clouds: the sun (warmer when it is low) and the sky around them
vec3 cloudSunColor(vec3 toSun, float daylight)
{
    vec3 tint = mix(vec3(1.0f, 0.58f, 0.38f), vec3(1.0f, 0.97f, 0.92f), smoothstep(0.0f, 0.35f, toSun.y));
    return tint * 1.6f * daylight * (1.0f - 0.6f * cloudOvercast);   // rain clouds: grey
}

vec3 cloudAmbient(float daylight)
{
    vec3 day = mix(vec3(0.45f, 0.52f, 0.62f), vec3(0.42f, 0.44f, 0.47f), cloudOvercast);
    return mix(vec3(0.018f, 0.022f, 0.032f), day, daylight);
}

// flat clouds (Low and Medium, and the water reflection): the cloud layer seen as a single sheet
vec4 flatClouds(vec3 dir, vec3 cameraPos, vec3 toSun, float daylight)
{
    float t = (CLOUD_HEIGHT - cameraPos.y) / dir.y;
    float n = cloudNoiseAt(cameraPos.xz + dir.xz * t);
    float density = cloudDensity(n);
    if (density <= 0.0f) return vec4(0.0f);
    float thick = smoothstep(0.6f, 0.85f, n);
    vec3 sun = cloudSunColor(toSun, daylight);
    float glow = pow(max(dot(dir, toSun), 0.0f), 12.0f) * (1.0f - thick);   // silver lining around the sun
    vec3 color = cloudAmbient(daylight) * (1.0f - 0.3f * thick) + sun * (0.55f - 0.25f * thick + 0.5f * glow);
    float far = 1.0f - smoothstep(6000.0f, 20000.0f, t);
    return vec4(color, density * far * 0.95f);
}

float cloudHash3(vec3 p)
{
    p = fract(p * 0.3183099f + 0.1f) * 17.0f;
    return fract(p.x * p.y * p.z * (p.x + p.y + p.z));
}

float cloudNoise3(vec3 p)
{
    vec3 i = floor(p);
    vec3 f = fract(p);
    vec3 u = f * f * (3.0f - 2.0f * f);
    return mix(mix(mix(cloudHash3(i), cloudHash3(i + vec3(1, 0, 0)), u.x),
                   mix(cloudHash3(i + vec3(0, 1, 0)), cloudHash3(i + vec3(1, 1, 0)), u.x), u.y),
               mix(mix(cloudHash3(i + vec3(0, 0, 1)), cloudHash3(i + vec3(1, 0, 1)), u.x),
                   mix(cloudHash3(i + vec3(0, 1, 1)), cloudHash3(i + vec3(1, 1, 1)), u.x), u.y), u.z);
}

// how much cloud there is at p: the 2D pattern of the shadows says where the clouds are and how tall they
// grow (flat bottoms, rounded tops), a 3D noise eats into their edges; detail = false for the cheap light rays
float cloudVolume(vec3 p, bool detail)
{
    float coverage = cloudNoiseAt(p.xz);
    float threshold = mix(0.45f, 0.1f, cloudOvercast);   // overcast: clouds everywhere
    float amount = clamp((coverage - threshold) / 0.25f, 0.0f, 1.0f);
    if (amount <= 0.0f) return 0.0f;
    float h = (p.y - CLOUD_BOTTOM) / (CLOUD_TOP - CLOUD_BOTTOM);
    float top = 0.25f + 0.75f * amount;   // thicker cover, taller cloud
    float shape = smoothstep(0.0f, 0.07f, h) * (1.0f - smoothstep(top * 0.6f, top, h));
    float density = amount * shape;
    if (density <= 0.0f) return 0.0f;
    vec3 q = (p - vec3(cloudOffset.x * 1.3f, 0.0f, cloudOffset.y * 1.3f)) / 220.0f;
    float erosion = cloudNoise3(q);
    if (detail) erosion = 0.65f * erosion + 0.35f * cloudNoise3(q * 3.1f + 7.3f);
    return clamp(density - 0.55f * erosion * (1.0f - 0.5f * density), 0.0f, 1.0f);
}

// Henyey-Greenstein: how much light scatters towards the eye; clouds send most of it onwards (the bright
// rim around the sun), a little backwards
float cloudPhase(float cosAngle)
{
    float g = 0.6f;
    float forward = (1.0f - g * g) / pow(1.0f + g * g - 2.0f * g * cosAngle, 1.5f);
    return mix(1.0f, forward, 0.7f) / 12.566f * 4.0f;
}

// volumetric clouds: march the view ray through the cloud slab; at each step the cloud lights up by
// as much sunlight as reaches it through the cloud above (a few steps towards the sun) plus the sky
vec4 volumetricCloudsAt(vec3 dir, vec3 cameraPos, vec3 toSun, float daylight)
{
    float tStart = max((CLOUD_BOTTOM - cameraPos.y) / dir.y, 0.0f);
    float tEnd = min((CLOUD_TOP - cameraPos.y) / dir.y, tStart + CLOUD_MAX_RAY);
    float stepLength = (tEnd - tStart) / float(CLOUD_STEPS);
    float jitter = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898f, 78.233f))) * 43758.5453f);   // no banding
    vec3 sun = cloudSunColor(toSun, daylight);
    vec3 ambient = cloudAmbient(daylight);
    float phase = cloudPhase(dot(dir, toSun));
    vec3 lightStep = normalize(vec3(toSun.x, max(toSun.y, 0.15f), toSun.z)) * CLOUD_LIGHT_STEP;

    vec3 color = vec3(0.0f);
    float transmittance = 1.0f;
    for (int i = 0; i < CLOUD_STEPS; i++) {
        vec3 p = cameraPos + dir * (tStart + (float(i) + jitter) * stepLength);
        float density = cloudVolume(p, true);
        if (density <= 0.001f) continue;
        float above = 0.0f;   // cloud between p and the sun
        for (int j = 1; j <= CLOUD_LIGHT_STEPS; j++) above += cloudVolume(p + lightStep * float(j), false);
        float toLight = exp(-above * CLOUD_LIGHT_STEP * CLOUD_EXTINCTION);
        float powder = 1.0f - exp(-density * 8.0f);   // dark edges seen against the sun
        float h = (p.y - CLOUD_BOTTOM) / (CLOUD_TOP - CLOUD_BOTTOM);
        vec3 light = sun * toLight * phase * mix(0.6f, 1.0f, powder) + ambient * (0.55f + 0.45f * h);
        float absorbed = 1.0f - exp(-density * stepLength * CLOUD_EXTINCTION);
        color += transmittance * absorbed * light;
        transmittance *= 1.0f - absorbed;
        if (transmittance < 0.03f) break;
    }
    float far = 1.0f - smoothstep(9000.0f, 25000.0f, tStart);
    float alpha = (1.0f - transmittance) * far;
    return vec4(alpha > 0.0f ? color / max(1.0f - transmittance, 1e-3f) : vec3(0.0f), alpha);
}

// the clouds in the sky, the same ones that cast the shadows: color (rgb) and coverage (a)
vec4 skyClouds(vec3 dir, vec3 cameraPos, vec3 toSun, float daylight)
{
    if (cloudCover <= 0.0f || dir.y < 0.01f) return vec4(0.0f);
    vec4 clouds = volumetricClouds ? volumetricCloudsAt(dir, cameraPos, toSun, daylight)
                                   : flatClouds(dir, cameraPos, toSun, daylight);
    clouds.a *= smoothstep(0.01f, 0.12f, dir.y);   // thinner and thinner towards the horizon
    clouds.a *= mix(0.55f, 1.0f, daylight);          // at night only dim shapes over the stars
    return clouds;
}
