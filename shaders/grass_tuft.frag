#version 410 core

in vec3 worldPos;
in vec2 texCoords;
in float along;
in vec3 tuftNormal;
in float tint;

out vec4 fColor;

uniform mat4 view;
uniform sampler2D tuftTexture;
#include "common/grass_light.glsl"
#include "common/season.glsl"

void main()
{
    vec4 texel = texture(tuftTexture, texCoords);
    float alpha = texel.a * (1.0f + 0.25f * textureQueryLod(tuftTexture, texCoords).x);
    alpha = clamp((alpha - 0.4f) / max(fwidth(alpha), 0.0001f) + 0.5f, 0.0f, 1.0f);
    if (alpha < 0.01f) discard;

    vec3 light = grassLight(tuftNormal, worldPos);
    vec3 color = seasonColor(texel.rgb, worldPos, false) * mix(0.85f, 1.15f, tint) * light * mix(0.55f, 1.0f, along);
    fColor = vec4(applyFog(color, worldPos), alpha);
}
