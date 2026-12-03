// The fog (Lab 12), the same for every shader that draws something in the scene: how much of a thing at distance d
// from the camera is still seen (1 = clear, 0 = only fog), three ways. The same density slider drives all three:
// linear goes from 0.1 / density to 2 / density meters. Set by applyFog() (Lighting.cpp) and the effects.
uniform float fogDensity;   // 0 = no fog
uniform int fogMode;        // 0 linear, 1 exponential, 2 exponential squared

float fogVisibility(float d)
{
    if (fogDensity <= 0.0f) return 1.0f;
    if (fogMode == 0) {   // linear: (fogEnd - distance) / (fogEnd - fogStart)
        float fogEnd = 2.0f / fogDensity, fogStart = 0.1f * fogEnd;
        return clamp((fogEnd - d) / (fogEnd - fogStart), 0.0f, 1.0f);
    }
    if (fogMode == 1) return exp(-d * fogDensity);        // exponential
    return exp(-pow(d * fogDensity, 2.0f));               // exponential squared
}
