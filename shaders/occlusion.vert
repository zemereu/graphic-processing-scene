#version 410 core

// occlusion culling (Renderer.cpp): the box of a tile of the town, drawn invisibly inside an occlusion query
layout(location=0) in vec3 vPosition;

uniform mat4 mvp;

void main()
{
    gl_Position = mvp * vec4(vPosition, 1.0f);
}
