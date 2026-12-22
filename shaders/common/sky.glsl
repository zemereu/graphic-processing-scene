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
uniform float skyTime;   // seconds: the stars twinkle, a shooting star now and then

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

float skyHash(vec3 p)
{
    return fract(sin(dot(p, vec3(127.1f, 311.7f, 74.7f))) * 43758.5453f);
}

// sharp stars over the photo's (soft at its resolution): on a grid on the faces of a cube around the sky,
// a star in some of the cells, a few bright, most faint; they twinkle, more near the horizon (through
// more air), bluish or reddish
vec3 starField(vec3 dir)
{
    vec3 a = abs(dir);
    float m = max(a.x, max(a.y, a.z));
    vec2 uv;
    float face;
    if (m == a.x) { uv = dir.yz / dir.x; face = sign(dir.x); }
    else if (m == a.y) { uv = dir.xz / dir.y; face = 2.0f * sign(dir.y); }
    else { uv = dir.xy / dir.z; face = 3.0f * sign(dir.z); }
    const float CELLS = 260.0f;
    vec2 p = uv * CELLS;
    vec2 cell = floor(p);
    float h = skyHash(vec3(cell, face));
    if (h < 0.9f) return vec3(0.0f);
    vec2 center = cell + 0.2f + 0.6f * vec2(skyHash(vec3(cell, face + 9.0f)), skyHash(vec3(cell, face + 17.0f)));
    float d = length(p - center) / 0.2f;   // about a pixel at 1080p
    float magnitude = pow((h - 0.9f) / 0.1f, 7.0f);   // many faint, few bright
    float twinkle = 1.0f + (0.25f + 0.5f * (1.0f - smoothstep(0.05f, 0.4f, dir.y)))
                         * sin(skyTime * (9.0f + 14.0f * skyHash(vec3(cell, face + 3.0f))) + h * 80.0f);
    vec3 tint = mix(vec3(0.75f, 0.85f, 1.0f), vec3(1.0f, 0.82f, 0.65f), skyHash(vec3(cell, face + 5.0f)));
    return tint * exp(-d * d) * (0.05f + 2.5f * magnitude) * max(twinkle, 0.0f);
}

// a shooting star: in a slot of 9 seconds, now and then, a short bright streak across the upper sky
vec3 shootingStars(vec3 dir)
{
    const float SLOT = 9.0f, DURATION = 0.7f;
    float slot = floor(skyTime / SLOT);
    float local = skyTime - slot * SLOT;
    // quasi-random numbers per slot (exact in floats, unlike sin hashes of big numbers)
    vec4 h = fract(slot * vec4(0.6180339f, 0.7548777f, 0.5698403f, 0.4142136f) + vec4(0.1f, 0.2f, 0.3f, 0.7f));
    if (local > DURATION || h.x < 0.55f) return vec3(0.0f);
    float azimuth = h.y * 6.2832f;
    float elevation = 0.45f + 0.6f * h.z;
    vec3 start = vec3(cos(azimuth) * cos(elevation), sin(elevation), sin(azimuth) * cos(elevation));
    float turn = h.w * 6.2832f;
    vec3 side = normalize(cross(start, vec3(0.0f, 1.0f, 0.0f)));
    vec3 up = cross(side, start);
    vec3 along = normalize(side * cos(turn) + up * sin(turn) - up * 0.6f);   // mostly downwards
    float u = local / DURATION;
    float head = u * 0.35f, tail = max(head - 0.1f, 0.0f);
    float phi = atan(dot(dir, along), dot(dir, start));
    if (phi < tail || phi > head || dot(dir, start) < 0.0f) return vec3(0.0f);
    float off = abs(dot(dir, normalize(cross(start, along))));
    float width = 0.0012f;
    float brightness = (phi - tail) / max(head - tail, 1e-4f) * sin(u * 3.14159f);
    return vec3(0.9f, 0.95f, 1.0f) * 4.0f * brightness * exp(-off * off / (width * width));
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
    // the full moon washes out the faint stars and the Milky Way
    float moonWash = 1.0f - 0.5f * moonLit * smoothstep(-0.05f, 0.3f, moonDirection.y);
    vec3 night = textureLod(nightSky, rotateY(dir, nightSkyAngle), lod).rgb * nightSkyBrightness * mix(1.0f, moonWash, 0.6f);
    if (lod < 0.5f && dir.y > -0.02f) {
        float above = smoothstep(-0.02f, 0.08f, dir.y);
        night += (starField(rotateY(dir, nightSkyAngle)) * moonWash + shootingStars(dir)) * above;
    }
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
