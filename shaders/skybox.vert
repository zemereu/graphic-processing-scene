#version 410 core

layout(location=0) in vec3 vPosition;

out vec3 skyDir;

uniform mat4 view;
uniform mat4 projection;

void main()
{
    skyDir = vPosition;
    vec4 p = projection * view * vec4(vPosition, 1.0f);
    gl_Position = p.xyww;
}
