uniform float fogDensity;
uniform int fogMode;  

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
