#version 410 core

// the lake as a grid of patches (Waves.cpp); the tessellation stages split them and lift the waves
layout(location=0) in vec3 vPosition;
layout(location=2) in vec2 vTexCoords;

out vec3 cPosition;
out vec2 cTexCoords;

void main()
{
    cPosition = vPosition;
    cTexCoords = vTexCoords;
}
