uniform sampler2D shadowMap;
uniform bool shadowsEnabled;
uniform mat4 lightSpaceMatrix;
uniform float shadowTexel;  
uniform float shadowDepthRange;
uniform sampler2DArray spotShadowMaps;
uniform mat4 spotLightSpace[MAX_SPOT_LIGHTS];
uniform int numSpotShadows;
uniform vec2 spotShadowNearFar;

float computeShadow(vec3 lightDirEye)
{
    if (!shadowsEnabled) return 0.0f;
    vec3 p = (lightSpaceMatrix * vec4(worldPos, 1.0f)).xyz * 0.5f + 0.5f;
    if (p.z > 1.0f) return 0.0f;

    float NdotL = clamp(dot(normalEye, lightDirEye), 0.0f, 1.0f);
    float bias = shadowTexel * (1.5f + 4.0f * (1.0f - NdotL)) / shadowDepthRange;

    float shadow = 0.0f;
    vec2 texelSize = 1.0f / vec2(textureSize(shadowMap, 0));
    for (int x = -1; x <= 1; x++) {
        for (int y = -1; y <= 1; y++) {
            float closestDepth = texture(shadowMap, p.xy + vec2(x, y) * texelSize).r;
            shadow += (p.z - bias > closestDepth) ? 1.0f : 0.0f;
        }
    }
    shadow /= 9.0f;

    float edge = max(abs(p.x - 0.5f), abs(p.y - 0.5f)) * 2.0f;
    return shadow * (1.0f - smoothstep(0.8f, 1.0f, edge));
}

float linearDepth(float d)
{
    float n = spotShadowNearFar.x, f = spotShadowNearFar.y;
    return n * f / (f - d * (f - n));
}

float computeSpotShadow(int i, vec3 worldPos, vec3 lightDirEye)
{
    if (i >= numSpotShadows) return 0.0f;
    vec4 p = spotLightSpace[i] * vec4(worldPos, 1.0f);
    if (p.w <= 0.0f) return 0.0f;
    vec3 c = p.xyz / p.w * 0.5f + 0.5f;
    if (c.z > 1.0f) return 0.0f;
    float current = linearDepth(c.z);
    float bias = 0.05f + 0.4f * (1.0f - max(dot(normalEye, lightDirEye), 0.0f)) + 0.002f * current;
    float shadow = 0.0f;
    vec2 texelSize = 1.0f / vec2(textureSize(spotShadowMaps, 0).xy);
    for (int x = -1; x <= 1; x++) {
        for (int y = -1; y <= 1; y++) {
            float closest = linearDepth(texture(spotShadowMaps, vec3(c.xy + vec2(x, y) * texelSize, float(i))).r);
            shadow += (current - bias > closest) ? 1.0f : 0.0f;
        }
    }
    return shadow / 9.0f;
}
