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
uniform int debugView;
uniform bool minimapOutput;   // the minimap: tone mapped and gamma encoded here   // 5 normals, 6 shadow cascades, 7 albedo, 8 lighting only (PostProcess.hpp)
uniform bool flatShading;
#include "common/fog.glsl"
#include "common/sky.glsl"
#include "common/noise.glsl"
#include "common/clouds.glsl"

const float EMISSIVE_INTENSITY = 2.5f;
uniform bool triplanarEnabled;
const float TERRAIN_TILE = 12.0f;   // meters per repeat of the terrain's textures (they are mapped from above)

vec3 fPosEye;
vec3 worldPos;
vec3 normalEye;
vec3 viewDir;

#include "basic/surface.glsl"
#include "basic/parallax.glsl"
#include "basic/ssr.glsl"
#include "basic/lighting.glsl"
#include "basic/weather.glsl"
#include "common/season.glsl"
#include "basic/water.glsl"
#include "basic/interior.glsl"
#include "common/raindrops.glsl"
uniform bool evergreen;   // conifers: they keep their needles in winter
uniform bool grass;       // grass props: green, but not leaves
uniform bool windowRain;

// the debug views drawn here (the screen shader shows them as they are)
vec3 debugColor(vec3 albedo)
{
    if (debugView == 5) return transpose(mat3(view)) * normalEye * 0.5f + 0.5f;
    if (debugView == 6) {
        float d = -fPosEye.z;
        vec3 tint = d < cascadeSplits[1] ? vec3(1.0f, 0.3f, 0.3f) : d < cascadeSplits[2] ? vec3(0.3f, 1.0f, 0.3f)
                  : d < cascadeSplits[3] ? vec3(0.3f, 0.4f, 1.0f) : vec3(0.5f);
        return tint * (0.35f + 0.65f * (1.0f - computeShadow(normalize((view * vec4(lightDir, 0.0f)).xyz))));
    }
    if (debugView == 7) return albedo;
    return ambient + diffuse + specular;
}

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
    vec2 uv = parallaxUV(fTexCoords);
    vec4 texSample = texture(diffuseTexture, uv);
    float mipLevel = max(textureQueryLod(diffuseTexture, fTexCoords).x, 0.0f);
    if (texSample.a * (1.0f + 0.25f * mipLevel) < 0.5f) {
        discard;
    }
    // triplanar mapping on the steep slopes of the terrain: mapped from above, the texture stretches down a
    // cliff; there it is also read from the two sides, each weighted by how much the slope faces that way
    float steep = 0.0f;
    if (surfaceMode == 1 && triplanarEnabled) {
        vec3 n = normalize(transpose(mat3(view)) * normalEye);
        steep = 1.0f - smoothstep(0.72f, 0.92f, abs(n.y));
        if (steep > 0.0f) {
            vec3 w = pow(abs(n), vec3(4.0f));
            w /= w.x + w.y + w.z;
            vec4 sides = texture(diffuseTexture, worldPos.zy / TERRAIN_TILE) * w.x + texSample * w.y
                       + texture(diffuseTexture, worldPos.xy / TERRAIN_TILE) * w.z;
            texSample = mix(texSample, sides, steep);
        }
    }
    if (foliage || surfaceMode == 1) {
        if (season == 3 && foliage && !evergreen && !grass) discard;   // the leafy trees are bare in winter
        if (!evergreen) texSample.rgb = seasonColor(texSample.rgb, worldPos, foliage);
    }
    if (paint) texSample.rgb *= instanced ? fInstancePaint : paintColor;
    viewDir = normalize(-fPosEye);

    if (!flatShading) {
        vec3 mapNormal;
        if (surfaceMode == 2) {
            mapNormal = frozen() ? iceNormal() : waveNormal(uv);
        } else {
            mapNormal = texture(normalTexture, uv).xyz * 2.0f - 1.0f;
            mapNormal.xy *= (1.0f - 0.7f * smoothstep(60.0f, 400.0f, length(fPosEye))) * (1.0f - 0.7f * steep);
        }
        normalEye = perturbNormal(normalEye, fPosEye, fTexCoords, normalize(mapNormal));
    }

    matShininess = roughnessToShininess(materialRoughness);
    weatherSurface();

    if (glass) {
        matShininess = 300.0f;
        matSpecular = 1.5f;
        // rain on the windows: drops and runs, bending the reflections; on the walls the rain reaches
        if (windowRain && (rainAmount > 0.0f || wetness > 0.2f) && length(fPosEye) < 60.0f) {
            vec3 n = transpose(mat3(view)) * normalEye;
            if (abs(n.y) < 0.6f) {
                vec3 across = normalize(cross(vec3(0.0f, 1.0f, 0.0f), n));
                vec2 p = vec2(dot(worldPos, across), worldPos.y) * 9.0f;
                vec3 drop = raindrops(p, time, max(rainAmount, 0.5f * wetness) * 0.6f);
                if (drop.z > 0.0f) {
                    vec3 bent = across * drop.x + vec3(0.0f, drop.y, 0.0f);
                    normalEye = normalize(normalEye + mat3(view) * bent * 0.6f);
                }
            }
        }
    }
    if (surfaceMode == 2) matShininess = frozen() ? 140.0f : 300.0f;
    preparePBR(texSample.rgb);

    addLights();
    diffuse += causticLight(transpose(mat3(view)) * normalEye);

    vec3 texColor = texSample.rgb;
    if (surfaceMode == 2) texColor = frozen() ? iceColor() : waterBodyColor(texColor);
    if (surfaceMode == 1) {
        vec3 macro = texture(diffuseTexture, fTexCoords * 0.19f + vec2(0.37f, 0.71f)).rgb;
        float w = 0.3f + 0.3f * smoothstep(30.0f, 400.0f, length(fPosEye));
        texColor = mix(texColor, macro, w);
    }
    if (interior) texColor = interiorColor(fTexCoords, texColor);
    vec3 specColor = texture(specularTexture, uv).rgb;
    weatherColors(texColor, specColor);
    vec3 lit = (ambient + diffuse) * texColor * (1.0f - pbrMetal);
    if (!glass && surfaceMode != 2) lit += skyReflection() * specColor;
    lit = wetReflection(lit);
    if (glass) {
        float fresnel = 0.08f + 0.92f * pow(clamp(1.0f - dot(normalEye, viewDir), 0.0f, 1.0f), 5.0f);
        vec3 reflected = transpose(mat3(view)) * reflect(-viewDir, normalEye);
        vec3 skyDir = normalize(vec3(reflected.x, abs(reflected.y) * 0.5f + 0.02f, reflected.z));
        vec4 ssr = screenSpaceReflection(worldPos, normalize(reflected));
        lit = mix(lit * 0.6f, mix(skyColor(skyDir, 0.0f), ssr.rgb, ssr.a), clamp(fresnel + 0.12f, 0.0f, 1.0f));
        specColor = vec3(1.0f);
    }
    if (surfaceMode == 2) lit = frozen() ? iceReflection(lit) : waterReflection(lit);
    vec3 color = lit + specular * specColor + EMISSIVE_INTENSITY * emissiveColor * texColor;
    color += snowGlitter();

    float fragmentDistance = length(fPosEye);
    float fogFactor = fogVisibility(fragmentDistance)   // 1 = no fog, 0 = only fog
                    * groundFogVisibility(cameraWorldPosition(view), worldPos);
    vec3 viewDirWorld = transpose(mat3(view)) * (fPosEye / fragmentDistance);
    color = mix(hazeColor(viewDirWorld), color, clamp(fogFactor, 0.0f, 1.0f));

    if (debugView >= 5) color = debugColor(texColor);
    if (minimapOutput) color = pow(clamp(color * 0.9f / (color * 0.9f + 0.6f) * 1.6f, 0.0f, 1.0f), vec3(1.0f / 2.2f));
    fColor = vec4(color, 1.0f);
}
