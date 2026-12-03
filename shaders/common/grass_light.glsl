// The light on the grass (grass.frag, grass_tuft.frag): the sun / moon (thin blades let light through: lit from
// either side, and a little from above whatever their direction), its shadow, the street lamps, and the fog as on the
// other objects. The including shader declares `uniform mat4 view;` before this file.
uniform vec3 lightDir;       // towards the sun / moon (world space)
uniform vec3 lightColor;
uniform vec3 ambientColor;
// street lamps
uniform int numPointLights;
uniform vec3 pointLightPos[16];
uniform vec3 pointLightColor;
// shadows: the cascades of the main pass (same as basic.frag), one sample is enough for a blade of grass
uniform bool shadowsEnabled;
uniform sampler2DArray shadowMap;
uniform mat4 lightSpaceMatrices[3];
uniform float cascadeSplits[4];

#include "fog.glsl"
#include "sky.glsl"

float shadowAt(vec3 p)
{
    if (!shadowsEnabled) return 0.0f;
    float d = -(view * vec4(p, 1.0f)).z;
    if (d >= cascadeSplits[3]) return 0.0f;
    int i = d < cascadeSplits[1] ? 0 : (d < cascadeSplits[2] ? 1 : 2);
    vec3 c = (lightSpaceMatrices[i] * vec4(p, 1.0f)).xyz * 0.5f + 0.5f;
    if (c.z > 1.0f) return 0.0f;
    return c.z - 0.0005f > texture(shadowMap, vec3(c.xy, float(i))).r ? 1.0f : 0.0f;
}

// the light reaching a blade / a tuft with this normal at p (world space)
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

// the fog: the haze color (the sky just above the horizon, blurred) and how much of it, from the distance
vec3 applyFog(vec3 color, vec3 p)
{
    vec3 camera = -transpose(mat3(view)) * view[3].xyz;
    vec3 toFragment = p - camera;
    return mix(hazeColor(toFragment), color, fogVisibility(length(toFragment)));
}
