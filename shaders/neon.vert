#version 410 core

layout(location = 0) in vec3 position;
layout(location = 1) in vec2 uv;
layout(location = 2) in vec4 colorLit;   // the tubes' color, and how lit the sign is (negative: one letter flickers)

uniform mat4 view;
uniform mat4 projection;

out vec2 fUv;
out vec4 fColorLit;
out float fDistance;

void main()
{
    vec4 eye = view * vec4(position, 1.0f);
    gl_Position = projection * eye;
    fUv = uv;
    fColorLit = colorLit;
    fDistance = length(eye.xyz);
}
