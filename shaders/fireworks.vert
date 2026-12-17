#version 410 core

// one spark = one point, as big on the screen as it is in meters at its distance
layout(location = 0) in vec3 position;
layout(location = 1) in vec4 colorSize;   // HDR color, size in meters

uniform mat4 view;
uniform mat4 projection;
uniform float pixelsPerMeter;   // at 1 m from the camera

out vec3 sparkColor;

void main()
{
    vec4 posEye = view * vec4(position, 1.0f);
    gl_Position = projection * posEye;
    float size = colorSize.w * pixelsPerMeter / max(-posEye.z, 1.0f);
    // too small to cover a pixel: kept at 1.5 px and dimmed instead, so far sparks do not flicker
    sparkColor = colorSize.rgb * min(size * size / 2.25f, 1.0f);
    gl_PointSize = clamp(size, 1.5f, 24.0f);
}
