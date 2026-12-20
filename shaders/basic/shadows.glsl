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
uniform bool softShadows;   // PCSS (High): the penumbra widens with the distance to what casts the shadow

const float SUN_PENUMBRA = 0.02f;         // meters of penumbra per meter between the shadow and its caster
const float BLOCKER_SEARCH = 1.2f;        // meters around the point where the casters are looked for
const vec2 POISSON[16] = vec2[](
    vec2(-0.94201624f, -0.39906216f), vec2(0.94558609f, -0.76890725f), vec2(-0.09418410f, -0.92938870f),
    vec2(0.34495938f, 0.29387760f), vec2(-0.91588581f, 0.45771432f), vec2(-0.81544232f, -0.87912464f),
    vec2(-0.38277543f, 0.27676845f), vec2(0.97484398f, 0.75648379f), vec2(0.44323325f, -0.97511554f),
    vec2(0.53742981f, -0.47373420f), vec2(-0.26496911f, -0.41893023f), vec2(0.79197514f, 0.19090188f),
    vec2(-0.24188840f, 0.99706507f), vec2(-0.81409955f, 0.91437590f), vec2(0.19984126f, 0.78641367f),
    vec2(0.14383161f, -0.14100790f));

// percentage-closer soft shadows: first the average depth of the casters around the point (blocker
// search), then PCF over a disc as wide as the penumbra they make; the disc is turned at random for each
// pixel so the 16 samples do not show as bands
float softCascadeShadow(int i, vec3 p, float bias)
{
    vec2 texelSize = 1.0f / vec2(textureSize(shadowMap, 0).xy);
    float angle = 6.2832f * fract(sin(dot(gl_FragCoord.xy, vec2(12.9898f, 78.233f))) * 43758.5453f);
    mat2 turn = mat2(cos(angle), sin(angle), -sin(angle), cos(angle));
    float search = clamp(BLOCKER_SEARCH / cascadeTexel[i], 1.5f, 12.0f);
    float blockerSum = 0.0f;
    int blockers = 0;
    for (int k = 0; k < 16; k++) {
        float d = texture(shadowMap, vec3(p.xy + turn * POISSON[k] * search * texelSize, float(i))).r;
        if (p.z - bias > d) {
            blockerSum += d;
            blockers++;
        }
    }
    if (blockers == 0) return 0.0f;
    float distanceToCaster = (p.z - blockerSum / float(blockers)) * cascadeDepthRange[i];   // meters
    float radius = clamp(distanceToCaster * SUN_PENUMBRA / cascadeTexel[i], 1.0f, 12.0f);
    float shadow = 0.0f;
    for (int k = 0; k < 16; k++) {
        float d = texture(shadowMap, vec3(p.xy + turn * POISSON[k] * radius * texelSize, float(i))).r;
        shadow += (p.z - bias > d) ? 1.0f : 0.0f;
    }
    return shadow / 16.0f;
}

// shadow mapping (Lab 9) in cascade i: 0 = lit, 1 = in shadow
float cascadeShadow(int i, float NdotL)
{
    vec3 p = (lightSpaceMatrices[i] * vec4(worldPos, 1.0f)).xyz * 0.5f + 0.5f;
    if (p.z > 1.0f) return 0.0f;

    // bias against shadow acne: ~1 texel, more on surfaces at an angle to the light
    float bias = cascadeTexel[i] * (1.5f + 4.0f * (1.0f - NdotL)) / cascadeDepthRange[i];
    if (softShadows && i < 2) return softCascadeShadow(i, p, bias);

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

// the street lamps' shadows: for the 4 lamps nearest to the camera, a cube of 6 shadow maps (512 x 512)
// packed 4 to a layer of the floodlights' array, after the floodlights' 4 layers
#define LAMP_SHADOWS 4
uniform int numLampShadows;
uniform vec3 lampShadowPos[LAMP_SHADOWS];
uniform mat4 lampShadowSpace[LAMP_SHADOWS * 6];
uniform vec2 lampShadowNearFar;

float lampLinearDepth(float d)
{
    float n = lampShadowNearFar.x, f = lampShadowNearFar.y;
    return 2.0f * n * f / (f + n - (d * 2.0f - 1.0f) * (f - n));
}

// which of the shadowed lamps this one is (-1: none)
int lampShadowIndex(vec3 lamp)
{
    for (int k = 0; k < numLampShadows; k++) {
        if (distance(lampShadowPos[k], lamp) < 0.05f) return k;
    }
    return -1;
}

float lampShadow(int k, vec3 lamp, vec3 lightDirEye)
{
    vec3 d = worldPos - lamp;
    vec3 a = abs(d);
    int face = (a.x >= a.y && a.x >= a.z) ? (d.x > 0.0f ? 0 : 1) : (a.y >= a.z ? (d.y > 0.0f ? 2 : 3) : (d.z > 0.0f ? 4 : 5));
    int index = k * 6 + face;
    vec4 p = lampShadowSpace[index] * vec4(worldPos, 1.0f);
    if (p.w <= 0.0f) return 0.0f;
    vec3 c = p.xyz / p.w * 0.5f + 0.5f;
    if (c.z > 1.0f) return 0.0f;
    int tile = index - (index / 4) * 4;
    vec2 corner = vec2(float(tile - (tile / 2) * 2), float(tile / 2)) * 0.5f;
    float layer = float(4 + index / 4);
    float current = lampLinearDepth(c.z);
    float bias = 0.04f + 0.15f * (1.0f - max(dot(normalEye, lightDirEye), 0.0f)) + 0.006f * current;
    vec2 texel = 1.0f / vec2(textureSize(spotShadowMaps, 0).xy);
    float shadow = 0.0f;
    for (int x = -1; x <= 1; x++) {
        for (int y = -1; y <= 1; y++) {
            vec2 uv = corner + clamp(c.xy * 0.5f + vec2(x, y) * texel, vec2(texel), vec2(0.5f) - texel);
            float closest = lampLinearDepth(texture(spotShadowMaps, vec3(uv, layer)).r);
            shadow += (current - bias > closest) ? 1.0f : 0.0f;
        }
    }
    return shadow / 9.0f;
}
