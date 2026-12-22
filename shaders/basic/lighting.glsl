uniform vec3 lightDir;
uniform vec3 lightColor;
#define MAX_POINT_LIGHTS 16
uniform int numPointLights;
uniform vec3 pointLightPos[MAX_POINT_LIGHTS];
uniform vec3 pointLightColor;
// the cars at night: a headlight cone at the front, a dim red glow behind (the nearest ones, Renderer.cpp)
uniform vec3 brokenLamp;        // the broken street lamp flickers (Lighting.cpp)
uniform float brokenLampLevel;
#define MAX_CAR_LIGHTS 12
uniform int numCarLights;
uniform vec3 carHeadPos[MAX_CAR_LIGHTS];
uniform vec3 carHeadDir[MAX_CAR_LIGHTS];
uniform vec3 carTailPos[MAX_CAR_LIGHTS];
const vec3 HEADLIGHT_COLOR = vec3(2.4f, 2.2f, 1.8f);
const vec3 TAILLIGHT_COLOR = vec3(1.4f, 0.06f, 0.04f);
const float HEADLIGHT_CUTOFF = 0.93f;         // cos of the inner cone (~22 degrees)
const float HEADLIGHT_OUTER_CUTOFF = 0.80f;   // cos of the outer cone (~37 degrees)

// the fireworks: each burst lights the town for a moment (Fireworks.cpp)
#define MAX_FIREWORK_LIGHTS 4
uniform int numFireworkLights;
uniform vec3 fireworkLightPos[MAX_FIREWORK_LIGHTS];
uniform vec3 fireworkLightColor[MAX_FIREWORK_LIGHTS];

#define MAX_SPOT_LIGHTS 4
uniform int numSpotLights;
uniform vec3 spotLightPos[MAX_SPOT_LIGHTS];
uniform vec3 spotLightDir[MAX_SPOT_LIGHTS];
uniform vec3 spotLightColor;
uniform float spotCutOff;
uniform float spotOuterCutOff;

const float ambientStrength = 0.2f;
const float SKY_AMBIENT = 0.55f;
const float specularStrength = 0.5f;   // the weight of the highlights (the rain raises it)
const float shininess = 32.0f;
const float PI = 3.14159265f;

// physically based shading: GGX microfacets (Cook-Torrance), with a roughness and a metalness per material
// (Model3D.cpp). The rain and the snow still work through matShininess, turned into a roughness here
uniform float materialRoughness;   // perceptual: 0 mirror .. 1 chalk
uniform float materialMetalness;
// the light of all the sky: irradiance / pi in 9 spherical harmonics (Atmosphere.cpp), day and night mixed
uniform vec3 skySH[9];
uniform bool specularAAEnabled;
uniform bool foliage;                // leaves: they let the light through
uniform bool translucencyEnabled;
// point light attenuation (Lab 8): street lamps reach ~70 m, floodlights ~300 m
const float constantAtt = 1.0f;
const float linearAtt = 0.06f;
const float quadraticAtt = 0.018f;
const float spotLinearAtt = 0.016f;
const float spotQuadraticAtt = 0.0009f;

#include "shadows.glsl"
#include "../common/lamp_grid.glsl"

float matShininess = shininess;
float matSpecular = specularStrength;

vec3 ambient = vec3(0.0f);
float lastSunShadow = 0.0f;   // the sun's (moon's) shadow here, kept for the snow's sparkles
vec3 diffuse = vec3(0.0f);
vec3 specular = vec3(0.0f);

float pbrAlpha = 0.25f;       // GGX alpha = roughness squared
float pbrRoughness = 0.5f;
vec3 pbrF0 = vec3(0.04f);     // the reflectance looking straight at it: 4% for stone and paint, the color for metal
float pbrMetal = 0.0f;

float roughnessToShininess(float roughness)
{
    float a = max(roughness * roughness, 0.002f);
    return 2.0f / (a * a) - 2.0f;
}

// after the rain and the snow have changed the surface: its alpha, widened where the normal changes faster
// than a pixel (specular antialiasing, Kaplanyan / Toksvig: no sparkling highlights on far normal maps)
void preparePBR(vec3 albedo)
{
    pbrAlpha = sqrt(2.0f / (matShininess + 2.0f));
    if (specularAAEnabled) {
        vec3 dndx = dFdx(normalEye), dndy = dFdy(normalEye);
        float variance = 0.25f * (dot(dndx, dndx) + dot(dndy, dndy));
        pbrAlpha = sqrt(min(pbrAlpha * pbrAlpha + min(2.0f * variance, 0.18f), 1.0f));
    }
    pbrRoughness = sqrt(pbrAlpha);
    pbrMetal = materialMetalness;
    pbrF0 = mix(vec3(0.04f), albedo, pbrMetal);
}

vec3 fresnelSchlick(vec3 f0, float cosTheta)
{
    return f0 + (1.0f - f0) * pow(clamp(1.0f - cosTheta, 0.0f, 1.0f), 5.0f);   // pow of a negative: NaN
}

void addLight(vec3 lightDirEye, vec3 color, float att, float shadow, float ambientAmount)
{
    ambient += att * ambientStrength * ambientAmount * color;
    float nDotL = max(dot(normalEye, lightDirEye), 0.0f);
    if (nDotL <= 0.0f) return;
    vec3 radiance = (1.0f - shadow) * att * nDotL * color;

    vec3 halfVector = normalize(lightDirEye + viewDir);
    float nDotH = max(dot(normalEye, halfVector), 0.0f);
    float nDotV = max(dot(normalEye, viewDir), 1e-3f);
    float a2 = pbrAlpha * pbrAlpha;
    float d = nDotH * nDotH * (a2 - 1.0f) + 1.0f;
    float distribution = a2 / (PI * d * d);                                // GGX: how many microfacets face H
    float k = (pbrRoughness + 1.0f) * (pbrRoughness + 1.0f) / 8.0f;
    float geometry = nDotL / (nDotL * (1.0f - k) + k) * nDotV / (nDotV * (1.0f - k) + k);   // Smith: self-shadowing
    vec3 fresnel = fresnelSchlick(pbrF0, max(dot(viewDir, halfVector), 0.0f));
    vec3 brdf = distribution * geometry * fresnel / (4.0f * nDotL * nDotV);

    diffuse += radiance * (1.0f - fresnel);
    // times pi: the diffuse term here has no 1 / pi either (the lights' colors are set for that)
    specular += radiance * brdf * PI * (matSpecular / specularStrength);
}

// irradiance / pi from the sky's harmonics, for a world-space normal
vec3 skyIrradiance(vec3 n)
{
    vec3 e = skySH[0] * 0.282095f
           + skySH[1] * 0.488603f * n.y + skySH[2] * 0.488603f * n.z + skySH[3] * 0.488603f * n.x
           + skySH[4] * 1.092548f * n.x * n.y + skySH[5] * 1.092548f * n.y * n.z
           + skySH[6] * 0.315392f * (3.0f * n.z * n.z - 1.0f) + skySH[7] * 1.092548f * n.x * n.z
           + skySH[8] * 0.546274f * (n.x * n.x - n.y * n.y);
    return max(e, vec3(0.0f));
}

// the split-sum's second factor, fitted (Karis, mobile): how much of the environment a rough surface reflects
vec3 environmentBRDF(vec3 f0, float roughness, float nDotV)
{
    const vec4 c0 = vec4(-1.0f, -0.0275f, -0.572f, 0.022f);
    const vec4 c1 = vec4(1.0f, 0.0425f, 1.04f, -0.04f);
    vec4 r = roughness * c0 + c1;
    float a004 = min(r.x * r.x, exp2(-9.28f * nDotV)) * r.x + r.y;
    vec2 ab = vec2(-1.04f, 1.04f) * a004 + r.zw;
    return f0 * ab.x + ab.y;
}

// the sky reflected by the surface: the cubemap's blurrier levels for rougher surfaces. Below the horizon
// and down in the streets most of it is hidden by the town: dimmed there
vec3 skyReflection()
{
    vec3 r = transpose(mat3(view)) * reflect(-viewDir, normalEye);
    float lod = max(pbrRoughness * 7.0f, 0.6f);   // above 0.5: without the sun's disk (it is a light already)
    vec3 env = skyColor(normalize(vec3(r.x, max(r.y, -0.2f), r.z)), lod);
    float open = mix(0.25f, 1.0f, smoothstep(-0.1f, 0.5f, r.y));
    return env * open * environmentBRDF(pbrF0, pbrRoughness, max(dot(normalEye, viewDir), 1e-3f));
}

void addLights()
{
    vec3 normalWorld = transpose(mat3(view)) * normalEye;
    ambient += SKY_AMBIENT * skyIrradiance(normalWorld);

    vec3 dirLightEye = normalize((view * vec4(lightDir, 0.0f)).xyz);
    float sunShadow = 1.0f - (1.0f - computeShadow(dirLightEye)) * (1.0f - cloudShadow(worldPos, lightDir));
    lastSunShadow = sunShadow;
    if (sunShadow < 0.99f && dot(normalWorld, lightDir) > 0.0f) sunShadow = max(sunShadow, 0.85f * contactShadow(lightDir, normalWorld));
    addLight(dirLightEye, lightColor, 1.0f, sunShadow, 0.35f);
    // translucency: a leaf with the sun behind it glows (the light comes through it, scattered), the more
    // the closer the sun is to the line of sight; leaves deep in the shade of the crown get less of it
    if (foliage && translucencyEnabled) {
        float behind = pow(clamp(dot(-viewDir, dirLightEye), 0.0f, 1.0f), 4.0f);
        float through = clamp(dot(-normalEye, dirLightEye), 0.0f, 1.0f);
        diffuse += lightColor * (1.6f * behind + 0.35f * through) * (1.0f - 0.75f * sunShadow) * vec3(1.0f, 1.08f, 0.7f);
    }

    if (dot(flashColor, flashColor) > 0.0f) {
        addLight(normalize((view * vec4(flashDirection, 0.0f)).xyz), flashColor, 1.0f, 0.0f, 1.0f);
    }

    if (clusteredLights && numPointLights > 0) {
        ivec2 cell = lampCell(worldPos);
        bool nearBroken = distance(worldPos, brokenLamp) < 40.0f;
        for (int i = 0; i < cell.y; i++) {
            vec4 lamp = texelFetch(lampGrid, cell.x + i);
            vec3 toLight = (view * vec4(lamp.xyz, 1.0f)).xyz - fPosEye;
            float dist = length(toLight);
            if (dist < lamp.w) {
                int k = lampShadowIndex(lamp.xyz);
                float shadow = k >= 0 ? lampShadow(k, lamp.xyz, toLight / dist) : 0.0f;
                float level = (nearBroken && distance(lamp.xyz, brokenLamp) < 0.05f) ? brokenLampLevel : 1.0f;
                addLight(toLight / dist, pointLightColor, lampAttenuation(dist, lamp.w) * level, shadow, 1.0f);
            }
        }
    } else {
        for (int i = 0; i < numPointLights; i++) {
            vec3 lightPosEye = (view * vec4(pointLightPos[i], 1.0f)).xyz;
            vec3 toLight = lightPosEye - fPosEye;
            float dist = length(toLight);
            float att = 1.0f / (constantAtt + linearAtt * dist + quadraticAtt * dist * dist);
            addLight(toLight / dist, pointLightColor, att, 0.0f, 1.0f);
        }
    }

    for (int i = 0; i < numFireworkLights; i++) {
        vec3 toLight = (view * vec4(fireworkLightPos[i], 1.0f)).xyz - fPosEye;
        float dist = length(toLight);
        addLight(toLight / dist, fireworkLightColor[i], 1.0f / (1.0f + dist * dist), 0.0f, 0.3f);
    }

    for (int i = 0; i < numCarLights; i++) {
        vec3 toHead = carHeadPos[i] - worldPos;
        float dist = length(toHead);
        if (dist < 45.0f) {
            vec3 l = toHead / dist;
            float cone = clamp((dot(-l, carHeadDir[i]) - HEADLIGHT_OUTER_CUTOFF) / (HEADLIGHT_CUTOFF - HEADLIGHT_OUTER_CUTOFF), 0.0f, 1.0f);
            float att = cone / (1.0f + 0.08f * dist + 0.012f * dist * dist) * smoothstep(45.0f, 35.0f, dist);
            if (att > 0.0f) addLight(normalize((view * vec4(l, 0.0f)).xyz), HEADLIGHT_COLOR, att, 0.0f, 1.0f);
        }
        vec3 toTail = carTailPos[i] - worldPos;
        float tailDist = length(toTail);
        if (tailDist < 6.0f) {
            float att = 1.0f / (1.0f + 0.7f * tailDist + 1.2f * tailDist * tailDist) * smoothstep(6.0f, 4.0f, tailDist);
            addLight(normalize((view * vec4(toTail / tailDist, 0.0f)).xyz), TAILLIGHT_COLOR, att, 0.0f, 1.0f);
        }
    }

    for (int i = 0; i < numSpotLights; i++) {
        vec3 lightPosEye = (view * vec4(spotLightPos[i], 1.0f)).xyz;
        vec3 spotDirEye = normalize((view * vec4(spotLightDir[i], 0.0f)).xyz);
        vec3 toLight = lightPosEye - fPosEye;
        float dist = length(toLight);
        vec3 lightDirEye = toLight / dist;

        float theta = dot(-lightDirEye, spotDirEye);
        // spot: smooth falloff between the inner and the outer cone
        float intensity = clamp((theta - spotOuterCutOff) / (spotCutOff - spotOuterCutOff), 0.0f, 1.0f);

        float att = 1.0f / (constantAtt + spotLinearAtt * dist + spotQuadraticAtt * dist * dist);
        float spotShadow = intensity > 0.0f ? computeSpotShadow(i, worldPos, lightDirEye) : 0.0f;
        addLight(lightDirEye, spotLightColor, att * intensity, spotShadow, 1.0f);
    }
}
