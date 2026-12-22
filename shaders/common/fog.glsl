uniform float fogDensity;
uniform int fogMode;

// fog (Lab 12): 1 = clear, 0 = only fog; fogMode 0 linear, 1 exponential, 2 exponential squared
float fogVisibility(float d)
{
    if (fogDensity <= 0.0f) return 1.0f;
    if (fogMode == 0) {
        float fogEnd = 2.0f / fogDensity, fogStart = 0.1f * fogEnd;
        return clamp((fogEnd - d) / (fogEnd - fogStart), 0.0f, 1.0f);
    }
    if (fogMode == 1) return exp(-d * fogDensity);
    return exp(-pow(d * fogDensity, 2.0f));
}

// ground fog (the morning mist): thick at its base, thinning upwards (exponentially, over groundFogHeight
// meters); the light it takes away along a ray from the camera to a point, worked out exactly
uniform float groundFogDensity;   // per meter, at its base; 0: none
uniform float groundFogBase;      // the height of its base
uniform float groundFogHeight;

float groundFogVisibility(vec3 camera, vec3 p)
{
    if (groundFogDensity <= 0.0f) return 1.0f;
    vec3 r = p - camera;
    float len = length(r);
    if (len < 1e-3f) return 1.0f;
    float k = 1.0f / groundFogHeight;
    float atCamera = groundFogDensity * exp(min(-(camera.y - groundFogBase) * k, 1.5f));
    float rise = r.y * k;   // over the whole ray
    float depth = abs(rise) < 1e-3f ? atCamera * len : atCamera * len * (1.0f - exp(-rise)) / rise;
    return exp(-depth);
}

vec3 cameraWorldPosition(mat4 viewMatrix)
{
    return -transpose(mat3(viewMatrix)) * viewMatrix[3].xyz;
}
