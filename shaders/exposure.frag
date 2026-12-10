#version 410 core

// automatic exposure (eye adaptation)
in vec2 texCoords;
out vec4 fColor;

uniform sampler2D image;
uniform sampler2D previous;
uniform int mode;
uniform float lowestMip;
uniform float deltaTime;
uniform bool snap;

void main()
{
    if (mode == 0) {
        vec3 c = texture(image, texCoords).rgb;
        float luminance = dot(c, vec3(0.2126f, 0.7152f, 0.0722f));
        fColor = vec4(log(max(luminance, 1e-4f)), 0.0f, 0.0f, 1.0f);
        return;
    }
    float current = textureLod(image, vec2(0.5f), lowestMip).r;
    float last = texelFetch(previous, ivec2(0), 0).r;
    float speed = current > last ? 2.0f : 0.8f;
    float adapted = snap ? current : last + (current - last) * (1.0f - exp(-deltaTime * speed));
    fColor = vec4(adapted, 0.0f, 0.0f, 1.0f);
}
