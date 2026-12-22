#version 410 core

// visible light in the air (volumetric light)
in vec2 texCoords;
out vec4 fColor;

uniform sampler2D depthTexture;
uniform mat4 invProjection;
uniform mat4 invView;
uniform float density;
uniform float maxDistance;
uniform int steps;
uniform int numSpotLights;
uniform vec3 spotLightPos[4];
uniform vec3 spotLightDir[4];
uniform vec3 spotLightColor;
uniform float spotCutOff;
uniform float spotOuterCutOff;
uniform sampler2DArray spotShadowMaps;
uniform mat4 spotLightSpace[4];
uniform vec2 spotShadowNearFar;
// the street lamps (the nearest) and the cars' headlights: cones of light in the air, worked out along the
// whole ray where they reach it (equiangular samples: dense near the light, where most of it is)
uniform int numLampCones;
uniform vec3 lampConePos[16];
uniform float lampConeLevel[16];   // the broken lamp flickers
uniform vec3 lampConeColor;
uniform int numHeadlights;
uniform vec3 headlightPos[12];
uniform vec3 headlightDir[12];
uniform vec3 headlightColor;
uniform float coneDensity;   // more in fog, rain and the morning mist

float linearDepth(float d)
{
    float n = spotShadowNearFar.x, f = spotShadowNearFar.y;
    return n * f / (f - d * (f - n));
}

float spotVisible(int i, vec3 p)
{
    vec4 l = spotLightSpace[i] * vec4(p, 1.0f);
    if (l.w <= 0.0f) return 0.0f;
    vec3 c = l.xyz / l.w * 0.5f + 0.5f;
    if (any(lessThan(c, vec3(0.0f))) || any(greaterThan(c, vec3(1.0f)))) return 1.0f;
    float closest = linearDepth(texture(spotShadowMaps, vec3(c.xy, float(i))).r);
    return linearDepth(c.z) - 0.3f > closest ? 0.0f : 1.0f;
}

float phase(float cosTheta)
{
    const float g = 0.35f;
    float d = 1.0f + g * g - 2.0f * g * cosTheta;
    return (1.0f - g * g) / (12.566f * d * sqrt(d)) * 12.566f;
}

float coneScatter(vec3 camera, vec3 dir, float rayLength, vec3 light, vec3 axis, float cosOuter, float cosInner,
                  float range, float jitter)
{
    float t0 = dot(light - camera, dir);
    float h = max(length(camera + dir * t0 - light), 0.35f);
    float ta = max(-t0, -range), tb = min(rayLength - t0, range);
    if (ta >= tb) return 0.0f;
    float a = atan(ta / h), b = atan(tb / h);
    const int SAMPLES = 6;
    float sum = 0.0f;
    for (int i = 0; i < SAMPLES; i++) {
        float t = h * tan(mix(a, b, (float(i) + jitter) / float(SAMPLES)));
        vec3 p = camera + dir * (t0 + t);
        vec3 l = p - light;
        float d = length(l);
        l /= d;
        float cone = smoothstep(cosOuter, cosInner, dot(l, axis));
        sum += cone * (1.0f - smoothstep(range * 0.6f, range, d)) * phase(dot(l, -dir));
    }
    return (b - a) / h * sum / float(SAMPLES);   // the integral of 1 / distance^2 along the ray
}

void main()
{
    float depth = texture(depthTexture, texCoords).r;
    vec4 v = invProjection * vec4(vec3(texCoords, depth) * 2.0f - 1.0f, 1.0f);
    vec3 viewPos = v.xyz / v.w;
    vec3 cameraPos = (invView * vec4(0.0f, 0.0f, 0.0f, 1.0f)).xyz;
    vec3 target = (invView * vec4(viewPos, 1.0f)).xyz;
    vec3 ray = target - cameraPos;
    float rayLength = min(length(ray), maxDistance);
    vec3 dir = normalize(ray);

    float jitter = fract(52.9829189f * fract(dot(gl_FragCoord.xy, vec2(0.06711056f, 0.00583715f))));
    float stepLength = rayLength / float(steps);
    vec3 light = vec3(0.0f);
    for (int s = 0; s < steps; s++) {
        vec3 p = cameraPos + dir * (float(s) + jitter) * stepLength;
        for (int i = 0; i < numSpotLights; i++) {
            vec3 toPoint = p - spotLightPos[i];
            float dist = length(toPoint);
            vec3 l = toPoint / dist;
            float cone = clamp((dot(l, spotLightDir[i]) - spotOuterCutOff) / (spotCutOff - spotOuterCutOff), 0.0f, 1.0f);
            if (cone <= 0.0f) continue;
            float att = 1.0f / (1.0f + 0.016f * dist + 0.0009f * dist * dist);   // as in lighting.glsl
            light += spotLightColor * cone * att * phase(dot(l, -dir)) * spotVisible(i, p);
        }
    }
    light *= density * stepLength;
    float fullLength = min(length(ray), 400.0f);
    vec3 cones = vec3(0.0f);
    for (int i = 0; i < numLampCones; i++) {   // the lamps shine down: 50 degrees full, 75 fading
        cones += lampConeColor * lampConeLevel[i] * coneScatter(cameraPos, dir, fullLength, lampConePos[i], vec3(0.0f, -1.0f, 0.0f), 0.26f, 0.64f, 26.0f, jitter);
    }
    for (int i = 0; i < numHeadlights; i++) {
        cones += headlightColor * coneScatter(cameraPos, dir, fullLength, headlightPos[i], headlightDir[i], 0.8f, 0.93f, 45.0f, jitter);
    }
    // the lamps' intensity: about 50 at a distance (their falloff in lighting.glsl, 1 / 0.018 d^2)
    light += cones * coneDensity * 45.0f;
    fColor = vec4(light, 1.0f);
}
