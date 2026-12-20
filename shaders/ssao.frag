#version 410 core

// SSAO (screen-space ambient occlusion, after Crytek / J. Chapman), from the depth buffer only
in vec2 texCoords;
out vec4 fColor;

uniform sampler2D depthTexture;
uniform sampler2D image;
uniform int mode;
uniform mat4 projection;
uniform mat4 invProjection;
uniform vec3 kernel[16];
uniform float radius;
uniform vec2 texelSize;

uniform bool gtao;   // ground-truth AO (Jimenez et al. 2016) instead of the hemisphere samples

vec3 viewPosition(vec2 uv)
{
    float d = texture(depthTexture, uv).r;
    vec4 p = invProjection * vec4(vec3(uv, d) * 2.0f - 1.0f, 1.0f);
    return p.xyz / p.w;
}

const int GTAO_SLICES = 3;
const int GTAO_STEPS = 6;
const float PI = 3.14159265f;

// GTAO: in a few slices around the view direction, the highest horizon on each side within the radius;
// the visible part of the hemisphere between the two horizons is integrated in closed form, cosine weighted
// with the normal projected into the slice. No dark halos at depth edges (the samples beyond the radius fade)
float groundTruthAO(vec3 p, vec3 n)
{
    vec3 v = normalize(-p);
    float noise = fract(52.9829189f * fract(dot(gl_FragCoord.xy, vec2(0.06711056f, 0.00583715f))));
    float noise2 = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898f, 78.233f))) * 43758.5453f);
    // the radius on the screen (in uv), at this depth
    float screenRadius = radius * projection[1][1] * 0.5f / max(-p.z, 0.1f);
    if (screenRadius < texelSize.y * 2.0f) return 1.0f;
    screenRadius = min(screenRadius, 0.12f);
    float visibility = 0.0f;
    for (int s = 0; s < GTAO_SLICES; s++) {
        float phi = (float(s) + noise) / float(GTAO_SLICES) * PI;
        vec2 dir = vec2(cos(phi), sin(phi));
        vec3 dirView = vec3(dir, 0.0f);
        vec3 ortho = normalize(dirView - v * dot(dirView, v));
        vec3 axis = cross(dirView, v);
        vec3 projected = n - axis * dot(n, axis);
        float projectedLength = length(projected);
        if (projectedLength < 1e-4f) continue;
        float cosN = clamp(dot(projected / projectedLength, v), -1.0f, 1.0f);
        float angleN = sign(dot(projected, ortho)) * acos(cosN);
        float horizon[2];
        for (int side = 0; side < 2; side++) {
            float sign = side == 0 ? 1.0f : -1.0f;
            float best = -1.0f;
            for (int i = 0; i < GTAO_STEPS; i++) {
                float t = (float(i) + noise2) / float(GTAO_STEPS);
                vec2 uv = texCoords + sign * dir * screenRadius * t * t + sign * dir * texelSize * 1.5f;
                vec3 delta = viewPosition(uv) - p;
                float len = length(delta);
                float cosH = dot(delta / max(len, 1e-4f), v);
                float falloff = clamp(1.0f - len * len / (radius * radius * 4.0f), 0.0f, 1.0f);
                best = max(best, mix(-1.0f, cosH, falloff));
            }
            horizon[side] = best;
        }
        float h0 = -acos(horizon[1]);
        float h1 = acos(horizon[0]);
        h0 = angleN + max(h0 - angleN, -PI * 0.5f);
        h1 = angleN + min(h1 - angleN, PI * 0.5f);
        float sinN = sin(angleN);
        float slice = 0.25f * (-cos(2.0f * h0 - angleN) + cosN + 2.0f * h0 * sinN)
                    + 0.25f * (-cos(2.0f * h1 - angleN) + cosN + 2.0f * h1 * sinN);
        visibility += projectedLength * slice;
    }
    float ao = clamp(visibility / float(GTAO_SLICES), 0.0f, 1.0f);
    return mix(ao, 1.0f, smoothstep(60.0f, 150.0f, -p.z));
}

void main()
{
    if (mode == 1) {
        float sum = 0.0f;
        for (int x = -2; x < 2; x++) {
            for (int y = -2; y < 2; y++) {
                sum += texture(image, texCoords + (vec2(x, y) + 0.5f) * texelSize).r;
            }
        }
        fColor = vec4(sum / 16.0f);
        return;
    }

    if (texture(depthTexture, texCoords).r >= 0.99999f) {
        fColor = vec4(1.0f);
        return;
    }
    vec3 p = viewPosition(texCoords);
    vec3 right = viewPosition(texCoords + vec2(texelSize.x, 0.0f)) - p;
    vec3 left = p - viewPosition(texCoords - vec2(texelSize.x, 0.0f));
    vec3 up = viewPosition(texCoords + vec2(0.0f, texelSize.y)) - p;
    vec3 down = p - viewPosition(texCoords - vec2(0.0f, texelSize.y));
    vec3 dx = abs(right.z) < abs(left.z) ? right : left;
    vec3 dy = abs(up.z) < abs(down.z) ? up : down;
    vec3 n = normalize(cross(dx, dy));

    if (gtao) {
        fColor = vec4(groundTruthAO(p, n));
        return;
    }

    float angle = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898f, 78.233f))) * 43758.5453f) * 6.2831853f;
    vec3 random = vec3(cos(angle), sin(angle), 0.0f);
    vec3 t = random - n * dot(random, n);
    t = dot(t, t) > 1e-4f ? normalize(t) : normalize(cross(n, vec3(0.0f, 0.0f, 1.0f)));
    mat3 tbn = mat3(t, cross(n, t), n);

    float occlusion = 0.0f;
    for (int i = 0; i < 16; i++) {
        vec3 s = p + tbn * kernel[i] * radius;
        vec4 o = projection * vec4(s, 1.0f);
        vec2 sampleUV = o.xy / o.w * 0.5f + 0.5f;
        float sceneZ = viewPosition(sampleUV).z;
        float range = smoothstep(0.0f, 1.0f, radius / abs(p.z - sceneZ));
        occlusion += (sceneZ >= s.z + 0.05f ? 1.0f : 0.0f) * range;
    }
    float ao = 1.0f - occlusion / 16.0f;
    ao = mix(ao, 1.0f, smoothstep(60.0f, 150.0f, -p.z));
    fColor = vec4(ao);
}
