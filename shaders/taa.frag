#version 410 core

// temporal antialiasing: each frame the projection moves by a fraction of a pixel (Halton 2, 3), so over 8
// frames every pixel is sampled at 8 points. This frame is blended into the history (the result so far),
// taken from where the point was on the screen in the previous frame (the camera's motion, from the depth).
// The history is clamped to the colors around the pixel here, so what moved or appeared does not leave a trail
in vec2 texCoords;
out vec4 fColor;

uniform sampler2D currentTexture;
uniform sampler2D historyTexture;
uniform sampler2D depthTexture;
uniform mat4 invViewProj;    // this frame, without the jitter
uniform mat4 prevViewProj;   // the previous frame, without the jitter
uniform vec2 texelSize;
uniform bool historyValid;

const float CURRENT_WEIGHT = 0.1f;

vec3 toYCoCg(vec3 c)
{
    return vec3(0.25f * c.r + 0.5f * c.g + 0.25f * c.b, 0.5f * c.r - 0.5f * c.b, -0.25f * c.r + 0.5f * c.g - 0.25f * c.b);
}

vec3 fromYCoCg(vec3 c)
{
    return vec3(c.x + c.y - c.z, c.x + c.z, c.x - c.y - c.z);
}

// HDR: very bright pixels would win the blend and flicker; weighted by 1 / (1 + luma) they count like the rest
vec3 compress(vec3 c)
{
    return c / (1.0f + max(max(c.r, c.g), c.b));
}

vec3 expand(vec3 c)
{
    return c / max(1.0f - max(max(c.r, c.g), c.b), 1e-4f);
}

// the history with a Catmull-Rom filter (5 taps): bilinear would soften the picture a little more every frame
vec3 sampleHistory(vec2 uv)
{
    vec2 size = 1.0f / texelSize;
    vec2 position = uv * size;
    vec2 center = floor(position - 0.5f) + 0.5f;
    vec2 f = position - center;
    vec2 w0 = f * (-0.5f + f * (1.0f - 0.5f * f));
    vec2 w1 = 1.0f + f * f * (-2.5f + 1.5f * f);
    vec2 w2 = f * (0.5f + f * (2.0f - 1.5f * f));
    vec2 w3 = f * f * (-0.5f + 0.5f * f);
    vec2 w12 = w1 + w2;
    vec2 tc0 = (center - 1.0f) * texelSize;
    vec2 tc3 = (center + 2.0f) * texelSize;
    vec2 tc12 = (center + w2 / w12) * texelSize;
    vec3 c = texture(historyTexture, vec2(tc12.x, tc0.y)).rgb * (w12.x * w0.y)
           + texture(historyTexture, vec2(tc0.x, tc12.y)).rgb * (w0.x * w12.y)
           + texture(historyTexture, tc12).rgb * (w12.x * w12.y)
           + texture(historyTexture, vec2(tc3.x, tc12.y)).rgb * (w3.x * w12.y)
           + texture(historyTexture, vec2(tc12.x, tc3.y)).rgb * (w12.x * w3.y);
    float total = w12.x * w0.y + w0.x * w12.y + w12.x * w12.y + w3.x * w12.y + w12.x * w3.y;
    return max(c / total, vec3(0.0f));
}

void main()
{
    vec3 current = texture(currentTexture, texCoords).rgb;
    if (!historyValid) {
        fColor = vec4(current, 1.0f);
        return;
    }

    // the colors around: their mean and spread (in YCoCg, where the clamp box fits the colors better)
    vec3 m1 = vec3(0.0f), m2 = vec3(0.0f);
    vec3 low = vec3(1e9f), high = vec3(-1e9f);
    float nearest = 1.0f;
    vec2 nearestOffset = vec2(0.0f);
    for (int y = -1; y <= 1; y++) {
        for (int x = -1; x <= 1; x++) {
            vec2 offset = vec2(x, y) * texelSize;
            vec3 c = toYCoCg(compress(texture(currentTexture, texCoords + offset).rgb));
            m1 += c;
            m2 += c * c;
            low = min(low, c);
            high = max(high, c);
            float d = texture(depthTexture, texCoords + offset).r;
            if (d < nearest) { nearest = d; nearestOffset = offset; }   // the edge of the nearer object moves with it
        }
    }
    vec3 mean = m1 / 9.0f;
    vec3 sigma = sqrt(max(m2 / 9.0f - mean * mean, vec3(0.0f)));
    low = max(low, mean - 1.25f * sigma);
    high = min(high, mean + 1.25f * sigma);

    // where this point was in the previous frame
    vec2 uv = texCoords + nearestOffset;
    vec4 world = invViewProj * vec4(uv * 2.0f - 1.0f, nearest * 2.0f - 1.0f, 1.0f);
    world /= world.w;
    vec4 previous = prevViewProj * world;
    vec2 prevUv = previous.xy / previous.w * 0.5f + 0.5f - nearestOffset;
    if (previous.w <= 0.0f || any(lessThan(prevUv, vec2(0.0f))) || any(greaterThan(prevUv, vec2(1.0f)))) {
        fColor = vec4(current, 1.0f);   // it was off the screen: no history
        return;
    }

    vec3 history = toYCoCg(compress(sampleHistory(prevUv)));
    vec3 clamped = clamp(history, low, high);
    // the more the history had to move to fit, the more this frame counts (less ghosting on moving cars)
    float rejected = clamp(length(clamped - history) * 8.0f, 0.0f, 1.0f);
    float weight = mix(CURRENT_WEIGHT, 0.5f, rejected);
    vec3 result = mix(clamped, toYCoCg(compress(current)), weight);
    fColor = vec4(expand(max(fromYCoCg(result), vec3(0.0f))), 1.0f);
}
