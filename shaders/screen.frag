#version 410 core

in vec2 texCoords;
out vec4 fColor;

uniform sampler2D screenTexture;
uniform sampler2D bloomTexture;
uniform float bloomStrength;
uniform float exposure;
uniform float fade;
uniform float gloom;
uniform float grainSeed;

vec3 gloomGrade(vec3 c)
{
    float lum = dot(c, vec3(0.299f, 0.587f, 0.114f));
    c = mix(vec3(lum), c, 0.12f);
    c *= mix(vec3(0.74f, 0.86f, 0.90f), vec3(0.96f, 0.95f, 0.86f), smoothstep(0.15f, 0.85f, lum));
    c *= 0.82f;
    c = mix(vec3(0.07f, 0.08f, 0.085f), vec3(0.78f, 0.79f, 0.78f), c);
    c = mix(c, vec3(dot(c, vec3(0.333f))), 0.15f);
    float r = length((texCoords - 0.5f) * vec2(1.3f, 1.0f));
    c *= mix(0.45f, 1.0f, smoothstep(0.8f, 0.2f, r));
    float n = fract(sin(dot(texCoords * 1000.0f + grainSeed, vec2(12.9898f, 78.233f))) * 43758.5453f) - 0.5f;
    return clamp(c + n * 0.06f, 0.0f, 1.0f);
}

vec3 acesFilm(vec3 x)
{
    return clamp((x * (2.51f * x + 0.03f)) / (x * (2.43f * x + 0.59f) + 0.14f), 0.0f, 1.0f);
}

void main()
{
    vec3 hdr = texture(screenTexture, texCoords).rgb + bloomStrength * texture(bloomTexture, texCoords).rgb;
    vec3 color = acesFilm(hdr * exposure);
    if (gloom > 0.0f) {
        vec3 display = pow(color, vec3(1.0f / 2.2f));
        color = pow(mix(display, gloomGrade(display), gloom), vec3(2.2f));
    }

    fColor = vec4(color * pow(1.0f - fade, 2.2f), 1.0f);
}
