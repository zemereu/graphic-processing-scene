#version 410 core

in vec2 texCoords;
out vec4 fColor;

// the antialiased scene in linear HDR colors (values above 1 for the lamps, the sun...)
uniform sampler2D screenTexture;
uniform sampler2D bloomTexture;
uniform sampler2D godRaysTexture;
uniform sampler2D ssaoTexture;
uniform float bloomStrength;
uniform float godRaysStrength;
uniform float ssaoStrength;
uniform sampler2D giTexture;   // the bounced light (ssgi.frag)
uniform float giStrength;
uniform float exposure;
uniform sampler2D lightBeamsTexture;
uniform float lightBeamsStrength;
uniform bool autoExposure;
uniform sampler2D adaptedTexture;
uniform float exposureKey;
uniform vec2 exposureLimits;
uniform float fade;
uniform float gloom;
uniform float grainSeed;

uniform sampler2D depthTexture;
uniform vec2 nearFar;
uniform float aspect;

// lens flare: a glare and ghosts for the sun and the floodlights that look into the camera
#define MAX_FLARES 6
uniform int flareCount;
uniform vec3 flareSource[MAX_FLARES];   // xy = on the screen (0..1), z = meters from the camera (0 = the sun)
uniform vec3 flareColor[MAX_FLARES];

// photo mode: depth of field, focused on what is in the middle of the screen
uniform sampler2D lensDirt;
uniform sampler3D gradeLut;
uniform int colorGrade;              // 0: none
uniform float lensDirtStrength;
uniform float vignette;
uniform float chromaticAberration;
// heat haze: the air above the power plant's chimneys and, on hot clear afternoons, far away over the
// ground shimmers; the picture behind is shifted a little, back and forth
uniform int heatSources;
uniform vec4 heatSource[4];    // xy on the screen, z the height of the plume on the screen, w meters away
uniform float heatShimmer;     // 0..1: how hot the day is
uniform float hazeTime;
uniform float lensRain;        // 0..1: drops on the lens while it rains (the camera is out in it)
uniform bool depthOfField;
uniform float aperture;

// debug views: 1 depth, 2 ambient occlusion, 3 bloom, 4 god rays and light beams; from 5 on the scene
// shader draws them (normals, cascades...) and they are shown as they are
uniform int debugView;

const vec2 DISC[16] = vec2[](
    vec2(-0.94201624f, -0.39906216f), vec2(0.94558609f, -0.76890725f), vec2(-0.09418410f, -0.92938870f),
    vec2(0.34495938f, 0.29387760f), vec2(-0.91588581f, 0.45771432f), vec2(-0.81544232f, -0.87912464f),
    vec2(-0.38277543f, 0.27676845f), vec2(0.97484398f, 0.75648379f), vec2(0.44323325f, -0.97511554f),
    vec2(0.53742981f, -0.47373420f), vec2(-0.26496911f, -0.41893023f), vec2(0.79197514f, 0.19090188f),
    vec2(-0.24188840f, 0.99706507f), vec2(-0.81409955f, 0.91437590f), vec2(0.19984126f, 0.78641367f),
    vec2(0.14383161f, -0.14100790f));

float linearDepthAt(vec2 uv)
{
    float d = texture(depthTexture, uv).r;
    return nearFar.x * nearFar.y / (nearFar.y - d * (nearFar.y - nearFar.x));
}

// how much of a light is not hidden: 5 x 5 depth samples around it
float flareVisibility(vec3 source)
{
    float visible = 0.0f;
    for (int x = -2; x <= 2; x++) {
        for (int y = -2; y <= 2; y++) {
            vec2 uv = source.xy + vec2(x / aspect, y) * 0.004f;
            float d = texture(depthTexture, uv).r;
            visible += source.z <= 0.0f ? step(0.99999f, d)                         // the sun: only the sky
                                         : step(source.z - 2.0f, linearDepthAt(uv));   // nothing nearer than it
        }
    }
    return visible / 25.0f;
}

vec3 lensFlare(vec2 uv)
{
    const float GHOST_AT[5] = float[](0.4f, 0.7f, 1.15f, 1.5f, 1.9f);
    const float GHOST_SIZE[5] = float[](0.025f, 0.06f, 0.035f, 0.1f, 0.05f);
    const vec3 GHOST_TINT[5] = vec3[](vec3(1.0f, 0.6f, 0.3f), vec3(0.35f, 0.75f, 1.0f), vec3(1.0f, 0.95f, 0.55f),
                                      vec3(0.45f, 1.0f, 0.6f), vec3(0.8f, 0.5f, 1.0f));
    vec2 squash = vec2(aspect, 1.0f);
    vec3 sum = vec3(0.0f);
    for (int i = 0; i < flareCount; i++) {
        vec3 source = flareSource[i];
        float visible = flareVisibility(source);
        if (visible <= 0.0f) continue;
        vec2 d = (uv - source.xy) * squash;
        float glare = exp(-length(d) * 16.0f) * 0.7f + exp(-abs(d.y) * 300.0f) * exp(-abs(d.x) * 2.5f) * 0.35f;
        vec3 c = glare * flareColor[i];
        // ghosts: reflections inside the lens, on the line from the light through the middle of the screen
        vec2 axis = vec2(0.5f) - source.xy;
        for (int g = 0; g < 5; g++) {
            vec2 at = source.xy + axis * GHOST_AT[g];
            float r = length((uv - at) * squash);
            float disc = smoothstep(GHOST_SIZE[g], GHOST_SIZE[g] * 0.75f, r);
            c += disc * 0.06f * GHOST_TINT[g] * flareColor[i];
        }
        sum += c * visible;
    }
    return sum;
}

// how blurred a point is, in screen heights: by how far its depth is from the focus
float circleOfConfusion(float depth, float focus)
{
    return clamp(aperture * abs(depth - focus) / (depth * max(focus, 0.5f)) * 0.5f, 0.0f, 0.02f);
}

// depth of field: each pixel gathers a disc of neighbours as wide as it is out of focus; a sharp neighbour
// in front does not bleed into the blur behind it (its own circle is what counts)
vec2 heatHaze(vec2 uv)
{
    vec2 offset = vec2(0.0f);
    float depth = -1.0f;
    for (int i = 0; i < heatSources; i++) {
        vec4 h = heatSource[i];
        vec2 d = (uv - h.xy) * vec2(aspect, 1.0f);
        float up = d.y / h.z;
        if (up < -0.05f || up > 1.0f) continue;
        float side = abs(d.x) / (h.z * (0.12f + 0.3f * up));
        if (side >= 1.0f) continue;
        if (depth < 0.0f) depth = linearDepthAt(uv);
        if (depth < h.w - 15.0f) continue;   // something nearer than the plume is in front of it
        float a = (1.0f - side) * (1.0f - up) * smoothstep(-0.05f, 0.08f, up);
        vec2 wave = vec2(sin(uv.y / h.z * 40.0f - hazeTime * 7.0f + uv.x * 90.0f), cos(uv.y / h.z * 31.0f - hazeTime * 5.0f));
        offset += wave * a * h.z * 0.012f;
    }
    if (heatShimmer > 0.0f) {
        if (depth < 0.0f) depth = linearDepthAt(uv);
        float a = heatShimmer * smoothstep(150.0f, 600.0f, depth) * (depth < 0.95f * nearFar.y ? 1.0f : 0.0f);
        offset += vec2(sin(uv.y * 700.0f + hazeTime * 9.0f), cos(uv.y * 520.0f - hazeTime * 7.0f + uv.x * 60.0f)) * 0.0007f * a;
    }
    return offset;
}

#include "common/raindrops.glsl"

// a point of a regular hexagon (the shape of a six-bladed aperture): ring k of 3, point i of 6k
vec2 hexPoint(int ring, int i)
{
    float side = float(i / ring);              // which of the 6 sides
    float along = float(i % ring) / float(ring);
    float a0 = side * 1.0471976f, a1 = a0 + 1.0471976f;
    vec2 corner0 = vec2(cos(a0), sin(a0)), corner1 = vec2(cos(a1), sin(a1));
    return mix(corner0, corner1, along) * (float(ring) / 3.0f);
}

// depth of field with hexagonal bokeh: the blur gathers from a hexagon whose size is the circle of
// confusion; the bright samples count more, so lamps and glints out of focus become hexagons
vec3 depthOfFieldColor(vec2 uv)
{
    float focus = linearDepthAt(vec2(0.5f));
    float coc = circleOfConfusion(linearDepthAt(uv), focus);
    vec3 sum = texture(screenTexture, uv).rgb;
    float weight = 1.0f;
    if (coc < 0.0008f) return sum;
    float angle = 0.35f;   // the aperture's turn: the same for every pixel, so the hexagons line up
    mat2 turn = mat2(cos(angle), sin(angle), -sin(angle), cos(angle));
    for (int ring = 1; ring <= 3; ring++) {
        for (int i = 0; i < 6 * ring; i++) {
            vec2 at = uv + turn * hexPoint(ring, i) * coc * vec2(1.0f / aspect, 1.0f);
            float sampleCoc = circleOfConfusion(linearDepthAt(at), focus);
            vec3 c = texture(screenTexture, at).rgb;
            float bright = max(dot(c, vec3(0.2126f, 0.7152f, 0.0722f)) - 1.0f, 0.0f);
            float w = smoothstep(0.0f, coc, sampleCoc + 0.0005f) * (1.0f + 3.0f * bright);
            sum += c * w;
            weight += w;
        }
    }
    return sum / weight;
}

// the "Russian winter" color grade
vec3 gloomGrade(vec3 c)
{
    float lum = dot(c, vec3(0.299f, 0.587f, 0.114f));
    c = mix(vec3(lum), c, 0.12f);
    c *= mix(vec3(0.74f, 0.86f, 0.90f), vec3(0.96f, 0.95f, 0.86f), smoothstep(0.15f, 0.85f, lum));
    c *= 0.82f;
    c = mix(vec3(0.07f, 0.08f, 0.085f), vec3(0.78f, 0.79f, 0.78f), c);
    c = mix(c, vec3(dot(c, vec3(0.333f))), 0.15f);
    float r = length((texCoords - 0.5f) * vec2(1.3f, 1.0f));
    c *= mix(0.45f, 1.0f, smoothstep(0.8f, 0.2f, r));
    float n = fract(sin(dot(texCoords * 1000.0f + grainSeed, vec2(12.9898f, 78.233f))) * 43758.5453f) - 0.5f;
    return clamp(c + n * 0.06f, 0.0f, 1.0f);
}

// ACES tone mapping (Narkowicz fit): HDR -> [0, 1], the highlights roll off smoothly
vec3 acesFilm(vec3 x)
{
    return clamp((x * (2.51f * x + 0.03f)) / (x * (2.43f * x + 0.59f) + 0.14f), 0.0f, 1.0f);
}

void main()
{
    if (debugView >= 5) {   // drawn by the scene shader: shown as it is
        fColor = vec4(texture(screenTexture, texCoords).rgb, 1.0f);
        return;
    }
    if (debugView == 1) {
        fColor = vec4(vec3(pow(clamp(linearDepthAt(texCoords) / 600.0f, 0.0f, 1.0f), 0.5f)), 1.0f);
        return;
    }
    if (debugView == 2) {
        fColor = vec4(vec3(texture(ssaoTexture, texCoords).r), 1.0f);
        return;
    }
    if (debugView == 3) {
        fColor = vec4(acesFilm(texture(bloomTexture, texCoords).rgb), 1.0f);
        return;
    }
    if (debugView == 4) {
        fColor = vec4(acesFilm(texture(godRaysTexture, texCoords).rgb + texture(lightBeamsTexture, texCoords).rgb), 1.0f);
        return;
    }
    float ao = mix(1.0f, texture(ssaoTexture, texCoords).r, ssaoStrength);
    vec2 sceneUv = texCoords + heatHaze(texCoords);
    // drops on the lens: each one a small lens that shows the scene behind it bent (and upside down)
    float onDrop = 0.0f;
    if (lensRain > 0.0f) {
        vec3 drop = raindrops(texCoords * vec2(aspect, 1.0f) * 9.0f, hazeTime, lensRain * 0.55f);
        if (drop.z > 0.0f) {
            sceneUv -= drop.xy * 0.035f;
            onDrop = drop.z;
        }
    }
    vec3 scene = depthOfField ? depthOfFieldColor(sceneUv) : texture(screenTexture, sceneUv).rgb;
    // chromatic aberration: a cheap lens bends red and blue a little differently, more towards the corners
    vec2 fromCenter = texCoords - 0.5f;
    if (chromaticAberration > 0.0f && !depthOfField) {
        vec2 shift = fromCenter * dot(fromCenter, fromCenter) * 4.0f * chromaticAberration / 0.5f;
        scene.r = texture(screenTexture, sceneUv + shift).r;
        scene.b = texture(screenTexture, sceneUv - shift).b;
    }
    if (onDrop > 0.0f) scene *= mix(0.75f, 1.05f, onDrop);   // the edges of a drop are darker
    float e = exposure;
    if (autoExposure) {
        float averageLuminance = exp(texelFetch(adaptedTexture, ivec2(0), 0).r);
        e = clamp(exposureKey / averageLuminance, exposureLimits.x, exposureLimits.y);
    }
    if (giStrength > 0.0f) {
        // the bounced light on the surface's own color: the color is guessed from the lit picture (exposed)
        vec3 albedo = clamp(scene * e * 1.5f, 0.0f, 0.9f);
        scene += albedo * texture(giTexture, sceneUv).rgb * giStrength;
    }
    vec3 bloom = texture(bloomTexture, texCoords).rgb;
    vec3 hdr = scene * ao + lensFlare(texCoords)
             + bloomStrength * bloom * (1.0f + lensDirtStrength * texture(lensDirt, texCoords).r)   // the bloom lights the dirt
             + godRaysStrength * texture(godRaysTexture, texCoords).rgb
             + lightBeamsStrength * texture(lightBeamsTexture, texCoords).rgb;
    vec3 color = acesFilm(hdr * e);
    // the vignette: the corners a little darker, as through a real lens
    if (vignette > 0.0f) color *= 1.0f - vignette * smoothstep(0.25f, 0.85f, length(fromCenter * vec2(aspect, 1.0f)) / max(aspect, 1.0f) * 1.4f);
    // the color grade, looked up in display space (where the table was made)
    if (colorGrade > 0) {
        vec3 display = pow(clamp(color, 0.0f, 1.0f), vec3(1.0f / 2.2f));
        display = texture(gradeLut, display * (31.0f / 32.0f) + 0.5f / 32.0f).rgb;
        color = pow(display, vec3(2.2f));
    }
    if (gloom > 0.0f) {
        vec3 display = pow(color, vec3(1.0f / 2.2f));
        color = pow(mix(display, gloomGrade(display), gloom), vec3(2.2f));
    }
    fColor = vec4(color * pow(1.0f - fade, 2.2f), 1.0f);
}
