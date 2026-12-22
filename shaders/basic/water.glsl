uniform sampler2D reflectionTexture;
uniform bool reflectionsEnabled;
uniform vec2 screenSize;

uniform sampler2D groundMap;   // top-down heights of the world without the water (the grass map, green)
uniform float worldHalfSize;
uniform float waterLevel;

vec2 waveOffset = vec2(0.0f);
float waterDepth = 10.0f;

// three layers of ripples moving in different directions; the finest only near the camera
vec3 waveNormal(vec2 uv)
{
    vec3 n1 = texture(normalTexture, uv + time * vec2(0.031f, 0.017f)).xyz * 2.0f - 1.0f;
    vec3 n2 = texture(normalTexture, uv * 1.73f + vec2(0.4f, 0.2f) - time * vec2(0.012f, -0.026f)).xyz * 2.0f - 1.0f;
    vec3 n3 = texture(normalTexture, uv * 4.3f + vec2(0.7f, 0.1f) + time * vec2(-0.045f, 0.038f)).xyz * 2.0f - 1.0f;
    float fine = 0.6f * (1.0f - smoothstep(20.0f, 120.0f, length(fPosEye)));
    vec2 slope = n1.xy + n2.xy + fine * n3.xy;
    waveOffset = slope * 0.012f;
    return normalize(vec3(slope * 1.6f, n1.z * n2.z));
}

// the water's own color: clear and greenish where it is shallow, dark where it is deep
vec3 waterBodyColor(vec3 texColor)
{
    float ground = texture(groundMap, worldPos.xz / (2.0f * worldHalfSize) + 0.5f).g;
    waterDepth = waterLevel - ground;
    if (waterDepth < -1.0f) waterDepth = 10.0f;   // under a bridge: the map holds the deck
    waterDepth = max(waterDepth, 0.0f);
    vec3 shallow = vec3(0.16f, 0.27f, 0.22f);
    vec3 deep = vec3(0.012f, 0.045f, 0.055f);
    vec3 body = mix(shallow, deep, 1.0f - exp(-waterDepth * 0.45f));
    return mix(texColor, body, 0.75f);
}

// foam where the water meets the shore: broken by noise, drifting slowly, thicker the shallower it gets
float shoreFoam()
{
    float edge = 1.0f - smoothstep(0.0f, 0.9f, waterDepth);
    if (edge <= 0.0f) return 0.0f;
    float n = 0.6f * valueNoise(worldPos.xz * 1.7f + time * vec2(0.21f, 0.13f)) + 0.4f * valueNoise(worldPos.xz * 5.3f - time * 0.3f);
    return edge * smoothstep(1.0f - edge, 1.15f - edge, n) * 0.85f;
}

vec3 waterReflection(vec3 lit)
{
    // Schlick's Fresnel approximation: more reflection at grazing angles
    float fresnel = 0.03f + 0.97f * pow(clamp(1.0f - dot(normalEye, viewDir), 0.0f, 1.0f), 5.0f);
    vec3 reflected = transpose(mat3(view)) * reflect(-viewDir, normalEye);
    reflected.y = abs(reflected.y);
    vec3 skyReflection = skyColor(reflected, 1.0f);
    if (reflectionsEnabled) {
        skyReflection = texture(reflectionTexture, gl_FragCoord.xy / screenSize + waveOffset).rgb;
    }
    lit = mix(lit, skyReflection * 0.8f, clamp(fresnel, 0.0f, 0.6f));
    return mix(lit, (ambient + diffuse) * vec3(0.85f, 0.88f, 0.9f), shoreFoam());
}

// the lake frozen in winter: dark clear ice where it is deep, whiter near the shores, cracked in plates
// (two sizes), drifts of snow on it; it reflects, blurred, where it is bare. No waves
bool frozen()
{
    return season == 3;
}

vec2 iceHash(vec2 p)
{
    return fract(sin(vec2(dot(p, vec2(127.1f, 311.7f)), dot(p, vec2(269.5f, 183.3f)))) * 43758.5453f);
}

// 1 on the cracks: the edges between the cells of a Voronoi pattern
float iceCracks(vec2 p, float width)
{
    vec2 i = floor(p), f = fract(p);
    float d1 = 8.0f, d2 = 8.0f;
    for (int y = -1; y <= 1; y++) {
        for (int x = -1; x <= 1; x++) {
            vec2 g = vec2(x, y);
            vec2 r = g + iceHash(i + g) - f;
            float d = dot(r, r);
            if (d < d1) { d2 = d1; d1 = d; } else if (d < d2) d2 = d;
        }
    }
    return 1.0f - smoothstep(0.0f, width, sqrt(d2) - sqrt(d1));
}

float iceSnow = 0.0f;   // how much snow lies here (iceColor)
float iceCrack = 0.0f;

vec3 iceNormal()
{
    vec2 p = worldPos.xz;
    float e = 0.15f;
    float h = valueNoise(p * 0.6f), hx = valueNoise((p + vec2(e, 0.0f)) * 0.6f), hz = valueNoise((p + vec2(0.0f, e)) * 0.6f);
    return normalize(vec3((h - hx) * 0.12f, (h - hz) * 0.12f, 1.0f));
}

vec3 iceColor()
{
    float ground = texture(groundMap, worldPos.xz / (2.0f * worldHalfSize) + 0.5f).g;
    waterDepth = waterLevel - ground;
    if (waterDepth < -1.0f) waterDepth = 10.0f;
    waterDepth = max(waterDepth, 0.0f);
    float far = smoothstep(25.0f, 120.0f, length(fPosEye));
    // the big cracks only here and there (a noise picks where), the fine ones faint
    float some = smoothstep(0.45f, 0.65f, valueNoise(worldPos.xz * 0.03f + 3.0f));
    iceCrack = max(iceCracks(worldPos.xz / 11.0f, 0.012f) * some, 0.35f * iceCracks(worldPos.xz / 2.7f + 7.0f, 0.02f)) * (1.0f - far);
    float drift = valueNoise(worldPos.xz * 0.045f) * 0.65f + valueNoise(worldPos.xz * 0.21f) * 0.35f;
    float shore = 1.0f - smoothstep(0.3f, 2.5f, waterDepth);
    iceSnow = smoothstep(0.5f, 0.62f, drift + 0.35f * shore + 0.35f * snowCover);
    iceSnowCover = iceSnow;
    vec3 clear = mix(vec3(0.20f, 0.26f, 0.29f), vec3(0.035f, 0.06f, 0.075f), 1.0f - exp(-waterDepth * 0.35f));
    vec3 frost = vec3(0.55f, 0.62f, 0.66f);
    vec3 ice = mix(clear, frost, 0.25f * valueNoise(worldPos.xz * 1.3f) + 0.25f * shore);
    ice = mix(ice, vec3(0.7f, 0.78f, 0.82f), iceCrack * 0.55f);   // the cracks: white, full of air
    return mix(ice, vec3(0.9f, 0.92f, 0.95f), iceSnow);
}

vec3 iceReflection(vec3 lit)
{
    float fresnel = 0.03f + 0.97f * pow(clamp(1.0f - dot(normalEye, viewDir), 0.0f, 1.0f), 5.0f);
    vec3 reflected = transpose(mat3(view)) * reflect(-viewDir, normalEye);
    reflected.y = abs(reflected.y);
    vec3 mirror = skyColor(reflected, 3.0f);
    if (reflectionsEnabled) {   // a few taps: the ice is not a perfect mirror
        vec2 uv = gl_FragCoord.xy / screenSize;
        vec2 blur = vec2(4.0f) / screenSize;
        mirror = 0.25f * (texture(reflectionTexture, uv + blur * vec2(1.0f, 0.3f)).rgb +
                          texture(reflectionTexture, uv - blur * vec2(1.0f, 0.3f)).rgb +
                          texture(reflectionTexture, uv + blur * vec2(-0.3f, 1.0f)).rgb +
                          texture(reflectionTexture, uv - blur * vec2(-0.3f, 1.0f)).rgb);
    }
    float bare = (1.0f - iceSnow) * (1.0f - iceCrack);
    return mix(lit, mirror * 0.7f, clamp(fresnel, 0.0f, 0.45f) * bare);
}

// caustics: the sunlight the waves throw back up dances in a net of bright lines on what is just above the
// water and faces it: the undersides of the bridges, the walls along the river
uniform bool causticsEnabled;
const float WATER_SURFACE_OFFSET = 0.5f;   // the water's mesh is half a meter above waterLevel

float causticPattern(vec2 p, float t)
{
    vec2 q = p;
    float c = 0.0f;
    for (int i = 0; i < 3; i++) {
        q += vec2(sin(q.y * 1.7f + t * 1.1f + float(i)), cos(q.x * 1.5f - t * 0.9f + float(i) * 1.7f)) * 0.6f;
        c += 1.0f / (1.0f + 18.0f * abs(sin(q.x * 1.9f) * sin(q.y * 1.9f)));
    }
    return pow(c / 3.0f, 2.2f);
}

vec3 causticLight(vec3 normalWorld)
{
    if (!causticsEnabled || surfaceMode == 2 || frozen() || length(fPosEye) > 120.0f) return vec3(0.0f);
    float surface = waterLevel + WATER_SURFACE_OFFSET;
    float height = worldPos.y - surface;
    if (height < 0.0f || height > 7.0f || normalWorld.y > 0.4f) return vec3(0.0f);
    // is there water below, in front of this wall, or beside this bridge (the map from above holds the deck)?
    vec2 front = normalize(normalWorld.xz + vec2(1e-4f)) * 2.0f * (1.0f - max(-normalWorld.y, 0.0f));
    float ground = 1e9f;
    vec2 probes[5] = vec2[](front, vec2(12.0f, 0.0f), vec2(-12.0f, 0.0f), vec2(0.0f, 12.0f), vec2(0.0f, -12.0f));
    for (int i = 0; i < 5; i++) {
        ground = min(ground, texture(groundMap, (worldPos.xz + probes[i]) / (2.0f * worldHalfSize) + 0.5f).g);
    }
    if (ground > waterLevel - 0.2f) return vec3(0.0f);
    float pattern = causticPattern(worldPos.xz * 0.9f + worldPos.y * 0.6f, time * 1.4f);
    float sun = max(sunDirection.y, 0.0f);
    float fade = (1.0f - height / 7.0f) * (1.0f - smoothstep(80.0f, 120.0f, length(fPosEye)));
    return lightColor * pattern * sun * fade * 2.5f;
}
