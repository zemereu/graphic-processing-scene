#version 410 core

// a neon sign: the glass tubes of its letters (the atlas), glowing in their color at night with a little
// light bleeding around them; by day only grey glass. HDR: the bloom makes the halo
in vec2 fUv;
in vec4 fColorLit;
in float fDistance;
out vec4 fColor;

uniform sampler2D letters;
uniform float night;       // 0 day .. 1 night
uniform float letterOut;   // the flickering letter's brightness now
uniform float letterU0, letterU1;

void main()
{
    float tube = texture(letters, fUv).r;
    float halo = textureLod(letters, fUv, 3.0f).r;   // a blurrier level: the glow right around the tubes
    float lit = abs(fColorLit.a);
    if (fColorLit.a < 0.0f && fUv.x > letterU0 && fUv.x < letterU1) lit = letterOut;
    if (night > 0.5f) {
        vec3 glow = fColorLit.rgb * (tube * 6.0f + halo * 1.0f) * lit * night;
        if (dot(glow, glow) < 1e-6f) discard;
        fColor = vec4(glow, 1.0f);
    } else {
        if (tube < 0.3f) discard;
        fColor = vec4(mix(vec3(0.55f), fColorLit.rgb, 0.25f) * 0.6f, tube * 0.9f);
    }
}
