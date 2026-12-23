#version 450

layout(location = 0) in vec2 inUV;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform sampler2D hdrScene;
layout(set = 0, binding = 1) uniform sampler2D bloomTex;

layout(push_constant) uniform PostPC {
    vec4 params0; // x=bpmNorm, y=heartbeatPulse, z=lightningFlash, w=time
    vec4 params1; // x=exposure (neg = manual sRGB encode), y=bloomStrength, z=vignette, w=gameOverFade
} pc;

vec3 acesFilmic(vec3 x) {
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

vec3 linearToSRGB(vec3 c) {
    c = clamp(c, 0.0, 1.0);
    vec3 lo = c * 12.92;
    vec3 hi = 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055;
    return mix(lo, hi, step(vec3(0.0031308), c));
}

float hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

void main() {
    float bpmNorm = pc.params0.x;
    float pulse = pc.params0.y;
    float flash = pc.params0.z;
    float time = pc.params0.w;

    bool manualSRGB = (pc.params1.x < 0.0);
    float exposure = abs(pc.params1.x);
    float bloomStr = pc.params1.y;
    float vigAmt = pc.params1.z;
    float gameOver = pc.params1.w;

    vec2 centered = inUV - 0.5;
    float ca = (0.0007 + bpmNorm * 0.0028 * (0.4 + 0.6 * pulse));
    vec2 caOff = centered * ca;

    vec3 col;
    col.r = texture(hdrScene, clamp(inUV + caOff, 0.0, 1.0)).r;
    col.g = texture(hdrScene, inUV).g;
    col.b = texture(hdrScene, clamp(inUV - caOff, 0.0, 1.0)).b;

    vec3 bloom = texture(bloomTex, inUV).rgb;
    col += bloom * bloomStr;

    // Storm flash boost
    col *= (1.0 + flash * 0.25);

    // Rich ACES filmic tone map with deep gothic blacks
    col = acesFilmic(col * exposure);
    // Subtle cinematic shadow anchor (kills any milky gray wash!)
    col = pow(col, vec3(1.06));

    // Soft optical vignette
    float dist = length(centered * vec2(1.18, 1.0));
    float vig = smoothstep(0.95, 0.30, dist);
    col *= mix(1.0 - vigAmt, 1.0, vig);

    // Heartbeat panic crimson edge pulse
    float redPulse = bpmNorm * bpmNorm * (0.30 + 0.70 * pulse);
    float edge = smoothstep(0.28, 0.85, dist);
    col = mix(col, vec3(0.75, 0.03, 0.05), clamp(edge * redPulse * 0.62, 0.0, 0.72));

    // Cardiac arrest desaturation fade
    if (gameOver > 0.001) {
        float lum = dot(col, vec3(0.299, 0.587, 0.114));
        col = mix(col, vec3(lum * 0.38, lum * 0.08, lum * 0.10), gameOver * 0.88);
    }

    // Ultra-subtle film grain (12x weaker than before — zero TV static!)
    float grain = (hash12(gl_FragCoord.xy + fract(time) * 73.1) - 0.5) * 0.009;
    col = clamp(col + grain, 0.0, 1.0);

    // Encode sRGB ONLY if swapchain image is UNORM (zero double-gamma!)
    if (manualSRGB) {
        col = linearToSRGB(col);
    }

    outColor = vec4(col, 1.0);
}
