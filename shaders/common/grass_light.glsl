uniform vec3 lightDir;
uniform vec3 lightColor;
uniform vec3 ambientColor;
uniform int numPointLights;
uniform vec3 pointLightPos[16];
uniform vec3 pointLightColor;
uniform bool shadowsEnabled;
uniform sampler2DArray shadowMap;
uniform mat4 lightSpaceMatrices[3];
uniform float cascadeSplits[4];
uniform bool translucencyEnabled;

#include "fog.glsl"
#include "lamp_grid.glsl"
#include "clouds.glsl"
#include "sky.glsl"

// one shadow map sample is enough for a blade of grass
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

vec3 grassLight(vec3 normal, vec3 p)
{
    float diffuse = 0.6f * abs(dot(normal, lightDir)) + 0.4f * max(lightDir.y, 0.0f);
    float shadow = 1.0f - (1.0f - shadowAt(p)) * (1.0f - cloudShadow(p, lightDir));
    vec3 light = ambientColor + lightColor * diffuse * (1.0f - shadow);
    if (translucencyEnabled) {   // blades with the sun behind them glow
        vec3 camera = -transpose(mat3(view)) * view[3].xyz;
        float behind = pow(clamp(dot(normalize(p - camera), lightDir), 0.0f, 1.0f), 4.0f);
        light += lightColor * behind * 0.6f * (1.0f - 0.8f * shadow) * vec3(1.0f, 1.08f, 0.7f);
    }
    if (clusteredLights && numPointLights > 0) {
        ivec2 cell = lampCell(p);
        for (int i = 0; i < cell.y; i++) {
            vec4 lamp = texelFetch(lampGrid, cell.x + i);
            light += pointLightColor * 0.8f * lampAttenuation(length(lamp.xyz - p), lamp.w);
        }
    } else {
        for (int i = 0; i < numPointLights; i++) {
            float dist = length(pointLightPos[i] - p);
            light += pointLightColor * 0.8f / (1.0f + 0.06f * dist + 0.018f * dist * dist);   // as in lighting.glsl
        }
    }
    return light;
}

vec3 applyFog(vec3 color, vec3 p)
{
    vec3 camera = -transpose(mat3(view)) * view[3].xyz;
    vec3 toFragment = p - camera;
    return mix(hazeColor(toFragment), color, fogVisibility(length(toFragment)) * groundFogVisibility(camera, p));
}
