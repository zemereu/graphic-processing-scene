uniform vec3 lightDir;
uniform vec3 lightColor;
uniform vec3 ambientColor;
uniform int numPointLights;
uniform vec3 pointLightPos[16];
uniform vec3 pointLightColor;
uniform bool shadowsEnabled;
uniform sampler2D shadowMap;
uniform mat4 lightSpaceMatrix;

#include "fog.glsl"
#include "sky.glsl"

float shadowAt(vec3 p)
{
    if (!shadowsEnabled) return 0.0f;
    vec3 c = (lightSpaceMatrix * vec4(p, 1.0f)).xyz * 0.5f + 0.5f;
    if (c.z > 1.0f) return 0.0f;
    float edge = max(abs(c.x - 0.5f), abs(c.y - 0.5f)) * 2.0f;
    float shadow = c.z - 0.0005f > texture(shadowMap, c.xy).r ? 1.0f : 0.0f;
    return shadow * (1.0f - smoothstep(0.8f, 1.0f, edge));
}

vec3 grassLight(vec3 normal, vec3 p)
{
    float diffuse = 0.6f * abs(dot(normal, lightDir)) + 0.4f * max(lightDir.y, 0.0f);
    vec3 light = ambientColor + lightColor * diffuse * (1.0f - shadowAt(p));
    for (int i = 0; i < numPointLights; i++) {
        float dist = length(pointLightPos[i] - p);
        light += pointLightColor * 0.8f / (1.0f + 0.09f * dist + 0.032f * dist * dist);
    }
    return light;
}

vec3 applyFog(vec3 color, vec3 p)
{
    vec3 camera = -transpose(mat3(view)) * view[3].xyz;
    vec3 toFragment = p - camera;
    return mix(hazeColor(toFragment), color, fogVisibility(length(toFragment)));
}
