// basic.frag: the water (surfaceMode 2). Two normal maps sliding in different directions make the waves; it reflects
// the scene (Renderer.cpp draws it mirrored into reflectionTexture), wobbling with the waves, more at grazing angles.

// water: the scene mirrored in it (Renderer.cpp), read at this pixel's place on the screen
uniform sampler2D reflectionTexture;
uniform bool reflectionsEnabled;
uniform vec2 screenSize;

vec2 waveOffset = vec2(0.0f);   // how much the waves shift the reflection

// the normal of the waves at uv (tangent space)
vec3 waveNormal(vec2 uv)
{
    vec3 n1 = texture(normalTexture, uv + time * vec2(0.031f, 0.017f)).xyz * 2.0f - 1.0f;
    vec3 n2 = texture(normalTexture, uv * 1.73f + vec2(0.4f, 0.2f) - time * vec2(0.012f, -0.026f)).xyz * 2.0f - 1.0f;
    waveOffset = (n1.xy + n2.xy) * 0.012f;
    return normalize(vec3((n1.xy + n2.xy) * 1.6f, n1.z * n2.z));
}

// the reflection on the water
vec3 waterReflection(vec3 lit)
{
    // water reflects the sky, more and more towards grazing angles (Schlick's Fresnel approximation);
    // the reflected direction is taken back to world space to read the skybox
    float fresnel = 0.03f + 0.97f * pow(1.0f - max(dot(normalEye, viewDir), 0.0f), 5.0f);
    vec3 reflected = transpose(mat3(view)) * reflect(-viewDir, normalEye);
    reflected.y = abs(reflected.y);   // the waves can tilt it downwards; the water only sees the sky
    vec3 skyReflection = skyColor(reflected, 1.0f);
    if (reflectionsEnabled) {
        // the real reflection (buildings, trees, lights, sky), wobbling with the waves
        skyReflection = texture(reflectionTexture, gl_FragCoord.xy / screenSize + waveOffset).rgb;
    }
    lit = mix(lit, skyReflection * 0.8f, clamp(fresnel, 0.0f, 0.6f));
    return lit;
}
