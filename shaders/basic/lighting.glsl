uniform vec3 lightDir;
uniform vec3 lightColor;
#define MAX_POINT_LIGHTS 16
uniform int numPointLights;
uniform vec3 pointLightPos[MAX_POINT_LIGHTS];
uniform vec3 pointLightColor;
// the cars at night: a headlight cone at the front, a dim red glow behind (the nearest ones, Renderer.cpp)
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
const float SKY_AMBIENT = 0.5f;
const float specularStrength = 0.5f;
const float shininess = 32.0f;
// point light attenuation (Lab 8): street lamps reach ~70 m, floodlights ~300 m
const float constantAtt = 1.0f;
const float linearAtt = 0.06f;
const float quadraticAtt = 0.018f;
const float spotLinearAtt = 0.016f;
const float spotQuadraticAtt = 0.0009f;

#include "shadows.glsl"

float matShininess = shininess;
float matSpecular = specularStrength;

vec3 ambient = vec3(0.0f);
vec3 diffuse = vec3(0.0f);
vec3 specular = vec3(0.0f);

void addLight(vec3 lightDirEye, vec3 color, float att, float shadow, float ambientAmount)
{
    ambient += att * ambientStrength * ambientAmount * color;
    diffuse += (1.0f - shadow) * att * max(dot(normalEye, lightDirEye), 0.0f) * color;

    // Blinn-Phong: half vector instead of the reflection vector
    vec3 halfVector = normalize(lightDirEye + viewDir);
    float specCoeff = pow(max(dot(normalEye, halfVector), 0.0f), surfaceMode == 2 ? 300.0f : matShininess);
    specular += (1.0f - shadow) * att * matSpecular * specCoeff * color;
}

void addLights()
{
    vec3 normalWorld = transpose(mat3(view)) * normalEye;
    vec3 skyAbove = skyColor(normalize(vec3(normalWorld.x, max(normalWorld.y, 0.0f) + 0.2f, normalWorld.z)), 6.0f);
    vec3 skyZenith = skyColor(vec3(0.0f, 1.0f, 0.0f), 6.0f);
    vec3 groundBounce = vec3(0.25f, 0.22f, 0.18f) * dot(skyZenith, vec3(0.3f, 0.5f, 0.2f)) * 2.0f;
    ambient += SKY_AMBIENT * mix(groundBounce, skyAbove, 0.5f + 0.5f * normalWorld.y);

    vec3 dirLightEye = normalize((view * vec4(lightDir, 0.0f)).xyz);
    float sunShadow = 1.0f - (1.0f - computeShadow(dirLightEye)) * (1.0f - cloudShadow(worldPos, lightDir));
    addLight(dirLightEye, lightColor, 1.0f, sunShadow, 0.35f);

    if (dot(flashColor, flashColor) > 0.0f) {
        addLight(normalize((view * vec4(flashDirection, 0.0f)).xyz), flashColor, 1.0f, 0.0f, 1.0f);
    }

    for (int i = 0; i < numPointLights; i++) {
        vec3 lightPosEye = (view * vec4(pointLightPos[i], 1.0f)).xyz;
        vec3 toLight = lightPosEye - fPosEye;
        float dist = length(toLight);
        float att = 1.0f / (constantAtt + linearAtt * dist + quadraticAtt * dist * dist);
        addLight(toLight / dist, pointLightColor, att, 0.0f, 1.0f);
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
