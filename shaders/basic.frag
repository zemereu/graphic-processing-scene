#version 410 core

in vec3 fPosition;
in vec3 fNormal;
in vec2 fTexCoords;
flat in vec3 fInstancePaint;

out vec4 fColor;

uniform mat4 model;
uniform mat4 view;
uniform mat3 normalMatrix;
uniform bool glass;
uniform bool paint;
uniform vec3 paintColor;
uniform bool instanced;   // the paint comes with the instance
uniform vec3 emissiveColor;
uniform sampler2D diffuseTexture;
uniform sampler2D specularTexture;
uniform sampler2D normalTexture;

uniform int surfaceMode;
uniform float time;
uniform bool flatShading;
#include "common/fog.glsl"
#include "common/sky.glsl"
#include "common/noise.glsl"
#include "common/clouds.glsl"

const float EMISSIVE_INTENSITY = 2.5f;

vec3 fPosEye;
vec3 worldPos;
vec3 normalEye;
vec3 viewDir;

#include "basic/surface.glsl"
#include "basic/lighting.glsl"
#include "basic/weather.glsl"
#include "basic/water.glsl"
#include "basic/interior.glsl"

void main()
{
    fPosEye = (view * model * vec4(fPosition, 1.0f)).xyz;
    if (ditheredOut()) discard;
    worldPos = (model * vec4(fPosition, 1.0f)).xyz;
    vec3 flatNormal = cross(dFdx(fPosEye), dFdy(fPosEye));   // flat shading: face normal from the position derivatives
    normalEye = normalize(normalMatrix * fNormal);
    if (flatShading && dot(flatNormal, flatNormal) > 1e-14f) normalEye = normalize(flatNormal);

    // a dark window: discarded, the room behind it shows through
    if (windowLights && !windowGroupOn(floor(fTexCoords.x / 128.0f))) {
        discard;
    }
    vec4 texSample = texture(diffuseTexture, fTexCoords);
    float mipLevel = max(textureQueryLod(diffuseTexture, fTexCoords).x, 0.0f);
    if (texSample.a * (1.0f + 0.25f * mipLevel) < 0.5f) {
        discard;
    }
    if (paint) texSample.rgb *= instanced ? fInstancePaint : paintColor;
    viewDir = normalize(-fPosEye);

    vec2 uv = fTexCoords;
    if (!flatShading) {
        vec3 mapNormal;
        if (surfaceMode == 2) {
            mapNormal = waveNormal(uv);
        } else {
            mapNormal = texture(normalTexture, uv).xyz * 2.0f - 1.0f;
            mapNormal.xy *= 1.0f - 0.7f * smoothstep(60.0f, 400.0f, length(fPosEye));
        }
        normalEye = perturbNormal(normalEye, fPosEye, uv, normalize(mapNormal));
    }

    weatherSurface();

    if (glass) {
        matShininess = 300.0f;
        matSpecular = 1.5f;
    }

    addLights();

    vec3 texColor = texSample.rgb;
    if (surfaceMode == 1) {
        vec3 macro = texture(diffuseTexture, fTexCoords * 0.19f + vec2(0.37f, 0.71f)).rgb;
        float w = 0.3f + 0.3f * smoothstep(30.0f, 400.0f, length(fPosEye));
        texColor = mix(texColor, macro, w);
    }
    if (interior) texColor = interiorColor(fTexCoords, texColor);
    vec3 specColor = texture(specularTexture, fTexCoords).rgb;
    weatherColors(texColor, specColor);
    vec3 lit = (ambient + diffuse) * texColor;
    lit = wetReflection(lit);
    if (glass) {
        float fresnel = 0.08f + 0.92f * pow(1.0f - max(dot(normalEye, viewDir), 0.0f), 5.0f);
        vec3 reflected = transpose(mat3(view)) * reflect(-viewDir, normalEye);
        reflected.y = abs(reflected.y) * 0.5f + 0.02f;
        lit = mix(lit * 0.6f, skyColor(normalize(reflected), 0.0f), clamp(fresnel + 0.12f, 0.0f, 1.0f));
        specColor = vec3(1.0f);
    }
    if (surfaceMode == 2) lit = waterReflection(lit);
    vec3 color = lit + specular * specColor + EMISSIVE_INTENSITY * emissiveColor * texColor;
    color += snowGlitter();

    float fragmentDistance = length(fPosEye);
    float fogFactor = fogVisibility(fragmentDistance);   // 1 = no fog, 0 = only fog
    vec3 viewDirWorld = transpose(mat3(view)) * (fPosEye / fragmentDistance);
    color = mix(hazeColor(viewDirWorld), color, clamp(fogFactor, 0.0f, 1.0f));

    fColor = vec4(color, 1.0f);
}
