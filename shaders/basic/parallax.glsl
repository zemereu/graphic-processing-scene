uniform bool parallax;          // this mesh has a height map (the "disp" line of its material)
uniform bool parallaxEnabled;   // the setting
uniform sampler2D heightTexture;

const float PARALLAX_DEPTH = 0.035f;   // meters from the top of a stone down to the joint
const float PARALLAX_FAR = 40.0f;      // farther away the stones are too small to show it: plain texture

// parallax occlusion mapping: the view ray goes on under the surface, in steps, until it falls below the
// height map; the textures are read where it hit, so the stones hide the joints behind them. The surface's
// axes come from the derivatives (no tangents in the models), in meters per unit of UV
vec2 parallaxUV(vec2 uv)
{
    if (!parallax || !parallaxEnabled) return uv;
    // derivatives first: they need every pixel of the 2x2 block still running
    vec3 dp1 = dFdx(fPosEye);
    vec3 dp2 = dFdy(fPosEye);
    vec2 duv1 = dFdx(uv);
    vec2 duv2 = dFdy(uv);
    float fade = 1.0f - smoothstep(PARALLAX_FAR * 0.6f, PARALLAX_FAR, length(fPosEye));
    float det = duv1.x * duv2.y - duv1.y * duv2.x;
    if (fade <= 0.0f || abs(det) < 1e-12f) return uv;

    vec3 dPdu = (dp1 * duv2.y - dp2 * duv1.y) / det;
    vec3 dPdv = (dp2 * duv1.x - dp1 * duv2.x) / det;
    vec3 N = normalize(cross(dPdu, dPdv));
    vec3 V = normalize(-fPosEye);   // towards the eye
    if (dot(N, V) < 0.0f) N = -N;
    float facing = max(dot(N, V), 0.2f);   // at grazing angles the shift would grow without end

    // the ray's way along the surface while it sinks by PARALLAX_DEPTH, written in U and V
    vec3 along = -(V - N * dot(V, N)) * (PARALLAX_DEPTH * fade / facing);
    float uu = dot(dPdu, dPdu), uv2 = dot(dPdu, dPdv), vv = dot(dPdv, dPdv);
    float a = dot(along, dPdu), b = dot(along, dPdv);
    float d = uu * vv - uv2 * uv2;
    if (abs(d) < 1e-20f) return uv;
    vec2 shift = vec2(a * vv - b * uv2, b * uu - a * uv2) / d;

    int steps = int(mix(28.0f, 8.0f, facing));
    float layer = 1.0f / float(steps);
    vec2 stepUV = shift * layer;
    vec2 current = uv;
    float depth = 0.0f;
    float mapDepth = 1.0f - textureGrad(heightTexture, current, duv1, duv2).r;
    for (int i = 0; i < 32; i++) {
        if (i >= steps || depth >= mapDepth) break;
        current += stepUV;
        depth += layer;
        mapDepth = 1.0f - textureGrad(heightTexture, current, duv1, duv2).r;
    }
    // between the last two steps: where the ray crossed the height map
    vec2 previous = current - stepUV;
    float after = mapDepth - depth;
    float before = (1.0f - textureGrad(heightTexture, previous, duv1, duv2).r) - (depth - layer);
    float t = after / (after - before + 1e-6f);
    return mix(current, previous, clamp(t, 0.0f, 1.0f));
}
