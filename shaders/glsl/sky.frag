#version 450

layout(location = 0) in vec2 inUV;
layout(location = 0) out vec4 outColor;

layout(push_constant) uniform SkyPC {
    vec4 params0; // x=time, y=lightningFlash, z=outdoor, w=victoryActive
    vec4 params1; // x=brightness, y=isReflection, z=aspect, w=rainIntensity
} pc;

float hash21(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

float noise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = hash21(i);
    float b = hash21(i + vec2(1.0, 0.0));
    float c = hash21(i + vec2(0.0, 1.0));
    float d = hash21(i + vec2(1.0, 1.0));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

float fbm(vec2 p) {
    float v = 0.0;
    float a = 0.5;
    mat2 m = mat2(0.80, -0.60, 0.60, 0.80);
    for (int i = 0; i < 5; ++i) {
        v += a * noise(p);
        p = m * p * 2.05;
        a *= 0.5;
    }
    return v;
}

void main() {
    float t = pc.params0.x;
    float flash = pc.params0.y;
    float outdoor = pc.params0.z;
    float victory = pc.params0.w;
    bool isRefl = (pc.params1.y > 0.5);
    float aspect = max(pc.params1.z, 0.5);

    vec2 uv = inUV;
    if (isRefl) uv.y = 1.0 - uv.y;

    // Deep obsidian midnight backdrop (zero flat dusty slate wash!)
    vec3 zenith = outdoor > 0.5 ? vec3(0.006, 0.009, 0.024) : vec3(0.004, 0.005, 0.011);
    vec3 horizon = outdoor > 0.5 ? vec3(0.022, 0.032, 0.068) : vec3(0.010, 0.012, 0.022);
    vec3 col = mix(zenith, horizon, smoothstep(0.05, 0.92, uv.y));

    if (outdoor > 0.5) {
        // Stars peeking faintly between storm breaks
        vec2 sGrid = uv * vec2(220.0 * aspect, 220.0);
        float starH = hash21(floor(sGrid));
        vec2 sf = fract(sGrid) - 0.5;
        float star = smoothstep(0.18, 0.02, length(sf)) * step(0.9965, starH) * (1.0 - smoothstep(0.55, 0.9, uv.y));
        col += vec3(0.45, 0.55, 0.85) * star * 0.55;

        // Cratered full moon with soft Mie atmospheric corona
        vec2 moonPos = vec2(0.24, 0.19);
        vec2 md = vec2((uv.x - moonPos.x) * aspect, uv.y - moonPos.y);
        float mDist = length(md);
        float moonR = 0.056;

        float corona = exp(-mDist * 7.5) * 0.42 + exp(-mDist * 2.8) * 0.10;
        col += vec3(0.32, 0.44, 0.82) * corona;

        if (mDist < moonR * 1.15) {
            float disc = smoothstep(moonR, moonR * 0.94, mDist);
            vec2 mUV = md / moonR;
            float z = sqrt(max(0.0, 1.0 - dot(mUV, mUV)));
            float crater = fbm(mUV * 3.8 + vec2(1.7, 4.1));
            float fineC = fbm(mUV * 11.0 - vec2(3.2, 0.8));
            float mare = smoothstep(0.36, 0.72, crater) * 0.48 + (fineC - 0.5) * 0.14;
            float limb = pow(clamp(z, 0.0, 1.0), 0.35);
            vec3 moonSurf = vec3(1.15, 1.25, 1.60) * (1.0 - mare * 0.45) * (0.68 + 0.32 * limb);
            col = mix(col, moonSurf, disc);
        }

        // Dramatic churning volumetric storm clouds backlit silver around moon
        vec2 cUV = vec2(uv.x * aspect * 2.1 + t * 0.018, uv.y * 2.8);
        vec2 warp = vec2(fbm(cUV * 1.1 + t * 0.025), fbm(cUV * 1.1 - t * 0.02));
        float cloud = fbm(cUV + warp * 0.75);
        float cloudRim = fbm(cUV + warp * 0.75 + normalize(moonPos - uv) * 0.07);
        float density = smoothstep(0.38, 0.78, cloud);
        float silverEdge = clamp((cloud - cloudRim) * 3.2, 0.0, 1.0) * exp(-mDist * 2.2);

        vec3 cloudDark = vec3(0.008, 0.011, 0.024);
        vec3 cloudLit  = vec3(0.22, 0.30, 0.52);
        vec3 cloudCol = mix(cloudDark, cloudLit, silverEdge * 0.9 + flash * 0.85);
        col = mix(col, cloudCol, density * (0.68 + 0.25 * smoothstep(0.0, 0.65, uv.y)));

        // Distant gothic castle ridge & spire silhouettes near bottom horizon
        if (!isRefl) {
            float ridge = 0.83 - 0.05 * fbm(vec2(uv.x * 7.5 + 1.2, 0.0))
                               - 0.025 * sin(uv.x * 26.0);
            float spire = smoothstep(0.018, 0.0, abs(uv.x - 0.78)) * 0.17
                        + smoothstep(0.012, 0.0, abs(uv.x - 0.75)) * 0.10
                        + smoothstep(0.015, 0.0, abs(uv.x - 0.12)) * 0.11;
            float sil = smoothstep(ridge - spire - 0.006, ridge - spire + 0.006, uv.y);
            col = mix(col, vec3(0.004, 0.006, 0.014), sil * 0.88);
        }
    } else {
        // Subtle moody vignette drifting mist inside castle/crypt
        float wisp = fbm(uv * 3.2 + vec2(t * 0.02, -t * 0.015));
        col += vec3(0.012, 0.014, 0.026) * smoothstep(0.45, 0.85, wisp);
    }

    // Sheet lightning flash illumination
    vec3 flashTint = victory > 0.5 ? vec3(0.32, 0.55, 1.0) : vec3(0.45, 0.55, 0.95);
    col += flashTint * flash * (outdoor > 0.5 ? 0.85 : 0.28);

    // Subtle deep bottom abyss fade for floating diorama presentation
    float bottomAbyss = smoothstep(0.68, 1.0, uv.y);
    col = mix(col, vec3(0.003, 0.004, 0.009), bottomAbyss * (isRefl ? 0.2 : 0.65));

    outColor = vec4(col * pc.params1.x, 1.0);
}
