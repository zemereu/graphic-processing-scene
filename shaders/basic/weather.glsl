uniform float wetness;
uniform float rainAmount;   // 0..1: how hard it rains now (drops in the puddles)
uniform float snowCover;
uniform int groundUse;

// rain drops in the puddles: in each cell of a grid a drop falls at its own moment, a ring widens from it
// and fades; the rings bend the puddle's normal
vec2 rippleSlope(vec2 p)
{
    const float CELL = 0.5f;
    vec2 slope = vec2(0.0f);
    vec2 cell = floor(p / CELL);
    for (int y = -1; y <= 1; y++) {
        for (int x = -1; x <= 1; x++) {
            vec2 c = cell + vec2(x, y);
            float h = fract(sin(dot(c, vec2(127.1f, 311.7f))) * 43758.5453f);
            vec2 center = (c + vec2(fract(h * 13.7f), fract(h * 71.3f))) * CELL;
            float t = fract(time * 1.3f + h);       // the ring's age, 0..1 (a drop per cell every 0.8 s)
            vec2 d = p - center;
            float r = length(d);
            float ring = r - t * 0.45f;             // the ring widens to 45 cm
            float wave = sin(ring * 45.0f) * exp(-ring * ring * 300.0f) * (1.0f - t) * (1.0f - t);
            slope += wave * d / max(r, 1e-3f);
        }
    }
    return slope;
}

// tracks in the snow (SnowTracks.cpp): R = when the spot was last stepped on (snowfall time, plus one),
// G = how much of it was; fresh snow fills them in over a couple of minutes of snowfall
uniform sampler2D snowTracks;
uniform bool snowTracksOn;
uniform float snowfallClock;
uniform float trackHalfSize;

float snowTrack(vec2 xz)
{
    vec2 t = texture(snowTracks, xz / (2.0f * trackHalfSize) + 0.5f).rg;
    if (t.g < 0.01f) return 0.0f;
    float age = max(snowfallClock - (t.r / t.g - 1.0f), 0.0f);
    return clamp(t.g * 1.6f, 0.0f, 1.0f) * exp(-age / 100.0f);
}

float wet = 0.0f;
float puddle = 0.0f;
float snow = 0.0f;

void weatherSurface()
{
    // rain: darker, glossy surfaces, puddles in the hollows
    if (wetness > 0.0f && surfaceMode != 2) {
        vec3 normalWorld = transpose(mat3(view)) * normalEye;
        float up = smoothstep(0.6f, 0.95f, normalWorld.y);
        wet = wetness * mix(0.3f, 1.0f, up);
        vec2 ground = worldPos.xz;
        float n = 0.65f * valueNoise(ground * 0.22f) + 0.35f * valueNoise(ground * 0.9f);
        if (surfaceMode == 0) {
            // the puddles fill the hollows first and shrink back into them as the ground dries
            float level = mix(0.86f, 0.63f, smoothstep(0.25f, 1.0f, wetness));
            puddle = up * smoothstep(level, level + 0.05f, n);
        }
        normalEye = normalize(mix(normalEye, normalize((view * vec4(0.0f, 1.0f, 0.0f, 0.0f)).xyz), puddle));
        if (puddle > 0.0f && rainAmount > 0.0f && length(fPosEye) < 60.0f) {
            vec2 slope = rippleSlope(worldPos.xz) * 0.35f * rainAmount * puddle * smoothstep(60.0f, 20.0f, length(fPosEye));
            normalEye = normalize(normalEye - mat3(view) * vec3(slope.x, 0.0f, slope.y));
        }
        matShininess = mix(matShininess, 250.0f, max(wet, puddle));
        matSpecular = specularStrength * (1.0f + 2.0f * max(wet, puddle));
    }

    // snow settles on what faces up; on the mountains it stays all year
    float mountain = smoothstep(130.0f, 190.0f, worldPos.y + 40.0f * (valueNoise(worldPos.xz * 0.015f) - 0.5f)
                                                + 12.0f * (valueNoise(worldPos.xz * 0.12f) - 0.5f));
    if (max(snowCover, mountain) > 0.0f && surfaceMode != 2) {
        vec3 normalWorld = transpose(mat3(view)) * normalEye;
        float up = smoothstep(mix(0.45f, 0.2f, mountain), mix(0.85f, 0.6f, mountain), normalWorld.y);
        float n = 0.5f * valueNoise(worldPos.xz * 0.6f) + 0.5f * valueNoise(worldPos.xz * 3.0f);
        snow = up * smoothstep(n - 0.08f, n + 0.08f, max(snowCover, mountain) * 1.25f - 0.15f);
        if (groundUse == 1) {
            float slush = valueNoise(worldPos.xz * 0.35f) * 0.6f + valueNoise(worldPos.xz * 2.2f) * 0.4f;
            snow *= 0.55f * smoothstep(0.55f, 0.8f, slush);
            wet = max(wet, 0.75f * snowCover);
        }
        else if (groundUse == 2) {
            snow *= mix(0.65f, 0.95f, valueNoise(worldPos.xz * 1.3f));
        }
        if (snowTracksOn && snow > 0.0f && length(fPosEye) < 150.0f) {
            float track = snowTrack(worldPos.xz);
            snow *= 1.0f - 0.7f * track;   // trodden: thinner, the ground and the slush show through
        }
        normalEye = normalize(mix(normalEye, normalize((view * vec4(0.0f, 1.0f, 0.0f, 0.0f)).xyz), 0.6f * snow));
        matShininess = mix(matShininess, 8.0f, snow);
        matSpecular = mix(matSpecular, 0.15f, snow);
    }
}

void weatherColors(inout vec3 texColor, inout vec3 specColor)
{
    vec3 snowColor = groundUse == 1 ? vec3(0.55f, 0.55f, 0.56f) : (groundUse == 2 ? vec3(0.78f, 0.8f, 0.83f)
                                                                                 : vec3(0.86f, 0.89f, 0.93f));
    texColor = mix(texColor, snowColor, snow);
    specColor = mix(specColor, vec3(0.3f), snow);
    if (wet > 0.0f) {
        texColor *= mix(1.0f, 0.55f, wet) * mix(1.0f, 0.6f, puddle);
        specColor = mix(specColor, vec3(1.0f), max(wet, puddle) * 0.7f);
    }
}

// what a surface reflects: the previous frame's picture where the ray finds something in it, the sky elsewhere
vec3 reflectedColor(vec3 reflected, float skyLod)
{
    vec3 sky = skyColor(vec3(reflected.x, abs(reflected.y), reflected.z), skyLod);
    vec4 ssr = screenSpaceReflection(worldPos, normalize(reflected));
    return mix(sky, ssr.rgb, ssr.a);
}

vec3 wetReflection(vec3 lit)
{
    if (wet > 0.0f) {
        float fresnel = 0.04f + 0.96f * pow(clamp(1.0f - dot(normalEye, viewDir), 0.0f, 1.0f), 5.0f);
        vec3 reflected = transpose(mat3(view)) * reflect(-viewDir, normalEye);
        float amount = clamp(fresnel, 0.0f, 1.0f) * (0.35f * wet + 0.5f * puddle) + 0.1f * puddle;
        if (amount > 0.01f) lit = mix(lit, 0.8f * reflectedColor(reflected, 1.0f), clamp(amount, 0.0f, 0.8f));
    }
    return lit;
}

float iceSnowCover = 0.0f;   // the snow on the frozen lake (water.glsl)

vec3 snowGlitter()
{
    // sparkles: each grain (a cell of a few millimeters near the camera, bigger further away) is a tiny
    // mirror turned its own way; the ones that send the sun (or the moon) into the eye flash. They change
    // as the camera moves. On the snow, and on the drifts on the frozen lake
    float cover = max(snow, surfaceMode == 2 ? iceSnowCover : 0.0f);
    if (cover < 0.3f || groundUse == 1) return vec3(0.0f);
    float dist = length(fPosEye);
    if (dist > 70.0f) return vec3(0.0f);
    float scale = 45.0f / (1.0f + dist * 0.12f);
    vec3 cell = floor(worldPos * scale);
    vec3 r = fract(sin(vec3(dot(cell, vec3(12.9898f, 78.233f, 37.719f)), dot(cell, vec3(39.346f, 11.135f, 83.155f)),
                            dot(cell, vec3(73.156f, 52.235f, 9.151f)))) * 43758.5453f);
    if (r.x < 0.82f) return vec3(0.0f);   // only some grains are faceted
    vec3 l = normalize((view * vec4(lightDir, 0.0f)).xyz);
    vec3 facet = normalize(normalEye + (r - 0.5f) * 1.6f);
    vec3 h = normalize(l + viewDir);
    float glint = pow(max(dot(facet, h), 0.0f), 900.0f) * max(dot(normalEye, l), 0.0f);
    float shadowed = 1.0f - lastSunShadow;
    return glint * lightColor * shadowed * 40.0f * smoothstep(0.3f, 0.7f, cover) * (1.0f - smoothstep(45.0f, 70.0f, dist));
}
