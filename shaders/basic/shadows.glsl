uniform sampler2DArray shadowMap;
uniform bool shadowsEnabled;
uniform mat4 lightSpaceMatrices[3];
uniform float cascadeSplits[4];
uniform float cascadeTexel[3];
uniform float cascadeDepthRange[3];
uniform sampler2DArray spotShadowMaps;
uniform mat4 spotLightSpace[MAX_SPOT_LIGHTS];
uniform int numSpotShadows;
uniform vec2 spotShadowNearFar;

// shadow mapping (Lab 9) in cascade i: 0 = lit, 1 = in shadow
float cascadeShadow(int i, float NdotL)
{
    vec3 p = (lightSpaceMatrices[i] * vec4(worldPos, 1.0f)).xyz * 0.5f + 0.5f;
    if (p.z > 1.0f) return 0.0f;

    // bias against shadow acne: ~1 texel, more on surfaces at an angle to the light
    float bias = cascadeTexel[i] * (1.5f + 4.0f * (1.0f - NdotL)) / cascadeDepthRange[i];

    float shadow = 0.0f;
    // PCF: average of 3x3 tests -> soft edges
    vec2 texelSize = 1.0f / vec2(textureSize(shadowMap, 0).xy);
    for (int x = -1; x <= 1; x++) {
        for (int y = -1; y <= 1; y++) {
            float closestDepth = texture(shadowMap, vec3(p.xy + vec2(x, y) * texelSize, float(i))).r;
            shadow += (p.z - bias > closestDepth) ? 1.0f : 0.0f;
        }
    }
    return shadow / 9.0f;
}

// the cascade by distance; over its last 10% it blends into the next one
float computeShadow(vec3 lightDirEye)
{
    if (!shadowsEnabled) return 0.0f;
    float d = -fPosEye.z;
    if (d >= cascadeSplits[3]) return 0.0f;
    int i = d < cascadeSplits[1] ? 0 : (d < cascadeSplits[2] ? 1 : 2);
    float NdotL = clamp(dot(normalEye, lightDirEye), 0.0f, 1.0f);
    float shadow = cascadeShadow(i, NdotL);
    float end = cascadeSplits[i + 1];
    float blendStart = end - 0.1f * (end - cascadeSplits[i]);
    if (d > blendStart) {
        float next = i < 2 ? cascadeShadow(i + 1, NdotL) : 0.0f;
        shadow = mix(shadow, next, (d - blendStart) / (end - blendStart));
    }
    return shadow;
}

// perspective depth -> meters
float linearDepth(float d)
{
    float n = spotShadowNearFar.x, f = spotShadowNearFar.y;
    return n * f / (f - d * (f - n));
}

// floodlight shadow: depths compared in meters, so one bias works near and far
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
