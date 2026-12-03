#version 410 core

in vec3 fPosition;
in vec3 fNormal;
in vec2 fTexCoords;

out vec4 fColor;

//matrices
uniform mat4 model;
uniform mat4 view;
uniform mat3 normalMatrix;
// glass (windows): reflects the sky
uniform bool glass;
// car bodies: the texture is grey, the color is given per vehicle
uniform bool paint;
uniform vec3 paintColor;
// light emitted by the object itself (lamp bulbs at night)
uniform vec3 emissiveColor;
// textures
uniform sampler2D diffuseTexture;
uniform sampler2D specularTexture;
uniform sampler2D normalTexture;   // tangent space, OpenGL convention (flat for the objects without one)

// 0 = normal object, 1 = terrain (two texture scales mixed: hides the repetition of the tiles over large areas),
// 2 = water (two normal maps sliding in different directions = moving waves, reflects the sky at grazing angles)
uniform int surfaceMode;
uniform float time;     // seconds, for the waves
// view mode
uniform bool flatShading;
// the fog, the skies (they give the fog its color and are what the water and the windows reflect), noise
#include "common/fog.glsl"
#include "common/sky.glsl"
#include "common/noise.glsl"

const float EMISSIVE_INTENSITY = 2.5f;   // light-emitting surfaces, in HDR

// this fragment (set at the start of main, used by the parts below)
vec3 fPosEye;
vec3 worldPos;
vec3 normalEye;
vec3 viewDir;

#include "basic/surface.glsl"   // dither, lit windows, normal maps
#include "basic/lighting.glsl"  // the lights and their shadows
#include "basic/weather.glsl"   // rain and snow on the surfaces
#include "basic/water.glsl"     // the waves and the reflection

void main()
{
    // eye space: the camera is at the origin
    fPosEye = (view * model * vec4(fPosition, 1.0f)).xyz;
    if (ditheredOut()) discard;
    worldPos = (model * vec4(fPosition, 1.0f)).xyz;
    // flat: face normal from position derivatives (constant across the triangle). Before the alpha test: after a
    // discard the derivatives are undefined (the foliage and the fallen leaves came out black)
    // smooth: normal interpolated between vertices
    // (and a triangle seen edge-on has no area on screen: its smooth normal then, never a NaN that the bloom and the
    //  exposure would spread into black blocks)
    vec3 flatNormal = cross(dFdx(fPosEye), dFdy(fPosEye));
    normalEye = normalize(normalMatrix * fNormal);
    if (flatShading && dot(flatNormal, flatNormal) > 1e-14f) normalEye = normalize(flatNormal);

    if (windowLights && !windowGroupOn(floor(fTexCoords.x / 128.0f))) {
        discard;   // that window is dark now: the window itself (behind) shows through
    }
    // alpha test: the foliage (branch cards, tree billboards) is drawn on quads with transparent texture parts
    // (the smaller mipmaps average the alpha towards 0, so it is scaled up with the mip level, otherwise
    //  the distant trees would disappear)
    vec4 texSample = texture(diffuseTexture, fTexCoords);
    float mipLevel = max(textureQueryLod(diffuseTexture, fTexCoords).x, 0.0f);
    if (texSample.a * (1.0f + 0.25f * mipLevel) < 0.5f) {
        discard;
    }
    if (paint) texSample.rgb *= paintColor;
    viewDir = normalize(-fPosEye);

    // normal map (only in smooth mode: the flat mode shows the polygons)
    vec2 uv = fTexCoords;
    if (!flatShading) {
        vec3 mapNormal;
        if (surfaceMode == 2) {
            mapNormal = waveNormal(uv);
        } else {
            mapNormal = texture(normalTexture, uv).xyz * 2.0f - 1.0f;
            // far away the details are smaller than a pixel: fade the normal map out (less shimmering)
            mapNormal.xy *= 1.0f - 0.7f * smoothstep(60.0f, 400.0f, length(fPosEye));
        }
        normalEye = perturbNormal(normalEye, fPosEye, uv, normalize(mapNormal));
    }

    weatherSurface();   // rain and snow

    if (glass) {   // smooth glass: sharp, strong highlights (the sun glints in the windows)
        matShininess = 300.0f;
        matSpecular = 1.5f;
    }

    addLights();

    vec3 texColor = texSample.rgb;
    if (surfaceMode == 1) {
        // terrain: the same texture at a ~5x larger scale on top: the tiles stop repeating visibly in the distance
        vec3 macro = texture(diffuseTexture, fTexCoords * 0.19f + vec2(0.37f, 0.71f)).rgb;
        float w = 0.3f + 0.3f * smoothstep(30.0f, 400.0f, length(fPosEye));
        texColor = mix(texColor, macro, w);
    }
    vec3 specColor = texture(specularTexture, fTexCoords).rgb;
    weatherColors(texColor, specColor);
    vec3 lit = (ambient + diffuse) * texColor;
    lit = wetReflection(lit);
    if (glass) {
        // windows reflect the sky (Fresnel: little when looked at straight on, a mirror at grazing angles);
        // the glass itself is dark, so what you see is mostly the reflection
        float fresnel = 0.08f + 0.92f * pow(1.0f - max(dot(normalEye, viewDir), 0.0f), 5.0f);
        vec3 reflected = transpose(mat3(view)) * reflect(-viewDir, normalEye);
        reflected.y = abs(reflected.y) * 0.5f + 0.02f;   // below the horizon: the haze, not the photo's water
        lit = mix(lit * 0.6f, skyColor(normalize(reflected), 0.0f), clamp(fresnel + 0.12f, 0.0f, 1.0f));
        specColor = vec3(1.0f);
    }
    if (surfaceMode == 2) lit = waterReflection(lit);
    // no clamping to 1: the scene is HDR, the tone mapping (screen.frag) brings it to the screen; the glowing parts
    // (lit windows, lamp bulbs) are brighter than white, so the bloom makes them shine
    vec3 color = lit + specular * specColor + EMISSIVE_INTENSITY * emissiveColor * texColor;
    color += snowGlitter();

    // the fog: almost clear nearby, thicker with distance (fogMode: linear / exponential / exponential squared)
    float fragmentDistance = length(fPosEye);
    float fogFactor = fogVisibility(fragmentDistance); // 1 = no fog, 0 = only fog
    vec3 viewDirWorld = transpose(mat3(view)) * (fPosEye / fragmentDistance);   // camera -> fragment
    color = mix(hazeColor(viewDirWorld), color, clamp(fogFactor, 0.0f, 1.0f));

    fColor = vec4(color, 1.0f);
}
