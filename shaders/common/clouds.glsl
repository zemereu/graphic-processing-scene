uniform float cloudCover;    // how dark a cloud's shadow is, 0 = no clouds
uniform vec2 cloudOffset;    // meters the clouds have drifted with the wind
uniform float cloudOvercast; // 0..1: rain or snow coming, the clouds spread over the whole sky

const float CLOUD_HEIGHT = 1200.0f;   // meters
const float CLOUD_SIZE = 600.0f;      // meters, about the size of one cloud

float cloudHash(vec2 p)
{
    return fract(sin(dot(p, vec2(269.5f, 183.3f))) * 43758.5453f);
}

float cloudNoise(vec2 p)
{
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0f - 2.0f * f);
    return mix(mix(cloudHash(i), cloudHash(i + vec2(1.0f, 0.0f)), u.x),
               mix(cloudHash(i + vec2(0.0f, 1.0f)), cloudHash(i + vec2(1.0f, 1.0f)), u.x), u.y);
}

// the cloud layer at a point of its plane (world x, z): a noise pattern that drifts with the wind
float cloudNoiseAt(vec2 xz)
{
    vec2 q = (xz - cloudOffset) / CLOUD_SIZE;
    return 0.55f * cloudNoise(q) + 0.3f * cloudNoise(q * 2.07f + 13.1f) + 0.15f * cloudNoise(q * 4.13f + 41.7f);
}

float cloudDensity(float n)
{
    float threshold = mix(0.48f, 0.12f, cloudOvercast);
    return smoothstep(threshold, threshold + 0.14f, n);
}

// cloud shadows: follow the ray from p towards the sun up to the cloud layer
// 0 = in the sun, cloudCover = under a cloud
float cloudShadow(vec3 p, vec3 toSun)
{
    toSun = normalize(toSun);
    if (cloudCover <= 0.0f || toSun.y < 0.05f) return 0.0f;
    vec2 xz = p.xz + toSun.xz / toSun.y * (CLOUD_HEIGHT - p.y);
    return cloudCover * cloudDensity(cloudNoiseAt(xz));
}
