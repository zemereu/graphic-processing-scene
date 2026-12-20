// screen-space reflections: the reflected ray is followed through the previous frame's picture (its color
// and depth, kept after the resolve); where it passes behind a surface of that picture, the color there is
// what the surface reflects. Only what was on screen can be reflected: elsewhere the sky stays
uniform bool ssrEnabled;
uniform mat4 prevViewProj;   // the previous frame's camera
uniform sampler2D prevColor;
uniform sampler2D prevDepth;
uniform float prevNear;
uniform float prevFar;

const int SSR_STEPS = 32;
const int SSR_REFINE = 5;
const float SSR_MAX_DISTANCE = 250.0f;   // meters from the camera: farther, the sky only

float ssrLinearDepth(float d)
{
    return prevNear * prevFar / (prevFar - d * (prevFar - prevNear));
}

// where p falls in the previous frame: uv and its distance along the view axis
vec3 ssrProject(vec3 p)
{
    vec4 clip = prevViewProj * vec4(p, 1.0f);
    return vec3(clip.xy / clip.w * 0.5f + 0.5f, clip.w);
}

// rgb = the reflected color, a = how sure (0 = not found, use the sky)
vec4 screenSpaceReflection(vec3 origin, vec3 dir)
{
    if (!ssrEnabled || length(fPosEye) > SSR_MAX_DISTANCE) return vec4(0.0f);
    float stepLength = max(0.25f, 0.01f * length(fPosEye));
    vec3 previous = origin + dir * 0.05f;
    for (int i = 0; i < SSR_STEPS; i++) {
        vec3 p = previous + dir * stepLength;
        vec3 s = ssrProject(p);
        if (s.z <= 0.0f || any(lessThan(s.xy, vec2(0.0f))) || any(greaterThan(s.xy, vec2(1.0f)))) break;
        float behind = s.z - ssrLinearDepth(texture(prevDepth, s.xy).r);
        if (behind > 0.0f) {
            if (behind > 2.0f * stepLength + 1.0f) break;   // behind something thick in front: not what we see
            vec3 a = previous, b = p;   // the surface is between the last two steps: halve the gap
            for (int j = 0; j < SSR_REFINE; j++) {
                vec3 mid = 0.5f * (a + b);
                vec3 m = ssrProject(mid);
                if (m.z - ssrLinearDepth(texture(prevDepth, m.xy).r) > 0.0f) b = mid; else a = mid;
            }
            vec2 uv = ssrProject(b).xy;
            vec2 edge = min(uv, 1.0f - uv);
            float confidence = smoothstep(0.0f, 0.08f, min(edge.x, edge.y))   // fades out at the screen's edges
                             * (1.0f - float(i) / float(SSR_STEPS))
                             * (1.0f - smoothstep(0.6f * SSR_MAX_DISTANCE, SSR_MAX_DISTANCE, length(fPosEye)));
            return vec4(texture(prevColor, uv).rgb, confidence);
        }
        previous = p;
        stepLength *= 1.15f;
    }
    return vec4(0.0f);
}

// contact shadows: the short shadows the shadow map is too coarse for (under a car, a bench, at the foot of
// a pole, in the joints of a facade). From the point a few steps towards the sun through the previous
// frame's depth: if one of them is just behind something there, the sun is blocked
uniform bool contactShadowsEnabled;
const int CONTACT_STEPS = 10;

float contactShadow(vec3 toSun, vec3 normalWorld)
{
    float dist = length(fPosEye);
    if (!contactShadowsEnabled || dist > 70.0f) return 0.0f;
    float rayLength = 0.5f + 0.012f * dist;
    float stepLength = rayLength / float(CONTACT_STEPS);
    float jitter = fract(52.9829189f * fract(dot(gl_FragCoord.xy, vec2(0.06711056f, 0.00583715f))));
    vec3 p = worldPos + normalWorld * (0.03f + 0.002f * dist) + toSun * stepLength * jitter;
    float thickness = 0.35f + 0.02f * dist;   // what is farther behind than this is another surface, not a blocker
    for (int i = 0; i < CONTACT_STEPS; i++) {
        p += toSun * stepLength;
        vec3 s = ssrProject(p);
        if (s.z <= 0.0f || any(lessThan(s.xy, vec2(0.0f))) || any(greaterThan(s.xy, vec2(1.0f)))) return 0.0f;
        float behind = s.z - ssrLinearDepth(texture(prevDepth, s.xy).r);
        if (behind > 0.02f + 0.004f * dist && behind < thickness) {
            vec2 edge = min(s.xy, 1.0f - s.xy);
            return smoothstep(0.0f, 0.05f, min(edge.x, edge.y)) * (1.0f - smoothstep(45.0f, 70.0f, dist));
        }
    }
    return 0.0f;
}
