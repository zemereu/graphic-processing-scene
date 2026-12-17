#version 410 core

// camera motion blur: how far each point moved on the screen since the previous frame (from its depth and
// the two cameras), turned into a shutter of a fixed time, so the blur is the same at 30 or 144 FPS.
// The picture is averaged along that line; the sky blurs only when the camera turns
in vec2 texCoords;
out vec4 fColor;

uniform sampler2D image;
uniform sampler2D depthTexture;
uniform mat4 invViewProj;
uniform mat4 prevViewProj;
uniform float shutterScale;   // shutter time / frame time
uniform vec2 texelSize;

const int SAMPLES = 12;
const float MAX_BLUR = 0.04f;   // of the screen

void main()
{
    vec3 color = texture(image, texCoords).rgb;
    float depth = texture(depthTexture, texCoords).r;
    vec4 world = invViewProj * vec4(texCoords * 2.0f - 1.0f, depth * 2.0f - 1.0f, 1.0f);
    world /= world.w;
    vec4 previous = prevViewProj * world;
    if (previous.w <= 0.0f) { fColor = vec4(color, 1.0f); return; }
    vec2 velocity = (texCoords - (previous.xy / previous.w * 0.5f + 0.5f)) * shutterScale;
    float length2 = length(velocity);
    if (length2 * min(1.0f / texelSize.x, 1.0f / texelSize.y) < 0.5f) { fColor = vec4(color, 1.0f); return; }
    velocity *= min(MAX_BLUR / length2, 1.0f);

    // a little noise in where the samples start: bands become grain
    float noise = fract(52.9829189f * fract(dot(gl_FragCoord.xy, vec2(0.06711056f, 0.00583715f))));
    vec3 sum = color;
    float total = 1.0f;
    for (int i = 0; i < SAMPLES; i++) {
        float t = (float(i) + noise) / float(SAMPLES) - 0.5f;
        vec2 uv = texCoords + velocity * t;
        // a nearer object in front does not get smeared over by what is behind it
        float d = texture(depthTexture, uv).r;
        float w = d < depth - 0.0005f ? 0.3f : 1.0f;
        sum += texture(image, uv).rgb * w;
        total += w;
    }
    fColor = vec4(sum / total, 1.0f);
}
