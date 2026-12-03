// basic.frag: the shadows. Of the sun / moon: cascaded shadow maps (Lighting.hpp), one layer per cascade, orthographic;
// of the floodlights: one layer per spot light, perspective. Both: PCF over 3x3 texels for soft edges.
// Uses the fragment's worldPos, fPosEye and normalEye (basic.frag).

// shadows of the directional light: cascaded shadow maps (Lighting.hpp), one layer per cascade
uniform sampler2DArray shadowMap;
uniform bool shadowsEnabled;
uniform mat4 lightSpaceMatrices[3];
uniform float cascadeSplits[4];       // where each cascade starts / ends (meters from the camera)
uniform float cascadeTexel[3];        // meters covered by one texel of each cascade
uniform float cascadeDepthRange[3];   // meters between each cascade's near and far planes
// shadows of the floodlights: one layer per spot light, perspective projections
uniform sampler2DArray spotShadowMaps;
uniform mat4 spotLightSpace[MAX_SPOT_LIGHTS];
uniform int numSpotShadows;          // 0 = no floodlight shadows
uniform vec2 spotShadowNearFar;      // near / far planes of their projections (meters)

// shadow mapping: is something closer to the light than this fragment, in cascade i?
float cascadeShadow(int i, float NdotL)
{
    // position seen from the light -> shadow map coordinates in [0, 1] (orthographic: no division needed)
    vec3 p = (lightSpaceMatrices[i] * vec4(worldPos, 1.0f)).xyz * 0.5f + 0.5f;
    if (p.z > 1.0f) return 0.0f;

    // bias against "shadow acne" (a surface shadowing itself): about one texel of this cascade, more on surfaces at
    // an angle to the light; in meters, then as a fraction of the cascade's depth range
    float bias = cascadeTexel[i] * (1.5f + 4.0f * (1.0f - NdotL)) / cascadeDepthRange[i];

    // PCF: average of 3x3 neighbouring tests -> soft shadow edges instead of jagged ones
    float shadow = 0.0f;
    vec2 texelSize = 1.0f / vec2(textureSize(shadowMap, 0).xy);
    for (int x = -1; x <= 1; x++) {
        for (int y = -1; y <= 1; y++) {
            float closestDepth = texture(shadowMap, vec3(p.xy + vec2(x, y) * texelSize, float(i))).r;
            shadow += (p.z - bias > closestDepth) ? 1.0f : 0.0f;
        }
    }
    return shadow / 9.0f;
}

// the cascade is chosen by the fragment's distance from the camera; over the last 10% of a cascade the shadow blends
// into the next one, so the change of resolution is not visible as a line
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
        float next = i < 2 ? cascadeShadow(i + 1, NdotL) : 0.0f;   // after the last one: no shadow
        shadow = mix(shadow, next, (d - blendStart) / (end - blendStart));
    }
    return shadow;
}

// perspective depth -> distance from the light along its axis (meters)
float linearDepth(float d)
{
    float n = spotShadowNearFar.x, f = spotShadowNearFar.y;
    return n * f / (f - d * (f - n));
}

// floodlight i: is something between it and this fragment? The depths are compared as distances in meters, so the
// same bias works near and far (the perspective depth buffer is much finer near the light than far from it)
float computeSpotShadow(int i, vec3 worldPos, vec3 lightDirEye)
{
    if (i >= numSpotShadows) return 0.0f;
    vec4 p = spotLightSpace[i] * vec4(worldPos, 1.0f);
    if (p.w <= 0.0f) return 0.0f;                    // behind the light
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
