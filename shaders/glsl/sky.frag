#version 450

layout(location = 0) in vec2 inUV;
layout(location = 0) out vec4 outColor;

layout(push_constant) uniform SkyPC {
    vec4 params0; // x=time, y=lightningFlash, z=outdoor, w=victoryActive
    vec4 params1; // xyz=zenith tint, w=rainIntensity
} pc;

float hash21(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

float noise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(
        mix(hash21(i + vec2(0.0, 0.0)), hash21(i + vec2(1.0, 0.0)), u.x),
        mix(hash21(i + vec2(0.0, 1.0)), hash21(i + vec2(1.0, 1.0)), u.x),
        u.y
    );
}

float fbm(vec2 p) {
    float v = 0.0;
    float a = 0.5;
    for (int i = 0; i < 4; ++i) {
        v += a * noise(p);
        p *= 2.04;
        a *= 0.5;
    }
    return v;
}

void main() {
    float time = pc.params0.x;
    float flash = pc.params0.y;
    float outdoor = pc.params0.z;
    float victory = pc.params0.w;

    // Flip Y for Vulkan UV convention (0=top, 1=bottom)
    float h = 1.0 - inUV.y;
    vec3 nightBot = mix(vec3(0.020, 0.024, 0.045), vec3(0.045, 0.055, 0.115), outdoor);
    vec3 nightTop = mix(vec3(0.008, 0.010, 0.022), vec3(0.020, 0.026, 0.068), outdoor);
    vec3 sky = mix(nightBot, nightTop, clamp(h * 1.15, 0.0, 1.0));

    // Storm clouds drifting across upper sky
    vec2 cloudUV = vec2(inUV.x * 4.5 + time * 0.035, inUV.y * 3.0 + time * 0.01);
    float clouds = fbm(cloudUV);
    float cloudMask = smoothstep(0.38, 0.85, clouds) * outdoor;
    vec3 cloudCol = mix(vec3(0.035, 0.042, 0.082), vec3(0.32, 0.38, 0.58), flash * 0.85);
    sky = mix(sky, cloudCol, cloudMask * 0.65);

    // Distant gothic moon halo
    vec2 moonPos = vec2(0.24, 0.18);
    float dMoon = length((inUV - moonPos) * vec2(1.6, 1.0));
    float moonDisk = smoothstep(0.062, 0.050, dMoon) * outdoor;
    float moonGlow = exp(-dMoon * 5.2) * outdoor;
    sky += vec3(0.55, 0.66, 0.96) * moonGlow * 0.38;
    sky = mix(sky, vec3(0.88, 0.92, 1.0), moonDisk * (1.0 - cloudMask * 0.4));

    // Sheet lightning flash & victory storm energy
    sky += vec3(0.45, 0.52, 0.92) * flash * mix(0.18, 0.55, outdoor);
    sky += vec3(0.28, 0.18, 0.55) * victory * (0.25 + 0.15 * sin(time * 8.0));

    // Ground/void vignette around isometric room
    sky *= mix(0.55, 1.0, smoothstep(-0.1, 0.55, h));
    outColor = vec4(sky * max(pc.params1.x, 0.85), 1.0);
}
