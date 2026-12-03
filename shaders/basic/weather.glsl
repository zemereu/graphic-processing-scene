// basic.frag: the weather on the surfaces. The rain wets them and leaves puddles, the snow settles on what faces the
// sky (and stays all year on the mountains). Uses the fragment's worldPos, fPosEye, normalEye and viewDir (basic.frag).

// rain: 0 = dry, 1 = soaked (grows while it rains, dries slowly after; Weather.cpp)
uniform float wetness;
// snow: 0 = none, 1 = everything facing the sky is white (grows while it snows, melts after; Weather.cpp)
uniform float snowCover;
uniform int groundUse;   // 1: a road (the traffic clears the snow: slush), 2: a sidewalk / path (trodden snow)

float wet = 0.0f;      // 0 = dry, 1 = soaked
float puddle = 0.0f;   // 1 = standing water
float snow = 0.0f;     // 1 = covered

// how wet / snowy this fragment is; the water and the snow change its normal and its highlights
void weatherSurface()
{
    // rain: what faces the sky gets fully wet, the walls only a little; on the hard surfaces (not on the terrain: the
    // soil drinks it) water gathers in puddles in the hollows (value noise): still water, a flat mirror.
    // Wet surfaces are darker and glossy (sharp highlights, reflect the sky)
    if (wetness > 0.0f && surfaceMode != 2) {
        vec3 normalWorld = transpose(mat3(view)) * normalEye;
        float up = smoothstep(0.6f, 0.95f, normalWorld.y);
        wet = wetness * mix(0.3f, 1.0f, up);
        vec2 ground = worldPos.xz;
        float n = 0.65f * valueNoise(ground * 0.22f) + 0.35f * valueNoise(ground * 0.9f);
        if (surfaceMode == 0) {
            puddle = up * smoothstep(0.64f, 0.69f, n) * smoothstep(0.4f, 1.0f, wetness);
        }
        normalEye = normalize(mix(normalEye, normalize((view * vec4(0.0f, 1.0f, 0.0f, 0.0f)).xyz), puddle));
        matShininess = mix(shininess, 250.0f, max(wet, puddle));
        matSpecular = specularStrength * (1.0f + 2.0f * max(wet, puddle));
    }

    // snow settles on what faces the sky: first in patches (value noise), then everywhere; it smooths the surface
    // on the mountains the snow stays all year: above a snow line (150 - 190 m, wavy), on what is not too steep
    float mountain = smoothstep(130.0f, 190.0f, worldPos.y + 40.0f * (valueNoise(worldPos.xz * 0.015f) - 0.5f)
                                                + 12.0f * (valueNoise(worldPos.xz * 0.12f) - 0.5f));
    if (max(snowCover, mountain) > 0.0f && surfaceMode != 2) {
        vec3 normalWorld = transpose(mat3(view)) * normalEye;
        float up = smoothstep(mix(0.45f, 0.2f, mountain), mix(0.85f, 0.6f, mountain), normalWorld.y);   // high up, on steeper slopes too
        float n = 0.5f * valueNoise(worldPos.xz * 0.6f) + 0.5f * valueNoise(worldPos.xz * 3.0f);
        snow = up * smoothstep(n - 0.08f, n + 0.08f, max(snowCover, mountain) * 1.25f - 0.15f);
        if (groundUse == 1) {
            // the roads: the traffic keeps them mostly clear, a little slush left in patches, the asphalt wet
            float slush = valueNoise(worldPos.xz * 0.35f) * 0.6f + valueNoise(worldPos.xz * 2.2f) * 0.4f;
            snow *= 0.55f * smoothstep(0.55f, 0.8f, slush);
            wet = max(wet, 0.75f * snowCover);
        }
        else if (groundUse == 2) {
            snow *= mix(0.65f, 0.95f, valueNoise(worldPos.xz * 1.3f));   // trodden: thinner, uneven
        }
        normalEye = normalize(mix(normalEye, normalize((view * vec4(0.0f, 1.0f, 0.0f, 0.0f)).xyz), 0.6f * snow));
        matShininess = mix(matShininess, 8.0f, snow);    // matte, a broad soft sheen
        matSpecular = mix(matSpecular, 0.15f, snow);
    }
}

// the colors under the snow and the water
void weatherColors(inout vec3 texColor, inout vec3 specColor)
{
    // the snow: white (the slush on the roads greyer, the trodden snow a little grey)
    vec3 snowColor = groundUse == 1 ? vec3(0.55f, 0.55f, 0.56f) : (groundUse == 2 ? vec3(0.78f, 0.8f, 0.83f)
                                                                                 : vec3(0.86f, 0.89f, 0.93f));
    texColor = mix(texColor, snowColor, snow);
    specColor = mix(specColor, vec3(0.3f), snow);
    if (wet > 0.0f) {
        texColor *= mix(1.0f, 0.55f, wet) * mix(1.0f, 0.6f, puddle);   // water fills the pores: darker
        specColor = mix(specColor, vec3(1.0f), max(wet, puddle) * 0.7f);
    }
}

// the wet film and the puddles reflect the sky
vec3 wetReflection(vec3 lit)
{
    if (wet > 0.0f) {
        // Fresnel: much more at grazing angles
        float fresnel = 0.04f + 0.96f * pow(1.0f - max(dot(normalEye, viewDir), 0.0f), 5.0f);
        vec3 reflected = transpose(mat3(view)) * reflect(-viewDir, normalEye);
        reflected.y = abs(reflected.y);
        float amount = clamp(fresnel, 0.0f, 1.0f) * (0.35f * wet + 0.5f * puddle) + 0.1f * puddle;
        lit = mix(lit, 0.8f * skyColor(reflected, 1.0f), clamp(amount, 0.0f, 0.8f));
    }
    return lit;
}

// the snow glitters in the sun
vec3 snowGlitter()
{
    if (snow > 0.5f && groundUse != 1) {
        // the snow glitters: tiny ice crystals turned just right reflect the sun; which ones depends on the
        // point of view, so the glints twinkle as the camera moves
        vec3 cell = floor(worldPos * 40.0f);
        vec3 viewWorld = transpose(mat3(view)) * viewDir;
        float h = fract(sin(dot(cell, vec3(12.9898f, 78.233f, 37.719f)) + dot(floor(viewWorld * 6.0f), vec3(3.1f, 7.7f, 1.3f))) * 43758.5453f);
        float glint = step(0.996f, h) * (snow - 0.5f) * 2.0f * max(dot(normalEye, normalize((view * vec4(lightDir, 0.0f)).xyz)), 0.0f);
        return glint * lightColor * 3.0f * smoothstep(20.0f, 2.0f, length(fPosEye));
    }
    return vec3(0.0f);
}
