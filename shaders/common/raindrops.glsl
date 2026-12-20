// raindrops on a surface (the camera's lens, the windows): in a grid of cells, some cells hold a drop that
// appears and dries away; in some columns a drop runs down, wobbling, leaving a thin wet trail. Each returns
// the slope of the water's surface (xy, to bend what is seen through it or reflected) and how much drop is
// there (z). p is in cells (about a drop's spacing), y up
float dropHash(vec2 p)
{
    return fract(sin(dot(p, vec2(127.1f, 311.7f))) * 43758.5453f);
}

vec3 staticDrops(vec2 p, float t, float amount)
{
    vec2 cell = floor(p);
    if (dropHash(cell) > amount) return vec3(0.0f);
    vec2 f = fract(p) - 0.5f;
    float life = fract(t * 0.07f + dropHash(cell + 5.1f));
    float size = mix(0.12f, 0.3f, dropHash(cell + 2.3f)) * smoothstep(0.0f, 0.04f, life) * (1.0f - smoothstep(0.7f, 1.0f, life));
    vec2 center = (vec2(dropHash(cell + 1.7f), dropHash(cell + 3.9f)) - 0.5f) * (0.9f - 2.0f * size);
    vec2 d = (f - center) / max(size, 1e-3f);
    float r2 = dot(d, d);
    if (r2 >= 1.0f) return vec3(0.0f);
    float z = sqrt(1.0f - r2);
    return vec3(d / max(z, 0.2f) * 0.5f, z);
}

vec3 runningDrops(vec2 p, float t, float amount)
{
    const float SECTION = 6.0f;   // a drop runs down this many cells, then another starts at the top
    float column = floor(p.x);
    float h = dropHash(vec2(column, 3.1f));
    if (h > amount * 0.5f) return vec3(0.0f);
    float speed = mix(0.5f, 1.4f, dropHash(vec2(column, 8.7f)));
    float y = mod(p.y, SECTION);
    float head = (1.0f - fract(t * speed * 0.12f + h)) * SECTION;
    float wobble = 0.12f * sin(p.y * 2.3f + h * 20.0f);
    float x = fract(p.x) - 0.5f - wobble;
    // the head: a drop a little longer than wide
    vec2 d = vec2(x, (y - head) * 0.75f) / 0.2f;
    float r2 = dot(d, d);
    if (r2 < 1.0f) {
        float z = sqrt(1.0f - r2);
        return vec3(d / max(z, 0.2f) * 0.5f, z);
    }
    // the trail above it: thin, drying up
    float above = y - head;
    if (above > 0.0f && above < 2.0f && abs(x) < 0.04f) {
        float z = (1.0f - above / 2.0f) * (1.0f - abs(x) / 0.04f) * 0.5f;
        return vec3(x / 0.04f * 0.3f, 0.0f, z);
    }
    return vec3(0.0f);
}

vec3 raindrops(vec2 p, float t, float amount)
{
    vec3 a = staticDrops(p, t, amount);
    vec3 b = staticDrops(p * 1.9f + 17.3f, t * 1.3f, amount * 0.8f);
    vec3 c = runningDrops(p * 0.8f + vec2(0.37f, 0.0f), t, amount);
    vec3 best = a.z > b.z ? a : b;
    return c.z > best.z ? c : best;
}
