#version 410 core

// FXAA (fast approximate antialiasing, after Timothy Lottes): on the final picture, where the brightness jumps
// (an edge), the pixel is blended along the edge's direction. Much cheaper than MSAA, a little softer
in vec2 texCoords;
out vec4 fColor;

uniform sampler2D image;
uniform vec2 texelSize;

float luma(vec3 c)
{
    return sqrt(dot(c, vec3(0.299f, 0.587f, 0.114f)));   // perceptual: the image holds linear colors
}

void main()
{
    vec3 rgbM = texture(image, texCoords).rgb;
    float lumaM = luma(rgbM);
    float lumaNW = luma(texture(image, texCoords + vec2(-1.0f, 1.0f) * texelSize).rgb);
    float lumaNE = luma(texture(image, texCoords + vec2(1.0f, 1.0f) * texelSize).rgb);
    float lumaSW = luma(texture(image, texCoords + vec2(-1.0f, -1.0f) * texelSize).rgb);
    float lumaSE = luma(texture(image, texCoords + vec2(1.0f, -1.0f) * texelSize).rgb);
    float lumaMin = min(lumaM, min(min(lumaNW, lumaNE), min(lumaSW, lumaSE)));
    float lumaMax = max(lumaM, max(max(lumaNW, lumaNE), max(lumaSW, lumaSE)));
    if (lumaMax - lumaMin < max(0.0312f, lumaMax * 0.125f)) {   // no edge here
        fColor = vec4(rgbM, 1.0f);
        return;
    }

    // the edge runs across the direction in which the brightness changes most
    vec2 dir = vec2(-((lumaNW + lumaNE) - (lumaSW + lumaSE)), (lumaNW + lumaSW) - (lumaNE + lumaSE));
    float reduce = max((lumaNW + lumaNE + lumaSW + lumaSE) * 0.03125f, 1.0f / 128.0f);
    float scale = 1.0f / (min(abs(dir.x), abs(dir.y)) + reduce);
    dir = clamp(dir * scale, vec2(-8.0f), vec2(8.0f)) * texelSize;

    vec3 rgbA = 0.5f * (texture(image, texCoords + dir * (1.0f / 3.0f - 0.5f)).rgb
                      + texture(image, texCoords + dir * (2.0f / 3.0f - 0.5f)).rgb);
    vec3 rgbB = 0.5f * rgbA + 0.25f * (texture(image, texCoords - dir * 0.5f).rgb
                                     + texture(image, texCoords + dir * 0.5f).rgb);
    float lumaB = luma(rgbB);
    fColor = vec4((lumaB < lumaMin || lumaB > lumaMax) ? rgbA : rgbB, 1.0f);
}
