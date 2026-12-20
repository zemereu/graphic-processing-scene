#version 410 core

// the daytime sky, computed: sunlight scattered by the air (Rayleigh: blue overhead, red at sunset) and by the
// haze (Mie: the bright glow around the sun), single scattering through a spherical atmosphere (Nishita).
// Drawn into the 6 faces of a small cubemap when the sun moves; everything that read the sky photo reads this
in vec2 texCoords;
out vec4 fColor;

uniform int face;
uniform vec3 realSunDir;
vec3 sunDir;
uniform float overcast;
uniform float intensity;
float sunFade = 1.0f;

const float PLANET_RADIUS = 6360e3f;
const float ATMOSPHERE_RADIUS = 6420e3f;
const float CAMERA_HEIGHT = 300.0f;
const vec3 BETA_RAYLEIGH = vec3(5.8e-6f, 13.5e-6f, 33.1e-6f);
const float BETA_MIE = 21e-6f;
// ozone takes out some orange and red: it is what keeps the sky overhead blue at dusk (Chappuis band)
const vec3 BETA_OZONE = vec3(0.65e-6f, 1.881e-6f, 0.085e-6f) * 2.5f;
const float HEIGHT_RAYLEIGH = 7994.0f;
const float HEIGHT_MIE = 1200.0f;
const float MIE_G = 0.76f;
const float PI = 3.14159265f;
const int VIEW_STEPS = 16;
const int SUN_STEPS = 8;

// the direction of a texel of a cubemap face (the OpenGL face layout)
vec3 faceDirection(vec2 uv)
{
    vec2 p = uv * 2.0f - 1.0f;
    if (face == 0) return vec3(1.0f, -p.y, -p.x);
    if (face == 1) return vec3(-1.0f, -p.y, p.x);
    if (face == 2) return vec3(p.x, 1.0f, p.y);
    if (face == 3) return vec3(p.x, -1.0f, -p.y);
    if (face == 4) return vec3(p.x, -p.y, 1.0f);
    return vec3(-p.x, -p.y, -1.0f);
}

// where a ray enters and leaves a sphere around the planet's center (no hit: x > y)
vec2 raySphere(vec3 origin, vec3 dir, float radius)
{
    float b = dot(origin, dir);
    float c = dot(origin, origin) - radius * radius;
    float d = b * b - c;
    if (d < 0.0f) return vec2(1e9f, -1e9f);
    d = sqrt(d);
    return vec2(-b - d, -b + d);
}

vec3 scatter(vec3 dir)
{
    vec3 origin = vec3(0.0f, PLANET_RADIUS + CAMERA_HEIGHT, 0.0f);
    float rayLength = raySphere(origin, dir, ATMOSPHERE_RADIUS).y;
    vec2 ground = raySphere(origin, dir, PLANET_RADIUS);
    if (ground.x > 0.0f) rayLength = min(rayLength, ground.x);
    float segment = rayLength / float(VIEW_STEPS);
    float mu = dot(dir, sunDir);
    float phaseRayleigh = 3.0f / (16.0f * PI) * (1.0f + mu * mu);
    float g2 = MIE_G * MIE_G;
    float phaseMie = 3.0f / (8.0f * PI) * ((1.0f - g2) * (1.0f + mu * mu)) /
                     ((2.0f + g2) * pow(1.0f + g2 - 2.0f * MIE_G * mu, 1.5f));

    vec3 sumRayleigh = vec3(0.0f), sumMie = vec3(0.0f);
    float depthRayleigh = 0.0f, depthMie = 0.0f;
    for (int i = 0; i < VIEW_STEPS; i++) {
        vec3 p = origin + dir * (segment * (float(i) + 0.5f));
        float height = length(p) - PLANET_RADIUS;
        float hr = exp(-height / HEIGHT_RAYLEIGH) * segment;
        float hm = exp(-height / HEIGHT_MIE) * segment;
        depthRayleigh += hr;
        depthMie += hm;
        // the way from here to the sun: blocked by the planet, or how much air it crosses
        if (raySphere(p, sunDir, PLANET_RADIUS).x > 0.0f) continue;
        float sunLength = raySphere(p, sunDir, ATMOSPHERE_RADIUS).y;
        float sunSegment = sunLength / float(SUN_STEPS);
        float sunRayleigh = 0.0f, sunMie = 0.0f;
        for (int j = 0; j < SUN_STEPS; j++) {
            float h = length(p + sunDir * (sunSegment * (float(j) + 0.5f))) - PLANET_RADIUS;
            sunRayleigh += exp(-h / HEIGHT_RAYLEIGH) * sunSegment;
            sunMie += exp(-h / HEIGHT_MIE) * sunSegment;
        }
        vec3 attenuation = exp(-((BETA_RAYLEIGH + BETA_OZONE) * (depthRayleigh + sunRayleigh) + BETA_MIE * 1.1f * (depthMie + sunMie)));
        sumRayleigh += attenuation * hr;
        sumMie += attenuation * hm;
    }
    return intensity * sunFade * (sumRayleigh * BETA_RAYLEIGH * phaseRayleigh + sumMie * BETA_MIE * phaseMie);
}

void main()
{
    vec3 dir = normalize(faceDirection(texCoords));
    // twilight: single scattering alone goes black as soon as the sun sets (the light that reaches the sky
    // after the sunset is scattered more than once). The sun is kept just above the horizon for the
    // scattering and fades out until it is 12 degrees under it: blue dusk overhead, red where it set
    sunDir = normalize(vec3(realSunDir.x, max(realSunDir.y, 0.03f), realSunDir.z));
    sunFade = pow(smoothstep(-0.18f, 0.03f, realSunDir.y), 3.0f);
    // below the horizon: the haze at the horizon going into the dark ground, lit by the sun and the sky
    vec3 above = scatter(vec3(dir.x, max(dir.y, 0.0f), dir.z) / max(length(vec3(dir.x, max(dir.y, 0.0f), dir.z)), 1e-4f));
    vec3 color = above;
    // the blue hour: after the sunset the sky overhead is lit by light scattered many times, deep blue
    float blueHour = smoothstep(-0.26f, -0.04f, realSunDir.y) * (1.0f - smoothstep(-0.02f, 0.1f, realSunDir.y));
    color += blueHour * vec3(0.035f, 0.07f, 0.18f) * (intensity / 22.0f) * (0.35f + 0.65f * max(dir.y, 0.0f));
    if (dir.y < 0.0f) {
        vec3 zenith = scatter(vec3(0.0f, 1.0f, 0.0f));
        float sunlight = max(realSunDir.y, 0.0f) * intensity * 0.012f;
        vec3 groundColor = vec3(0.16f, 0.15f, 0.12f) * (vec3(sunlight) + zenith * 2.5f);
        color = mix(above, groundColor, smoothstep(0.0f, 0.25f, -dir.y));
    }
    // near the horizon the light has been scattered many times and by more haze: paler than one bounce gives
    float grey = dot(color, vec3(0.2126f, 0.7152f, 0.0722f));
    color = mix(color, vec3(grey), 0.35f * (1.0f - smoothstep(0.0f, 0.25f, abs(dir.y))));
    // clouds over all the sky: the colors give way to a grey of the same brightness
    color = mix(color, vec3(grey) * vec3(0.92f, 0.95f, 1.0f) * 0.85f, overcast * 0.85f);
    fColor = vec4(color, 1.0f);
}
