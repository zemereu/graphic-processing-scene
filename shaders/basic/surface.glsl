uniform bool windowLights;

uniform vec2 fadeRange;
uniform float ditherKeep;
uniform bool ditherInvert;
uniform float hour;

// normal mapping without tangents: TBN rebuilt from screen-space derivatives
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

// 4x4 Bayer matrix: a threshold per pixel, for the dithered fades
float bayer4(vec2 fragCoord)
{
    ivec2 p = ivec2(fragCoord) & 3;
    int m[16] = int[16](0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5);
    return (float(m[p.y * 4 + p.x]) + 0.5f) / 16.0f;
}

// is this group of windows lit at this hour?
bool windowGroupOn(float group) {
    float r1 = fract(sin(group * 12.9898f + 1.0f) * 43758.5453f);
    float r2 = fract(sin(group * 78.233f + 2.0f) * 43758.5453f);
    float h = hour < 12.0f ? hour + 24.0f : hour;
    float on = 17.0f + 3.5f * r1;
    float off = r2 > 0.85f ? 36.0f : 21.5f + 5.0f * r2;
    float morning = 29.5f + 1.5f * r2;
    return (h >= on && h < off) || (r1 < 0.35f && h >= morning);
}

bool ditheredOut()
{
    float threshold = bayer4(gl_FragCoord.xy);
    if (fadeRange.y > 0.0f) {
        // x < y: fades out between x and y; x > y: fades in (the billboard trees behind the 3D ones),
        // keeping exactly the pixels the fading out drops
        float t = clamp((length(fPosEye) - min(fadeRange.x, fadeRange.y)) / abs(fadeRange.y - fadeRange.x), 0.0f, 1.0f);
        if (fadeRange.x < fadeRange.y ? threshold >= 1.0f - t : threshold < 1.0f - t) return true;
    }
    return ditherKeep < 1.0f && (ditherInvert ? 1.0f - threshold : threshold) >= ditherKeep;
}
