uniform samplerCube daySky;
uniform samplerCube nightSky;
uniform float daylight;
uniform float daySkyAngle;
uniform float nightSkyAngle;
uniform float nightSkyBrightness;
uniform vec3 sunDirection;
uniform vec3 flashDirection;
uniform vec3 flashColor;
uniform bool proceduralSky;
uniform vec3 moonDirection;
uniform float moonLit;   // the lit part of its disk

// the moon's disk: a sphere lit by the sun from where the sun really is (the phase), with darker seas;
// the dark part shows faintly (earthshine). Drawn a little bigger than the real one
vec3 moonDisk(vec3 dir)
{
    const float RADIUS = 0.012f;
    vec3 offset = (dir - moonDirection * dot(dir, moonDirection)) / RADIUS;
    float r2 = dot(offset, offset);
    if (dot(dir, moonDirection) <= 0.0f) return vec3(0.0f);
    vec3 glow = vec3(0.6f, 0.65f, 0.75f) * 0.25f * moonLit * pow(max(dot(dir, moonDirection), 0.0f), 2000.0f);
    if (r2 >= 1.0f) return glow;
    vec3 normal = offset - moonDirection * sqrt(1.0f - r2);   // the half facing us
    float lit = smoothstep(-0.05f, 0.08f, dot(normal, sunDirection));
    vec2 p = vec2(dot(offset, normalize(cross(moonDirection, vec3(0.0f, 1.0f, 0.0f)))), offset.y);
    float seas = 0.75f + 0.25f * sin(p.x * 5.1f + 1.3f) * sin(p.y * 4.3f - 0.7f) + 0.1f * sin(p.x * 13.0f + p.y * 9.0f);
    float edge = smoothstep(1.0f, 0.9f, r2);
    return (vec3(1.0f, 0.97f, 0.9f) * 2.2f * lit * seas + vec3(0.02f, 0.025f, 0.035f)) * edge + glow;
}   // the day sky is computed (Atmosphere.cpp): small, as dark as the hour already

vec3 rotateY(vec3 d, float angle)
{
    float c = cos(angle), s = sin(angle);
    return vec3(c * d.x - s * d.z, d.y, s * d.x + c * d.z);
}

vec3 skyColor(vec3 dir, float lod)
{
    // the computed cubemap is 8 times smaller than the photos: the same blur 3 levels sooner
    vec3 day = textureLod(daySky, rotateY(dir, daySkyAngle), proceduralSky ? max(lod - 3.0f, 0.0f) : lod).rgb;
    // HDR sun disk where the real sun is
    if (lod < 0.5f) {
        float s = max(dot(dir, sunDirection), 0.0f);
        float visible = smoothstep(-0.02f, 0.02f, sunDirection.y);
        day += visible * vec3(1.0f, 0.85f, 0.6f) * (8.0f * pow(s, 4000.0f) + 0.6f * pow(s, 300.0f));
    }
    vec3 night = textureLod(nightSky, rotateY(dir, nightSkyAngle), lod).rgb * nightSkyBrightness;
    if (lod < 0.5f && moonDirection.y > -0.05f) night += moonDisk(dir) * smoothstep(-0.05f, 0.02f, dir.y);
    vec3 flash = flashColor * (0.15f + 0.6f * pow(max(dot(dir, flashDirection), 0.0f), 6.0f));
    if (proceduralSky) return night * (1.0f - daylight) + day + flash;
    return mix(night, day, daylight) + flash;
}

// fog color: the sky just above the horizon, blurred
vec3 hazeColor(vec3 dir)
{
    float flatness = length(dir.xz);
    vec2 h = flatness > 1e-4f ? dir.xz / flatness : vec2(0.0f, 1.0f);
    vec3 color = skyColor(vec3(h.x, 0.06f, h.y), 5.0f);
    // looking almost straight down (or up) the horizontal direction swings wildly between neighbouring
    // pixels: blend into the average color of the horizon there
    if (flatness < 0.35f) {
        vec3 average = 0.25f * (skyColor(vec3(1.0f, 0.06f, 0.0f), 5.0f) + skyColor(vec3(-1.0f, 0.06f, 0.0f), 5.0f) +
                                skyColor(vec3(0.0f, 0.06f, 1.0f), 5.0f) + skyColor(vec3(0.0f, 0.06f, -1.0f), 5.0f));
        color = mix(average, color, smoothstep(0.0f, 0.35f, flatness));
    }
    return color;
}
