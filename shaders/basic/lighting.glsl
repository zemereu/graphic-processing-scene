uniform vec3 lightDir;
uniform vec3 lightColor;
#define MAX_POINT_LIGHTS 16
uniform int numPointLights;
uniform vec3 pointLightPos[MAX_POINT_LIGHTS];
uniform vec3 pointLightColor;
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
