#version 410 core

// how finely each patch of the lake is split: by how big its edges look from the camera (a triangle of
// about 1.5% of the distance), so near the camera the waves are smooth and far away a patch stays whole
layout(vertices = 4) out;

in vec3 cPosition[];
in vec2 cTexCoords[];
out vec3 ePosition[];
out vec2 eTexCoords[];

uniform mat4 model;
uniform vec3 cameraPosition;
uniform float maxTessellation;

float edgeLevel(vec3 a, vec3 b)
{
    vec3 pa = (model * vec4(a, 1.0f)).xyz, pb = (model * vec4(b, 1.0f)).xyz;
    float dist = distance(0.5f * (pa + pb), cameraPosition);
    return clamp(distance(pa, pb) / max(dist * 0.015f, 0.25f), 1.0f, maxTessellation);
}

void main()
{
    ePosition[gl_InvocationID] = cPosition[gl_InvocationID];
    eTexCoords[gl_InvocationID] = cTexCoords[gl_InvocationID];
    if (gl_InvocationID == 0) {
        // quad edges: 0 = left (v0-v3), 1 = bottom (v0-v1), 2 = right (v1-v2), 3 = top (v3-v2)
        gl_TessLevelOuter[0] = edgeLevel(cPosition[0], cPosition[3]);
        gl_TessLevelOuter[1] = edgeLevel(cPosition[0], cPosition[1]);
        gl_TessLevelOuter[2] = edgeLevel(cPosition[1], cPosition[2]);
        gl_TessLevelOuter[3] = edgeLevel(cPosition[3], cPosition[2]);
        gl_TessLevelInner[0] = max(gl_TessLevelOuter[1], gl_TessLevelOuter[3]);
        gl_TessLevelInner[1] = max(gl_TessLevelOuter[0], gl_TessLevelOuter[2]);
    }
}
