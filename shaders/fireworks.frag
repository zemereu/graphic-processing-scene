#version 410 core

in vec3 sparkColor;
out vec4 fColor;

void main()
{
    vec2 p = gl_PointCoord * 2.0f - 1.0f;
    float r2 = dot(p, p);
    if (r2 > 1.0f) discard;
    // a hot core with a soft edge; added to the scene (additive blending), the bloom does the glow
    float core = exp(-r2 * 3.5f);
    fColor = vec4(sparkColor * core, 1.0f);
}
