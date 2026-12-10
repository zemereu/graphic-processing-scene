uniform bool interior;

const float INTERIOR_FADE_START = 150.0f;   // meters: farther away the room fades into the flat window texture,
const float INTERIOR_FADE_END = 300.0f;     // dimmed to about the rooms' brightness
const float FLAT_WINDOW_DIM = 0.5f;
const float INTERIOR_BRIGHTNESS = 0.35f;    // dimmer than the flat glow, so the room does not burn out to white

float roomHash(float id, float k)
{
    return fract(sin(id * 12.9898f + k * 78.233f) * 43758.5453f);
}

// interior mapping: rooms behind the lit windows without any geometry. The view ray goes on through the
// glass and hits the back wall, a side wall, the floor or the ceiling of a box; the window's UVs give its
// size and orientation, a hash of its index the room's size, colors, furniture, curtain and light
vec3 interiorColor(vec2 uv, vec3 flatColor)
{
    // the window's axes in world space, from how the position changes with the UVs on screen
    // (derivatives first: they need every pixel of the 2x2 block still running)
    vec3 dp1 = dFdx(worldPos);
    vec3 dp2 = dFdy(worldPos);
    vec2 duv1 = dFdx(uv);
    vec2 duv2 = dFdy(uv);
    float fade = smoothstep(INTERIOR_FADE_START, INTERIOR_FADE_END, length(fPosEye));
    flatColor *= FLAT_WINDOW_DIM;
    if (fade >= 1.0f) return flatColor;
    float det = duv1.x * duv2.y - duv1.y * duv2.x;
    if (abs(det) < 1e-10f) return flatColor;
    vec3 dPdu = (dp1 * duv2.y - dp2 * duv1.y) / det;
    vec3 dPdv = (dp2 * duv1.x - dp1 * duv2.x) / det;
    float width = length(dPdu);    // meters per unit of UV: the size of the window
    float height = length(dPdv);
    if (width < 0.3f || width > 8.0f || height < 0.3f || height > 8.0f) return flatColor;   // edges between windows

    vec3 T = dPdu / width;
    vec3 B = dPdv / height;
    vec3 N = normalize(cross(T, B));
    vec3 rayWorld = transpose(mat3(view)) * normalize(fPosEye);
    if (dot(N, rayWorld) < 0.0f) N = -N;   // N points into the building
    vec3 rd = vec3(dot(rayWorld, T), dot(rayWorld, B), dot(rayWorld, N));
    if (rd.z < 0.01f) return flatColor;
    rd += sign(rd) * 1e-5f;

    // the room, in meters: x along the window, y up from its bottom edge, z into the building
    vec2 f = fract(uv);
    vec3 ro = vec3(f.x * width, f.y * height, 0.0f);
    float id = floor(uv.x) + 41.0f * floor(uv.y);
    float r1 = roomHash(id, 1.0f), r2 = roomHash(id, 2.0f), r3 = roomHash(id, 3.0f);
    float r4 = roomHash(id, 4.0f), r5 = roomHash(id, 5.0f);
    float roomWidth = max(width + 0.6f, 3.0f + 2.5f * r1);
    float ceiling = height + 0.35f;
    float floorY = min(ceiling - max(2.7f, height + 0.5f), -0.05f);
    float depth = 3.5f + 3.0f * r2;
    vec3 lo = vec3(0.5f * width - 0.5f * roomWidth, floorY, 0.0f);
    vec3 hi = vec3(0.5f * width + 0.5f * roomWidth, ceiling, depth);
    vec3 tWall = (mix(lo, hi, step(0.0f, rd)) - ro) / rd;   // the distance to the wall it heads for on each axis
    float t = min(min(tWall.x, tWall.y), tWall.z);
    vec3 p = ro + rd * t;
    vec3 q = (p - lo) / (hi - lo);   // 0..1 inside the room

    vec3 walls[4] = vec3[4](vec3(0.80f, 0.72f, 0.56f), vec3(0.62f, 0.70f, 0.58f),
                            vec3(0.64f, 0.70f, 0.78f), vec3(0.82f, 0.64f, 0.58f));
    vec3 wall = walls[int(r3 * 4.0f) % 4];
    vec3 color;
    if (t == tWall.z) {
        color = wall;
        // a wardrobe or a sofa against the back wall
        float center = 0.25f + 0.5f * r4;
        float halfWidth = 0.12f + 0.15f * r5;
        float top = r5 > 0.5f ? 0.75f : 0.35f;
        if (abs(q.x - center) < halfWidth && q.y < top) color = mix(vec3(0.30f, 0.20f, 0.13f), vec3(0.45f, 0.25f, 0.22f), r1);
        // a picture next to it
        else if (abs(q.x - (1.0f - center)) < 0.08f && abs(q.y - 0.6f) < 0.07f) color = vec3(0.35f, 0.45f, 0.40f);
    }
    else if (t == tWall.y) {
        if (rd.y > 0.0f) color = vec3(0.88f, 0.86f, 0.82f);
        else color = vec3(0.42f, 0.27f, 0.15f) * (0.85f + 0.15f * step(0.5f, fract(p.x * 1.4f)));   // parquet
    }
    else {
        color = wall * 0.65f;
    }

    // a lamp in the middle of the ceiling; one room in six has the cold light of a TV or a tube
    vec3 tint = r4 < 0.17f ? vec3(0.65f, 0.78f, 1.0f) : vec3(1.0f, 0.82f, 0.60f);
    vec3 lamp = vec3(0.5f * (lo.x + hi.x), ceiling - 0.4f, 0.5f * depth);
    vec3 toLamp = p - lamp;
    float light = 0.25f + 1.4f / (1.0f + 0.5f * dot(toLamp, toLamp));
    vec3 edges = min(q, 1.0f - q);   // darker along the edges of the face it hit
    if (t == tWall.x) edges.x = 1.0f;
    else if (t == tWall.y) edges.y = 1.0f;
    else edges.z = 1.0f;
    float corner = 0.75f + 0.25f * smoothstep(0.0f, 0.08f, min(min(edges.x, edges.y), edges.z));
    color *= tint * light * corner;
    if (t == tWall.y && rd.y > 0.0f) color += tint * 2.0f * exp(-6.0f * dot(toLamp.xz, toLamp.xz));

    // a curtain on one side of the window, lit from behind
    float side = r2 > 0.5f ? f.x : 1.0f - f.x;
    float curtainWidth = 0.12f + 0.25f * r5;
    float curtain = 1.0f - smoothstep(curtainWidth - 0.03f, curtainWidth, side);
    vec3 cloth = mix(vec3(0.95f, 0.85f, 0.65f), vec3(0.75f, 0.45f, 0.35f), r3) * (0.85f + 0.15f * sin(f.x * 90.0f));
    color = mix(color, cloth * tint * 0.9f, 0.85f * curtain);

    return mix(color * INTERIOR_BRIGHTNESS, flatColor, fade);
}
