uniform sampler2D reflectionTexture;
uniform bool reflectionsEnabled;
uniform vec2 screenSize;

vec2 waveOffset = vec2(0.0f);

vec3 waveNormal(vec2 uv)
{
    vec3 n1 = texture(normalTexture, uv + time * vec2(0.031f, 0.017f)).xyz * 2.0f - 1.0f;
    vec3 n2 = texture(normalTexture, uv * 1.73f + vec2(0.4f, 0.2f) - time * vec2(0.012f, -0.026f)).xyz * 2.0f - 1.0f;
    waveOffset = (n1.xy + n2.xy) * 0.012f;
    return normalize(vec3((n1.xy + n2.xy) * 1.6f, n1.z * n2.z));
}

vec3 waterReflection(vec3 lit)
{
    // Schlick's Fresnel approximation: more reflection at grazing angles
    float fresnel = 0.03f + 0.97f * pow(1.0f - max(dot(normalEye, viewDir), 0.0f), 5.0f);
    vec3 reflected = transpose(mat3(view)) * reflect(-viewDir, normalEye);
    reflected.y = abs(reflected.y);
    vec3 skyReflection = skyColor(reflected, 1.0f);
    if (reflectionsEnabled) {
        skyReflection = texture(reflectionTexture, gl_FragCoord.xy / screenSize + waveOffset).rgb;
    }
    lit = mix(lit, skyReflection * 0.8f, clamp(fresnel, 0.0f, 0.6f));
    return lit;
}
