#version 410 core

// contrast-adaptive sharpening (after AMD's CAS): each pixel pushed away from its four neighbours, less where
// the contrast is already high, so the edges do not get halos
in vec2 texCoords;
out vec4 fColor;

uniform sampler2D image;
uniform vec2 texelSize;
uniform float sharpness;   // 0..1

void main()
{
    vec3 e = texture(image, texCoords).rgb;
    vec3 b = texture(image, texCoords + vec2(0.0f, texelSize.y)).rgb;
    vec3 d = texture(image, texCoords - vec2(texelSize.x, 0.0f)).rgb;
    vec3 f = texture(image, texCoords + vec2(texelSize.x, 0.0f)).rgb;
    vec3 h = texture(image, texCoords - vec2(0.0f, texelSize.y)).rgb;
    vec3 low = min(min(min(b, d), min(f, h)), e);
    vec3 high = max(max(max(b, d), max(f, h)), e);
    vec3 amount = sqrt(clamp(min(low, 1.0f - high) / max(high, vec3(1e-4f)), 0.0f, 1.0f));
    vec3 w = -amount / mix(8.0f, 5.0f, sharpness);
    fColor = vec4(clamp((e + w * (b + d + f + h)) / (1.0f + 4.0f * w), 0.0f, 1.0f), 1.0f);
}
