#version 410 core

// SSGI (screen-space global illumination): one bounce of the light already on the screen. In a few directions
// around each pixel, the points of the depth buffer that rise above the horizon seen so far are visible from
// it; their color (this frame, lit) lights it, cosine weighted. At half resolution, then blurred (mode 1)
in vec2 texCoords;
out vec4 fColor;

uniform sampler2D depthTexture;
uniform sampler2D colorTexture;
uniform sampler2D image;
uniform int mode;
uniform mat4 projection;
uniform mat4 invProjection;
uniform float radius;
uniform vec2 texelSize;

const int DIRECTIONS = 6;
const int STEPS = 8;
const float PI = 3.14159265f;

vec3 viewPosition(vec2 uv)
{
    float d = texture(depthTexture, uv).r;
    vec4 p = invProjection * vec4(vec3(uv, d) * 2.0f - 1.0f, 1.0f);
    return p.xyz / p.w;
}

vec3 bounce(vec3 p, vec3 n)
{
    vec3 v = normalize(-p);
    float noise = fract(52.9829189f * fract(dot(gl_FragCoord.xy, vec2(0.06711056f, 0.00583715f))));
    float noise2 = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898f, 78.233f))) * 43758.5453f);
    float screenRadius = radius * projection[1][1] * 0.5f / max(-p.z, 0.1f);
    if (screenRadius < texelSize.y * 3.0f) return vec3(0.0f);
    screenRadius = min(screenRadius, 0.25f);
    vec3 light = vec3(0.0f);
    float weight = 0.0f;
    for (int s = 0; s < DIRECTIONS; s++) {
        float phi = (float(s) + noise) / float(DIRECTIONS) * 2.0f * PI;
        vec2 dir = vec2(cos(phi), sin(phi));
        float horizon = -1.0f;
        for (int i = 0; i < STEPS; i++) {
            float t = (float(i) + noise2) / float(STEPS);
            vec2 uv = texCoords + dir * (screenRadius * t * t + texelSize.x * 2.0f);
            if (any(lessThan(uv, vec2(0.0f))) || any(greaterThan(uv, vec2(1.0f)))) break;
            if (texture(depthTexture, uv).r >= 0.99999f) continue;   // the sky lights through the ambient already
            vec3 delta = viewPosition(uv) - p;
            float len = length(delta);
            if (len < 0.05f) continue;
            vec3 toSample = delta / len;
            float cosH = dot(toSample, v);
            if (cosH <= horizon) continue;   // hidden behind what came before it
            horizon = cosH;
            float facing = dot(n, toSample);
            if (facing <= 0.02f) continue;
            float falloff = 1.0f - smoothstep(radius * 0.5f, radius * 1.5f, len);
            light += texture(colorTexture, uv).rgb * facing * falloff;
        }
        weight += float(STEPS) * 0.5f;
    }
    vec3 gi = light / max(weight, 1.0f);
    gi = min(gi, vec3(20.0f));   // a lamp's bright head would leave sparks
    return gi * (1.0f - smoothstep(60.0f, 140.0f, -p.z));
}

void main()
{
    if (mode == 1) {   // the blur: 4 x 4, by depth (a near edge does not bleed into the far)
        float center = -viewPosition(texCoords).z;
        vec3 sum = vec3(0.0f);
        float weights = 0.0f;
        for (int x = -2; x < 2; x++) {
            for (int y = -2; y < 2; y++) {
                vec2 uv = texCoords + (vec2(x, y) + 0.5f) * texelSize;
                float z = -viewPosition(uv).z;
                float w = exp(-abs(z - center) / max(center * 0.05f, 0.05f));
                sum += texture(image, uv).rgb * w;
                weights += w;
            }
        }
        fColor = vec4(sum / max(weights, 1e-4f), 1.0f);
        return;
    }

    if (texture(depthTexture, texCoords).r >= 0.99999f) {
        fColor = vec4(0.0f);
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
    fColor = vec4(bounce(p, n), 1.0f);
}
