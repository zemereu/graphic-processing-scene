// basic.frag: the lights (Blinn-Phong). The sky's ambient light, the sun / moon (directional, with shadows),
// a lightning flash, the street lamps (point lights) and the floodlights (spot lights, with shadows): each adds its
// part to ambient, diffuse and specular. Uses the fragment's fPosEye, worldPos, normalEye and viewDir (basic.frag).

// directional light (sun by day, moon by night)
uniform vec3 lightDir;
uniform vec3 lightColor;
// point lights (street lamps), positions in world space
#define MAX_POINT_LIGHTS 16
uniform int numPointLights;
uniform vec3 pointLightPos[MAX_POINT_LIGHTS];
uniform vec3 pointLightColor;
// spot lights (floodlights), position and direction in world space
#define MAX_SPOT_LIGHTS 4
uniform int numSpotLights;
uniform vec3 spotLightPos[MAX_SPOT_LIGHTS];
uniform vec3 spotLightDir[MAX_SPOT_LIGHTS];
uniform vec3 spotLightColor;
uniform float spotCutOff;       // cosine of the inner cone angle (full intensity inside)
uniform float spotOuterCutOff;  // cosine of the outer cone angle (no light outside)

const float ambientStrength = 0.2f;
const float SKY_AMBIENT = 0.5f;          // how much of the sky's light reaches a surface as ambient
const float specularStrength = 0.5f;
const float shininess = 32.0f;
// point light attenuation for a range of ~50 m (Lab 8, table 1)
const float constantAtt = 1.0f;
const float linearAtt = 0.09f;
const float quadraticAtt = 0.032f;
// spot light attenuation for a range of ~160 m (Lab 8, table 1)
const float spotLinearAtt = 0.027f;
const float spotQuadraticAtt = 0.0028f;

#include "shadows.glsl"

// shininess / strength of the highlights of this fragment: higher on wet surfaces
float matShininess = shininess;
float matSpecular = specularStrength;

vec3 ambient = vec3(0.0f);
vec3 diffuse = vec3(0.0f);
vec3 specular = vec3(0.0f);

// adds one light's contribution; lightDirEye points from the fragment towards the light;
// shadow (0 = lit, 1 = in shadow) removes the direct light, the ambient part stays; ambientAmount: how much ambient
// light this source gives (the sun little: the sky gives the daylight ambient, see skyAmbient)
void addLight(vec3 lightDirEye, vec3 color, float att, float shadow, float ambientAmount)
{
    ambient += att * ambientStrength * ambientAmount * color;
    diffuse += (1.0f - shadow) * att * max(dot(normalEye, lightDirEye), 0.0f) * color;

    // Blinn-Phong: half vector between light and view direction instead of the reflection vector
    vec3 halfVector = normalize(lightDirEye + viewDir);
    float specCoeff = pow(max(dot(normalEye, halfVector), 0.0f), surfaceMode == 2 ? 300.0f : matShininess);
    specular += (1.0f - shadow) * att * matSpecular * specCoeff * color;
}

// all the lights of the scene, on this fragment
void addLights()
{
    // the light of the sky itself (ambient, from every direction): what the surface sees of the sky, blurred
    // (a very low mipmap = the average over a wide cone): blue from a blue sky, warm at sunset, dark at night;
    // surfaces facing down see the ground instead, which only bounces a little of the light back
    vec3 normalWorld = transpose(mat3(view)) * normalEye;
    vec3 skyAbove = skyColor(normalize(vec3(normalWorld.x, max(normalWorld.y, 0.0f) + 0.2f, normalWorld.z)), 6.0f);
    vec3 skyZenith = skyColor(vec3(0.0f, 1.0f, 0.0f), 6.0f);
    vec3 groundBounce = vec3(0.25f, 0.22f, 0.18f) * dot(skyZenith, vec3(0.3f, 0.5f, 0.2f)) * 2.0f;
    ambient += SKY_AMBIENT * mix(groundBounce, skyAbove, 0.5f + 0.5f * normalWorld.y);

    // directional light: same direction for every fragment, no attenuation
    vec3 dirLightEye = normalize((view * vec4(lightDir, 0.0f)).xyz);
    addLight(dirLightEye, lightColor, 1.0f, computeShadow(dirLightEye), 0.35f);

    // lightning: a directional light for a split second (no shadow map for it)
    if (dot(flashColor, flashColor) > 0.0f) {
        addLight(normalize((view * vec4(flashDirection, 0.0f)).xyz), flashColor, 1.0f, 0.0f, 1.0f);
    }

    // point lights: direction and attenuation depend on the distance to each lamp
    for (int i = 0; i < numPointLights; i++) {
        vec3 lightPosEye = (view * vec4(pointLightPos[i], 1.0f)).xyz;
        vec3 toLight = lightPosEye - fPosEye;
        float dist = length(toLight);
        float att = 1.0f / (constantAtt + linearAtt * dist + quadraticAtt * dist * dist);
        addLight(toLight / dist, pointLightColor, att, 0.0f, 1.0f);
    }

    // spot lights: like point lights, but only inside a cone around the light direction
    for (int i = 0; i < numSpotLights; i++) {
        vec3 lightPosEye = (view * vec4(spotLightPos[i], 1.0f)).xyz;
        vec3 spotDirEye = normalize((view * vec4(spotLightDir[i], 0.0f)).xyz);
        vec3 toLight = lightPosEye - fPosEye;
        float dist = length(toLight);
        vec3 lightDirEye = toLight / dist;

        // angle between the spot direction and the direction towards this fragment;
        // smooth falloff between the inner and the outer cone instead of a hard edge
        float theta = dot(-lightDirEye, spotDirEye);
        float intensity = clamp((theta - spotOuterCutOff) / (spotCutOff - spotOuterCutOff), 0.0f, 1.0f);

        float att = 1.0f / (constantAtt + spotLinearAtt * dist + spotQuadraticAtt * dist * dist);
        float spotShadow = intensity > 0.0f ? computeSpotShadow(i, worldPos, lightDirEye) : 0.0f;
        addLight(lightDirEye, spotLightColor, att * intensity, spotShadow, 1.0f);
    }
}
