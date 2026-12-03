// basic.frag: what decides whether a fragment is drawn (the distance fade and the level of detail crossfade, the lit
// windows' hours) and the normal maps.

// the lit windows (the *_lights models): each window belongs to one of 16 groups, written in its u coordinate
// (tools/window_groups.py: u + 128 * group; the texture repeats); each group has its own hours
uniform bool windowLights;

// fading out instead of popping (Renderer: renderObject): between fadeRange.x and .y meters from the camera the object
// dissolves (a 4x4 ordered dither: some pixels drawn, some not, more and more left out); ditherKeep: the level of
// detail crossfade, the part of the pixels drawn (the full model the ones below, the simplified one, ditherInvert,
// the others)
uniform vec2 fadeRange;
uniform float ditherKeep;
uniform bool ditherInvert;
uniform float hour;   // time of day, 0..24

// normal mapping without tangents in the vertex data: the tangent frame is rebuilt per pixel from the screen-space
// derivatives of the position and of the texture coordinates ("cotangent frame", C. Schueler, ShaderX5)
vec3 perturbNormal(vec3 N, vec3 p, vec2 uv, vec3 mapNormal)
{
    vec3 dp1 = dFdx(p);
    vec3 dp2 = dFdy(p);
    vec2 duv1 = dFdx(uv);
    vec2 duv2 = dFdy(uv);
    vec3 dp2perp = cross(dp2, N);
    vec3 dp1perp = cross(N, dp1);
    vec3 T = dp2perp * duv1.x + dp1perp * duv2.x;
    vec3 B = dp2perp * duv1.y + dp1perp * duv2.y;
    float len = max(dot(T, T), dot(B, B));
    if (len < 1e-20f) {
        return N;
    }
    float invmax = inversesqrt(len);
    return normalize(mat3(T * invmax, B * invmax, N) * mapNormal);
}

// the 4x4 ordered dither (Bayer matrix): a threshold in (0, 1) for each pixel of a 4x4 block
float bayer4(vec2 fragCoord)
{
    ivec2 p = ivec2(fragCoord) & 3;
    int m[16] = int[16](0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5);
    return (float(m[p.y * 4 + p.x]) + 0.5f) / 16.0f;
}

// is a group of windows lit at this hour? lights on between 17:00 and 20:30, off between 21:30 and 02:30 (a few
// stay on all night), and about a third come on again early in the morning, from 05:30
bool windowGroupOn(float group) {
    float r1 = fract(sin(group * 12.9898f + 1.0f) * 43758.5453f);
    float r2 = fract(sin(group * 78.233f + 2.0f) * 43758.5453f);
    float h = hour < 12.0f ? hour + 24.0f : hour;   // evening -> morning without the jump at midnight: 12..36
    float on = 17.0f + 3.5f * r1;
    float off = r2 > 0.85f ? 36.0f : 21.5f + 5.0f * r2;
    float morning = 29.5f + 1.5f * r2;              // 05:30 - 07:00
    return (h >= on && h < off) || (r1 < 0.35f && h >= morning);
}

// is this pixel left out by the distance fade or by the level of detail crossfade?
bool ditheredOut()
{
    float threshold = bayer4(gl_FragCoord.xy);
    if (fadeRange.y > 0.0f) {
        float keep = 1.0f - clamp((length(fPosEye) - fadeRange.x) / (fadeRange.y - fadeRange.x), 0.0f, 1.0f);
        if (threshold >= keep) return true;
    }
    return ditherKeep < 1.0f && (ditherInvert ? 1.0f - threshold : threshold) >= ditherKeep;
}
