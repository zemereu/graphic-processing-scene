#version 410 core

in float viewDistance;
flat in vec3 leafColor;
flat in float leafAngle;
out vec4 fColor;

uniform vec3 lightLevel;   // the sun and the sky on the leaves (no shadows)
uniform float areaSize;

void main()
{
    // a leaf: an ellipse turned by the tumbling, narrowed on one axis as it turns edge-on
    vec2 q = gl_PointCoord * 2.0f - 1.0f;
    float c = cos(leafAngle), s = sin(leafAngle);
    q = vec2(c * q.x - s * q.y, s * q.x + c * q.y);
    float edgeOn = 0.35f + 0.65f * abs(sin(leafAngle * 0.7f));
    if ((q.x * q.x) / (edgeOn * edgeOn) + (q.y * q.y) / 0.36f > 1.0f) discard;
    if (viewDistance > 0.5f * areaSize) discard;
    fColor = vec4(leafColor * lightLevel * (0.85f + 0.15f * q.y), 1.0f);
}
