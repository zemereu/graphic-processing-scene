uniform vec3 swayWind;
uniform float swayHeight;
uniform float swayPhase;
uniform bool swayPerVertex;    // the merged trees: each vertex carries its tree's base and height
uniform vec3 treeWind;         // for them: the wind in world space (times the lean per meter of height)
uniform float time;
layout(location=3) in vec4 vTreeBase;   // xyz = base of the tree, w = its height (merged trees only)

// trees bend away from the wind, more towards the top; p relative to the base of the tree
vec3 sway(vec3 p, vec3 wind, float height, float phase)
{
    float h = clamp(p.y / height, 0.0f, 1.0f);
    float gust = 1.0f + 0.5f * sin(time * 1.1f + phase) + 0.25f * sin(time * 2.3f + phase * 1.7f);
    float flutter = 0.15f * sin(time * 5.0f + phase + p.y * 0.8f + p.x * 1.3f) * length(p.xz) / 3.0f;
    return p + wind * (h * h * gust + h * flutter);
}

vec3 windSway(vec3 p)
{
    if (swayPerVertex && vTreeBase.w > 0.0f) {
        float phase = fract(sin(vTreeBase.x * 12.9898f + vTreeBase.z * 78.233f) * 43758.5453f) * 6.2832f;
        return vTreeBase.xyz + sway(p - vTreeBase.xyz, treeWind * vTreeBase.w, vTreeBase.w, phase);
    }
    if (swayHeight <= 0.0f) return p;
    return sway(p, swayWind, swayHeight, swayPhase);
}

uniform float flagWave;
uniform float flagLength;

// flags: waves along the cloth
vec3 flagCloth(vec3 p, out vec3 n)
{
    float u = clamp(p.x / flagLength, 0.0f, 1.0f);
    float s = clamp(flagWave / 8.0f, 0.0f, 1.0f);
    float droop = radians(80.0f) * (1.0f - s) * (1.0f - s);
    float k = 6.2832f / (0.9f * flagLength);
    float phase = k * p.x - (2.5f + 0.6f * flagWave) * time + 0.8f * p.y;
    float a = 0.03f + 0.05f * s;
    float z = flagLength * a * u * sin(phase);
    float dzdx = a * sin(phase) + flagLength * a * u * k * cos(phase);
    float dzdy = flagLength * a * u * 0.8f * cos(phase);
    float c = cos(droop), sn = sin(droop);
    n = normalize(vec3(-dzdx, -dzdy, 1.0f));
    n = vec3(n.x * c + n.y * sn, -n.x * sn + n.y * c, n.z);
    return vec3(p.x * c + p.y * sn, -p.x * sn + p.y * c, z);
}
