// The two skies (skybox.frag draws them, basic.frag / grass*.frag read them for the fog and the reflections): the
// sunset photo and the night photo, cube maps blended by daylight (twilight in between), each turned around the
// vertical so the glow of the sun / moon in it follows the light. Set by setSkyUniforms() (Lighting.cpp).
uniform samplerCube daySky;
uniform samplerCube nightSky;
uniform float daylight;            // 1 = day, 0 = night
uniform float daySkyAngle;         // radians
uniform float nightSkyAngle;
uniform float nightSkyBrightness;  // the night photo is exposed for the stars: darker in the scene
uniform vec3 sunDirection;         // the real sun (world space), also below the horizon
uniform vec3 flashDirection;       // lightning: towards the flash (world space)
uniform vec3 flashColor;           // 0 between flashes

// the sky in a direction (world space)
vec3 rotateY(vec3 d, float angle)
{
    float c = cos(angle), s = sin(angle);
    return vec3(c * d.x - s * d.z, d.y, s * d.x + c * d.z);
}

vec3 skyColor(vec3 dir, float lod)
{
    vec3 day = textureLod(daySky, rotateY(dir, daySkyAngle), lod).rgb;
    // the sun of the photo is painted out (it stays on the horizon, the real one climbs): an HDR sun disk + halo where
    // the sun really is, so it (and its reflection in the water) glows through the bloom; gone once it sets; not in
    // the blurred haze
    if (lod < 0.5f) {
        float s = max(dot(dir, sunDirection), 0.0f);
        float visible = smoothstep(-0.02f, 0.02f, sunDirection.y);
        day += visible * vec3(1.0f, 0.85f, 0.6f) * (8.0f * pow(s, 4000.0f) + 0.6f * pow(s, 300.0f));
    }
    vec3 night = textureLod(nightSky, rotateY(dir, nightSkyAngle), lod).rgb * nightSkyBrightness;
    // lightning: the clouds light up, most around the flash
    vec3 flash = flashColor * (0.15f + 0.6f * pow(max(dot(dir, flashDirection), 0.0f), 6.0f));
    return mix(night, day, daylight) + flash;
}

// haze: the sky just above the horizon in this direction, blurred.
// The fog takes this color, so a distant object fades into exactly the sky behind it.
vec3 hazeColor(vec3 dir)
{
    vec2 h = dot(dir.xz, dir.xz) > 1e-6f ? normalize(dir.xz) : vec2(0.0f, 1.0f);
    return skyColor(vec3(h.x, 0.06f, h.y), 5.0f);
}
