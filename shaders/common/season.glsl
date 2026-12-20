// the season (Lighting.cpp): 0 spring, 1 summer, 2 autumn, 3 winter. Green things change color: fresh in
// spring, yellow, orange and red tree by tree in autumn, dry and brown in winter; the leafy trees lose
// their leaves in winter (the conifers keep their needles)
uniform int season;

float seasonHash(vec2 p)
{
    return fract(sin(dot(p, vec2(41.3f, 289.1f))) * 15731.743f);
}

// how green a color is: only that much of it changes with the season
float greenness(vec3 c)
{
    return clamp((c.g - max(c.r, c.b)) * 6.0f + 0.3f, 0.0f, 1.0f) * step(max(c.r, c.b), c.g * 1.02f);
}

vec3 seasonColor(vec3 c, vec3 where, bool leaves)
{
    if (season == 1) return c;
    float g = greenness(c);
    if (g <= 0.0f) return c;
    float lum = dot(c, vec3(0.299f, 0.587f, 0.114f));
    vec3 tinted = c;
    if (season == 0) {
        tinted = c * vec3(1.05f, 1.18f, 0.8f) + vec3(0.02f, 0.03f, 0.0f);
    } else if (season == 2) {
        // each tree (a patch of a few meters) its own autumn color; the grass only goes yellow
        float h = seasonHash(floor(where.xz / 5.0f));
        vec3 autumn = h < 0.35f ? vec3(1.0f, 0.78f, 0.22f) : h < 0.7f ? vec3(1.0f, 0.5f, 0.12f)
                    : h < 0.88f ? vec3(0.85f, 0.22f, 0.1f) : vec3(0.55f, 0.6f, 0.2f);
        if (!leaves) autumn = mix(vec3(0.75f, 0.68f, 0.3f), c / max(lum, 1e-3f), 0.35f);
        tinted = lum * autumn * 2.3f;
    } else {
        tinted = lum * vec3(0.95f, 0.82f, 0.6f) * 1.25f;   // dry, straw and brown
    }
    return mix(c, tinted, g);
}
