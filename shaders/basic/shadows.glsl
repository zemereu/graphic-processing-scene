// basic.frag: the shadows. Of the sun / moon: one shadow map (Lighting.hpp), orthographic, around the camera;
// of the floodlights: one layer per spot light, perspective. Both: PCF over 3x3 texels for soft edges.
// Uses the fragment's worldPos, fPosEye and normalEye (basic.frag).

// shadow of the directional light (Lab 9)
uniform sampler2D shadowMap;
uniform bool shadowsEnabled;
uniform mat4 lightSpaceMatrix;
uniform float shadowTexel;        // meters covered by one texel of the shadow map
uniform float shadowDepthRange;   // meters between its near and far planes
// shadows of the floodlights: one layer per spot light, perspective projections
uniform sampler2DArray spotShadowMaps;
uniform mat4 spotLightSpace[MAX_SPOT_LIGHTS];
uniform int numSpotShadows;          // 0 = no floodlight shadows
uniform vec2 spotShadowNearFar;      // near / far planes of their projections (meters)

// shadow mapping: is something closer to the light than this fragment?
float computeShadow(vec3 lightDirEye)
{
    if (!shadowsEnabled) return 0.0f;
    // position seen from the light -> shadow map coordinates in [0, 1] (orthographic: no division needed)
    vec3 p = (lightSpaceMatrix * vec4(worldPos, 1.0f)).xyz * 0.5f + 0.5f;
    if (p.z > 1.0f) return 0.0f;   // beyond the far plane: not in the shadow map

    // bias against "shadow acne" (a surface shadowing itself): about one texel, more on surfaces at an angle to the
    // light; in meters, then as a fraction of the shadow map's depth range
    float NdotL = clamp(dot(normalEye, lightDirEye), 0.0f, 1.0f);
    float bias = shadowTexel * (1.5f + 4.0f * (1.0f - NdotL)) / shadowDepthRange;

    // PCF: average of 3x3 neighbouring tests -> soft shadow edges instead of jagged ones
    float shadow = 0.0f;
    vec2 texelSize = 1.0f / vec2(textureSize(shadowMap, 0));
    for (int x = -1; x <= 1; x++) {
        for (int y = -1; y <= 1; y++) {
            float closestDepth = texture(shadowMap, p.xy + vec2(x, y) * texelSize).r;
            shadow += (p.z - bias > closestDepth) ? 1.0f : 0.0f;
        }
    }
    shadow /= 9.0f;

    // the shadow map only covers an area around the camera: the shadows fade out towards its edge
    float edge = max(abs(p.x - 0.5f), abs(p.y - 0.5f)) * 2.0f;
    return shadow * (1.0f - smoothstep(0.8f, 1.0f, edge));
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
