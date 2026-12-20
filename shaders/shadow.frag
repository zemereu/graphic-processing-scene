#version 410 core

// the depth is written automatically
in vec2 fTexCoords;
in vec3 fWorld;

uniform sampler2D diffuseTexture;
uniform vec2 fadeRange;
uniform vec3 fadeCenter;
uniform bool foliage, evergreen, grass;
uniform int season;

void main()
{
    if (season == 3 && foliage && !evergreen && !grass) discard;   // bare trees in winter cast no leaf shadows
    if (fadeRange.y > 0.0f) {
        ivec2 p = ivec2(gl_FragCoord.xy) & 3;
        int m[16] = int[16](0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5);
        float threshold = (float(m[p.y * 4 + p.x]) + 0.5f) / 16.0f;
        float t = clamp((distance(fWorld, fadeCenter) - min(fadeRange.x, fadeRange.y)) / abs(fadeRange.y - fadeRange.x),
                        0.0f, 1.0f);
        if (fadeRange.x < fadeRange.y ? threshold >= 1.0f - t : threshold < 1.0f - t) discard;   // x > y: fades in
    }
    float mipLevel = max(textureQueryLod(diffuseTexture, fTexCoords).x, 0.0f);
    if (texture(diffuseTexture, fTexCoords).a * (1.0f + 0.25f * mipLevel) < 0.5f) {
        discard;
    }
}
