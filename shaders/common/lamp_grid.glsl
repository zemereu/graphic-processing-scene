// all the street lamps of the town (about 700), not only the nearest 16: a grid over the map in which each
// cell lists the lamps whose light reaches it (Lighting.cpp: buildLampGrid). One buffer texture: first a
// texel per cell (where its list starts, how long it is), then the lists (lamp position, range)
uniform bool clusteredLights;
uniform samplerBuffer lampGrid;
uniform vec2 lampGridOrigin;
uniform float lampGridCell;
uniform ivec2 lampGridSize;

const int MAX_LAMPS_PER_PIXEL = 32;

// the cell of a world position: where its list starts and how many lamps it has (0 outside the grid)
ivec2 lampCell(vec3 p)
{
    ivec2 c = ivec2(floor((p.xz - lampGridOrigin) / lampGridCell));
    if (any(lessThan(c, ivec2(0))) || any(greaterThanEqual(c, lampGridSize))) return ivec2(0);
    vec4 cell = texelFetch(lampGrid, c.y * lampGridSize.x + c.x);
    return ivec2(int(cell.x), min(int(cell.y), MAX_LAMPS_PER_PIXEL));
}

// the light falls off as before (constant, linear, quadratic) and is brought to 0 at the lamp's range,
// so a lamp outside the cell's list is never missed
float lampAttenuation(float dist, float range)
{
    float x = dist / range;
    float window = clamp(1.0f - x * x * x * x, 0.0f, 1.0f);
    return window * window / (1.0f + 0.06f * dist + 0.018f * dist * dist);
}
